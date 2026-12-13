#include "../src/AppleAudioPlayer.h"
#include "../src/AppleDsp.h"
#include "../src/DspDetails.h"
#include "../src/DspSettings.h"
#include "../src/AppleTransitionAudio.h"
#include "../src/AppleTransitionPlan.h"
#include "TransitionTestTrack.h"

#import <AVFoundation/AVFoundation.h>

#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QTemporaryDir>
#include <vector>
#include <QUrl>

namespace {
double readPeak(AVAsset *asset, AVAssetTrack *track, AVAudioMix *mix) {
    NSError *error = nil;
    auto *reader = [[AVAssetReader alloc] initWithAsset:asset error:&error];
    NSDictionary *settings = @{
        AVFormatIDKey : @(kAudioFormatLinearPCM),
        AVLinearPCMIsFloatKey : @YES,
        AVLinearPCMBitDepthKey : @32,
        AVLinearPCMIsNonInterleaved : @NO
    };
    auto *output = [AVAssetReaderAudioMixOutput assetReaderAudioMixOutputWithAudioTracks:@[ track ]
                                                                           audioSettings:settings];
    output.audioMix = mix;
    [reader addOutput:output];
    reader.timeRange = CMTimeRangeMake(kCMTimeZero, CMTimeMake(1, 1));
    if (![reader startReading]) {
        return 0;
    }
    double peak = 0;
    while (CMSampleBufferRef sample = [output copyNextSampleBuffer]) {
        auto block = CMSampleBufferGetDataBuffer(sample);
        const size_t bytes = block ? CMBlockBufferGetDataLength(block) : 0;
        std::vector<float> pcm(bytes / sizeof(float));
        if (bytes && bytes % sizeof(float) == 0 &&
            CMBlockBufferCopyDataBytes(block, 0, bytes, pcm.data()) == noErr) {
            for (float value : pcm) {
                peak = std::max(peak, std::abs(double(value)));
            }
        }
        CFRelease(sample);
    }
    return reader.status == AVAssetReaderStatusCompleted ? peak : 0;
}

// 用真实 Cocoa 事件循环推进 AVPlayer，不依赖可听音量或外部曲库。
template <typename Predicate> bool waitFor(Predicate done) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 8000) {
        if (done()) {
            return true;
        }
        QCoreApplication::processEvents();
        [[NSRunLoop currentRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    }
    return false;
}

bool checkPlayback(const QUrl &url, const RhineDspConfig &config) {
    auto current = AppleAudioPlayer::open(url, {}, {}, &config);
    auto next = config;
    next.bands[0] = {1000, 3, 1, 0};
    next.count = 1;
    next.crossfeed = next.compressor = next.limiter = 1;
    auto incoming = AppleAudioPlayer::open(url, {}, {}, &next);
    if (!current || !incoming) {
        return false;
    }
    current->setVolume(0);
    incoming->setVolume(0);
    using Status = AppleAudioPlayer::Status;
    if (!waitFor([&] { return current->status() == Status::Ready && incoming->status() == Status::Ready; })) {
        return false;
    }
    current->setPaused(false);
    const auto processed = [](const AppleAudioPlayer &player) {
        const auto values = player.diagnosticState();
        const auto details = dspDetails(values.toVariantMap(), false);
        return !values["dspBypass"].toBool(true) && values["dspTimeUs"].toDouble() > 0 &&
               values["dspPeakUs"].toDouble() >= values["dspTimeUs"].toDouble() &&
               values["dspChannels"].toInt() == 2 && values["dspClipping"].toInt(-1) == 0 &&
               details.contains("Preamp  -6 dB") && details.contains("Bypass  OFF") &&
               details.contains("Stereo / Float32") && player.position() > 250 &&
               values["dspFrames"].toDouble() > 0 && values["dspRateHz"].toInt() > 0;
    };
    if (!waitFor([&] { return processed(*current); })) {
        qWarning() << current->diagnosticState();
        return false;
    }
    auto changed = config;
    changed.preampDb = -12;
    changed.tuning432 = true;
    current->updateDsp(&changed);
    if (!waitFor([&] {
            const auto state = current->diagnosticState();
            return std::abs(state["nativePlayingRate"].toDouble() - 432. / 440) < .0001 &&
                   state["dspPreampDb"].toInt() == -12 && state["dspFrames"].toDouble() > 0;
        })) {
        qWarning() << "live update" << current->diagnosticState();
        return false;
    }
    current->updateDsp(nullptr);
    if (!current->diagnosticState()["dspBypass"].toBool()) {
        return false;
    }
    current->updateDsp(&config);
    if (!waitFor([&] { return processed(*current); })) {
        qWarning() << "reactivation" << current->diagnosticState();
        return false;
    }
    current->seek(1200);
    if (!waitFor([&] { return !current->isSeeking() && current->status() == Status::Ready; })) {
        return false;
    }
    current->setPaused(false);
    if (!waitFor([&] { return current->position() > 1450 && incoming->preroll(); }) ||
        !waitFor([&] { return incoming->isPrerolled(); })) {
        return false;
    }
    const auto anchor = current->position();
    if (!incoming->synchronizeWith(*current, anchor + 300, 0) ||
        !waitFor([&] { return processed(*incoming) && current->position() > anchor + 300; })) {
        qWarning() << current->diagnosticState() << incoming->diagnosticState();
        return false;
    }
    incoming->completeTransition();
    const auto before = dspDetails(current->diagnosticState().toVariantMap(), false);
    const auto after = dspDetails(incoming->diagnosticState().toVariantMap(), false);
    return before.contains("Equalizer  OFF") && before.contains("Limiter  OFF") &&
           after.contains("Equalizer  ON · 1 band") && after.contains("Crossfeed  ON") &&
           after.contains("Compressor  ON") && after.contains("Limiter  ON");
}
}

int main(int argc, char **argv) {
    QCoreApplication application(argc, argv);
    @autoreleasepool {
        QVariantMap system{{"outputSystemFormatStatus", 1},
                           {"outputSystemSampleRateHz", 48000},
                           {"outputSystemChannels", 2},
                           {"outputSystemIntegerBits", 24}};
        if (!dspDetails(system, false).contains("Output  48000 Hz / 2 声道 / Int24")) {
            return 1;
        }
        system.insert("routeSampleRateHz", 44100);
        system.insert("routeChannels", 2);
        if (!dspDetails(system, false).contains("Output  44100 Hz / 2 声道 / 位深未知")) {
            return 1;
        }
        QTemporaryDir directory;
        const auto path = directory.filePath("dsp.wav");
        if (!TransitionTestTrack::writePulseTrack(path, 120)) {
            return 1;
        }
        auto *asset = [AVURLAsset URLAssetWithURL:[NSURL fileURLWithPath:path.toNSString()] options:nil];
        auto *track = [asset tracksWithMediaType:AVMediaTypeAudio].firstObject;
        if (!track) {
            return 1;
        }
        QSettings settings(directory.filePath("audio.ini"), QSettings::IniFormat);
        if (DspSettings::read(settings)) {
            return 1;
        }
        settings.setValue("panel/dsp-eq", "custom");
        settings.setValue("panel/dsp-band-32", 2);
        settings.setValue("panel/dsp-band-16000", -3);
        settings.setValue("panel/dsp-gain", 6);
        const auto eq = DspSettings::read(settings);
        if (!eq || eq->count != 2 || eq->bands[0].hz != 32 || eq->bands[0].db != 2 ||
            eq->bands[1].hz != 16000 || eq->bands[1].db != -3 || !eq->limiter) {
            return 1;
        }
        settings.setValue("panel/dsp-eq", "off");
        settings.setValue("panel/dsp-gain", -6);
        const auto config = DspSettings::read(settings);
        if (!config || config->count || config->limiter) {
            return 1;
        }
        const auto stats = std::make_shared<DspStats>(*config);
        const double baseline = readPeak(asset, track, nil);
        const double processed = readPeak(asset, track, appleDspMix(track, stats));
        qInfo() << "Tap" << baseline << processed << stats->frames.load();
        if (baseline <= 0 || std::abs(processed / baseline - 0.501187) > 0.001 || !stats->frames.load()) {
            return 1;
        }
        if (std::abs(stats->peak.load() - processed) > 0.0001 || stats->clipping.load() ||
            !stats->maxNs.load() || stats->maxNs.load() < stats->lastNs.load()) {
            return 1;
        }
        RhineDspConfig loud;
        loud.preampDb = 12;
        const auto hot = std::make_shared<DspStats>(loud);
        readPeak(asset, track, appleDspMix(track, hot));
        if (!hot->clipping.load() || hot->peak.load() < 1 || stats->clipping.load()) {
            return 1;
        }
        const auto url = QUrl::fromLocalFile(path);
        auto bypass = AppleAudioPlayer::open(url);
        if (!bypass ||
            !dspDetails(bypass->diagnosticState().toVariantMap(), false).contains("Bypass  ON")) {
            return 1;
        }
        if (!checkPlayback(url, *config)) {
            return 1;
        }
        const std::atomic_bool cancelled = false;
        const AppleTransitionPlan plan{AppleTransitionPlan::Kind::BeatMatch, 0, 960, 2329, 1.1};
        const auto prepared = AppleTransitionAudio::render(url, plan, cancelled);
        if (!prepared || AppleAudioPlayer::open(url, prepared, {}, &*config) ||
            !AppleAudioPlayer::open(url, prepared)) {
            return 1;
        }
        return 0;
    }
}

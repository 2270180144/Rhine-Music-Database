#include "AppleDsp.h"

#import <AVFoundation/AVFoundation.h>
#import <MediaToolbox/MediaToolbox.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>

namespace {
struct Tap {
    std::shared_ptr<AppleDspStats> stats;
    std::unique_ptr<RhineDsp, decltype(&rhine_dsp_destroy)> dsp{nullptr, rhine_dsp_destroy};
    uint32_t channels = 0;
    std::array<float, 1024> scratch;
};

Tap *storage(MTAudioProcessingTapRef tap) {
    return static_cast<Tap *>(MTAudioProcessingTapGetStorage(tap));
}

void initialize(MTAudioProcessingTapRef, void *info, void **out) {
    *out = static_cast<std::unique_ptr<Tap> *>(info)->release();
}

void finalize(MTAudioProcessingTapRef tap) {
    delete storage(tap);
}

void unprepare(MTAudioProcessingTapRef tap) {
    auto &state = *storage(tap);
    state.dsp.reset();
    state.stats->rate = 0;
}

// 设备格式变化时重新建滤波器。未知格式和多声道直接交还原始音频。
void prepare(MTAudioProcessingTapRef tap, CMItemCount, const AudioStreamBasicDescription *format) {
    unprepare(tap);
    auto &state = *storage(tap);
    const auto flags = format->mFormatFlags;
    const auto channels = format->mChannelsPerFrame;
    const auto stride = flags & kAudioFormatFlagIsNonInterleaved ? 1u : channels;
    if (format->mFormatID != kAudioFormatLinearPCM || !(flags & kAudioFormatFlagIsFloat) ||
        (flags & kAudioFormatFlagIsBigEndian) || format->mBitsPerChannel != 32 ||
        format->mBytesPerFrame != stride * sizeof(float) || channels < 1 || channels > 2 ||
        !(format->mSampleRate >= 8000 && format->mSampleRate <= 384000)) {
        return;
    }
    const auto rate = uint32_t(format->mSampleRate);
    state.channels = channels;
    auto &stats = *state.stats;
    const auto &config = stats.config;
    state.dsp.reset(rhine_dsp_create(&config, rate, channels));
    if (state.dsp) {
        // 每次重新协商格式后，等待新格式的首批帧再报告生效。
        stats.frames = 0;
        stats.lastNs = 0;
        stats.maxNs = 0;
        stats.peak = 0;
        stats.clipping = 0;
        stats.channels = int(channels);
        stats.bands = std::count_if(config.bands, config.bands + config.count, [rate](const auto &band) {
            return band.db != 0 && band.hz < rate * 0.5f;
        });
        stats.rate = int(rate);
    }
}

bool validBuffer(const AudioBuffer &buffer, uint32_t channels, uint32_t frames) {
    return buffer.mData && buffer.mNumberChannels == channels &&
           buffer.mDataByteSize >= size_t(frames) * channels * sizeof(float);
}

void processStereo(Tap &state, float *left, float *right, uint32_t frames) {
    while (frames > 0) {
        const auto count = std::min(frames, uint32_t(state.scratch.size() / 2));
        for (uint32_t i = 0; i < count; ++i) {
            state.scratch[2 * i] = left[i];
            state.scratch[2 * i + 1] = right[i];
        }
        rhine_dsp_process(state.dsp.get(), state.scratch.data(), count);
        for (uint32_t i = 0; i < count; ++i) {
            left[i] = state.scratch[2 * i];
            right[i] = state.scratch[2 * i + 1];
        }
        frames -= count;
        left += count;
        right += count;
    }
}

/** 原地修改系统实际拉取的帧，不改变长度、播放时钟或结束标志。 */
void process(MTAudioProcessingTapRef tap, CMItemCount requested, MTAudioProcessingTapFlags flags,
             AudioBufferList *buffers, CMItemCount *actual, MTAudioProcessingTapFlags *outFlags) {
    *actual = 0;
    *outFlags = 0;
    if (MTAudioProcessingTapGetSourceAudio(tap, requested, buffers, outFlags, nullptr, actual) != noErr) {
        *actual = 0;
        return;
    }
    auto &state = *storage(tap);
    if (!state.dsp) {
        return;
    }
    const auto start = std::chrono::steady_clock::now();
    if ((flags | *outFlags) & kMTAudioProcessingTapFlag_StartOfStream) {
        rhine_dsp_reset(state.dsp.get());
    }
    if (*actual <= 0 || *actual > UINT32_MAX) {
        return;
    }
    const auto frames = uint32_t(*actual);
    auto *pcm = buffers->mBuffers;
    if (buffers->mNumberBuffers == 1 && validBuffer(pcm[0], state.channels, frames)) {
        rhine_dsp_process(state.dsp.get(), static_cast<float *>(pcm[0].mData), frames);
    } else if (buffers->mNumberBuffers == 2 && state.channels == 2 && validBuffer(pcm[0], 1, frames) &&
               validBuffer(pcm[1], 1, frames)) {
        processStereo(state, static_cast<float *>(pcm[0].mData), static_cast<float *>(pcm[1].mData), frames);
    } else {
        return;
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(elapsed).count();
    // 只统计返回给 AVPlayer 的样本。每批只发布一次，不在逐样本循环中做原子操作。
    float peak = 0;
    uint64_t clipping = 0;
    for (uint32_t i = 0; i < buffers->mNumberBuffers; ++i) {
        const auto *samples = static_cast<const float *>(pcm[i].mData);
        const auto count = size_t(frames) * pcm[i].mNumberChannels;
        for (size_t j = 0; j < count; ++j) {
            const auto level = std::abs(samples[j]);
            peak = std::max(peak, level);
            clipping += level >= 1.0f;
        }
    }
    auto &stats = *state.stats;
    constexpr auto relaxed = std::memory_order_relaxed;
    stats.lastNs.store(ns, relaxed);
    stats.maxNs.store(std::max<uint64_t>(ns, stats.maxNs.load(relaxed)), relaxed);
    stats.peak.store(std::max(peak, stats.peak.load(relaxed)), relaxed);
    stats.clipping.fetch_add(clipping, relaxed);
    stats.frames.fetch_add(frames, std::memory_order_release);
}
}

AVAudioMix *appleDspMix(AVAssetTrack *track, const std::shared_ptr<AppleDspStats> &stats) {
    if (!track) {
        return nil;
    }
    auto state = std::make_unique<Tap>();
    state->stats = stats;
    MTAudioProcessingTapCallbacks callbacks{
        kMTAudioProcessingTapCallbacksVersion_0, &state, initialize, finalize, prepare, unprepare, process};
    MTAudioProcessingTapRef tap = nullptr;
    if (MTAudioProcessingTapCreate(nullptr, &callbacks, kMTAudioProcessingTapCreationFlag_PreEffects, &tap) !=
        noErr) {
        return nil;
    }
    auto *input = [AVMutableAudioMixInputParameters audioMixInputParametersWithTrack:track];
    input.audioTapProcessor = tap;
    CFRelease(tap);
    auto *mix = [AVMutableAudioMix audioMix];
    mix.inputParameters = @[ input ];
    return mix;
}

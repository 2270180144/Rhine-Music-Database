#pragma once
#include "../audio-dsp/RhineDsp.h"
#include <QJsonObject>
#include <algorithm>
#include <atomic>
#include <cmath>

// 每个处理块汇总一次，逐样本测量不触碰共享计数器。
struct DspBlock {
    float peak = 0;
    uint64_t clipping = 0;
    void measure(const float *samples, size_t count) {
        for (size_t j = 0; j < count; ++j) {
            const auto level = std::abs(samples[j]);
            peak = std::max(peak, level);
            clipping += level >= 1.0f;
        }
    }
};

// 处理回调可能晚于播放器释放，计数器与每条音轨一起存活。
struct DspStats {
    explicit DspStats(const RhineDspConfig &settings) : config(settings) {
    }
    const RhineDspConfig config;
    std::atomic<int> channels{0};
    std::atomic<int> bands{0};
    std::atomic<uint64_t> lastNs{0};
    std::atomic<uint64_t> maxNs{0};
    std::atomic<float> peak{0};
    std::atomic<uint64_t> clipping{0};
    std::atomic<uint64_t> frames{0};
    std::atomic<int> rate{0};

    void prepare(int sampleRate, int channelCount) {
        // 每次重新协商格式后，等待新格式的首批帧再报告生效。
        frames = 0;
        lastNs = 0;
        maxNs = 0;
        peak = 0;
        clipping = 0;
        channels = channelCount;
        bands = std::count_if(config.bands, config.bands + config.count, [sampleRate](const auto &band) {
            return band.db != 0 && band.hz < sampleRate * 0.5f;
        });
        rate = sampleRate;
    }
    void record(const DspBlock &block, uint32_t count, uint64_t ns) {
        constexpr auto relaxed = std::memory_order_relaxed;
        lastNs.store(ns, relaxed);
        maxNs.store(std::max<uint64_t>(ns, maxNs.load(relaxed)), relaxed);
        peak.store(std::max(block.peak, peak.load(relaxed)), relaxed);
        clipping.fetch_add(block.clipping, relaxed);
        frames.fetch_add(count, std::memory_order_release);
    }
};

inline void appendDspStats(QJsonObject &values, const DspStats *stats) {
    const int rate = stats ? stats->rate.load() : 0;
    const auto frames = stats ? stats->frames.load() : 0;
    const bool active = rate > 0 && frames > 0;
    values["dspRequested"] = bool(stats);
    values["dspRateHz"] = rate;
    values["dspFrames"] = double(frames);
    values["dspBypass"] = !active;
    if (active) {
        const auto &config = stats->config;
        const int channels = stats->channels.load();
        values["dspChannels"] = channels;
        values["dspBands"] = stats->bands.load();
        values["dspPreampDb"] = config.preampDb;
        values["dspCrossfeed"] = channels == 2 && config.crossfeed != 0;
        values["dspConvolver"] = config.irMix > 0;
        values["dspAutoEq"] = config.autoEq != 0;
        values["dspBoost"] = config.boost;
        values["dspBalance"] = channels == 2 ? config.balance : 0.f;
        values["dspStereoWidth"] = channels == 2 ? config.width : 1.f;
        values["dspWidth"] = channels == 2 && config.width != 1;
        values["dspRoom"] = channels == 2 && config.roomMix > 0;
        values["dspCompressor"] = config.compressor != 0;
        values["dspLimiter"] = config.limiter != 0;
        values["dspTimeUs"] = stats->lastNs.load() / 1000.0;
        values["dspPeakUs"] = stats->maxNs.load() / 1000.0;
        values["dspPeakAmplitude"] = stats->peak.load();
        values["dspClipping"] = double(stats->clipping.load());
    }
}

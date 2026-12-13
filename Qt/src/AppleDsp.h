#pragma once

#include "../audio-dsp/RhineDsp.h"

#include <atomic>
#include <memory>

#ifdef __OBJC__
@class AVAudioMix;
@class AVAssetTrack;

// 处理回调可能晚于播放器释放，计数器与每条音轨一起存活。
struct AppleDspStats {
    explicit AppleDspStats(const RhineDspConfig &settings) : config(settings) {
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
};

AVAudioMix *appleDspMix(AVAssetTrack *track, const std::shared_ptr<AppleDspStats> &stats);
#endif

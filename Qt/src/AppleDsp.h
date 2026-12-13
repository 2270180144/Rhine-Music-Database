#pragma once

#include "../audio-dsp/RhineDsp.h"

#include <atomic>
#include <memory>

#ifdef __OBJC__
@class AVAudioMix;
@class AVAssetTrack;

// 处理回调可能晚于播放器释放，计数器与每条音轨一起存活。
struct AppleDspStats {
    std::atomic<uint64_t> frames{0};
    std::atomic<int> rate{0};
};

AVAudioMix *appleDspMix(AVAssetTrack *track, const RhineDspConfig &config,
                        const std::shared_ptr<AppleDspStats> &stats);
#endif

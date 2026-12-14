#pragma once

#include "DspStats.h"
#include <memory>

#ifdef __OBJC__
@class AVAudioMix;
@class AVAssetTrack;

AVAudioMix *appleDspMix(AVAssetTrack *track, const std::shared_ptr<DspStats> &stats);
#endif

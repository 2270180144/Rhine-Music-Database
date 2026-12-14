#pragma once
#include "PlatformFeatures.h"
#include <QString>

// 当前进程启动时选定的播放链路。设备、曲目和独占模式的限制仍由后端在使用时检查。
struct PlaybackCapabilities {
    bool qtPcmOutput = false;
    bool automaticTransition = false;
    bool exclusiveOutput = false;
    bool dsp = false;

    static PlaybackCapabilities qtBackend(const QString &backend) {
        if (!backend.isEmpty() && backend != "ffmpeg") {
            return {};
        }
#ifdef Q_OS_WIN
        return {.qtPcmOutput = true, .automaticTransition = true, .exclusiveOutput = true, .dsp = bool(RHINE_DSP)};
#else
        return {.qtPcmOutput = true};
#endif
    }

    static bool tuningAvailable() {
        static const bool enabled = configured().dsp;
        return enabled;
    }

    static PlaybackCapabilities configured() {
        if constexpr (PlatformFeatures::NativeAppleAudio) {
            return {.automaticTransition = true, .dsp = bool(RHINE_DSP)};
        }
        return qtBackend(qEnvironmentVariable("QT_MEDIA_BACKEND"));
    }
};

#pragma once
#include "PlatformFeatures.h"
#include <QString>

// 当前进程启动时选定的播放链路。设备、曲目和独占模式的限制仍由后端在使用时检查。
struct PlaybackCapabilities {
    bool qtPcmOutput = false;
    bool automaticTransition = false;
    bool exclusiveOutput = false;

    static PlaybackCapabilities qtBackend(const QString &backend) {
        if (!backend.isEmpty() && backend != "ffmpeg") {
            return {};
        }
#ifdef Q_OS_WIN
        return {.qtPcmOutput = true, .automaticTransition = true, .exclusiveOutput = true};
#else
        return {.qtPcmOutput = true};
#endif
    }

    static PlaybackCapabilities configured() {
        if constexpr (PlatformFeatures::NativeAppleAudio) {
            return {.automaticTransition = true};
        }
        return qtBackend(qEnvironmentVariable("QT_MEDIA_BACKEND"));
    }
};

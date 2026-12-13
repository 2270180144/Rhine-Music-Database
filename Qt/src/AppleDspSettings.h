#pragma once

#include "../audio-dsp/RhineDsp.h"
#include <QSettings>
#include <algorithm>
#include <array>
#include <optional>

namespace AppleDspSettings {
inline constexpr std::array frequencies{32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};

inline QString bandKey(int hz) {
    return QStringLiteral("dsp-band-%1").arg(hz);
}

// 仅在创建播放项目时读取一次。图形 EQ 和架式滤波器分别构造，避免频率下标偏移。
inline std::optional<RhineDspConfig> read(const QSettings &settings) {
    const auto value = [&](const QString &key) { return settings.value("panel/" + key).toString(); };
    RhineDspConfig config;
    const auto eq = value("dsp-eq");
    if (eq == "custom") {
        for (const auto hz : frequencies) {
            const auto db = std::clamp(value(bandKey(hz)).toInt(), -12, 12);
            if (db) {
                config.bands[config.count++] = {float(hz), float(db), 1, 0};
            }
        }
    } else if (eq == "bass") {
        config.bands[config.count++] = {105, 4, 0.7f, 1};
        config.preampDb = -4;
    } else if (eq == "voice") {
        config.bands[config.count++] = {200, -2, 0.7f, 1};
        config.bands[config.count++] = {2500, 3, 1, 0};
        config.preampDb = -3;
    }
    const auto gain = std::clamp(value("dsp-gain").toInt(), -12, 6);
    config.preampDb += gain;
    config.crossfeed = value("dsp-crossfeed") == "on";
    const auto space = value("dsp-space");
    if (space == "wide") {
        config.width = 1.25f;
    } else if (space == "room") {
        config.roomMix = 0.18f;
    }
    config.compressor = value("dsp-compressor") == "on";
    config.limiter = gain > 0 || value("dsp-limiter") == "on";
    if (!config.count && !gain && !config.crossfeed && config.width == 1 && !config.roomMix &&
        !config.compressor && !config.limiter) {
        return {};
    }
    return config;
}
}

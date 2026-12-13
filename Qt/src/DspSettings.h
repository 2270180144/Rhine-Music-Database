#pragma once

#include "../audio-dsp/RhineDsp.h"
#include <QSettings>
#include "AutoEq.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>

namespace DspSettings {
inline constexpr std::array frequencies{32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};

// 设置沿用整数步进，跨 C ABI 前换算成 Flick 的物理单位。
struct Parameter {
    const char *key;
    const char *title;
    const char *description;
    int minimum, maximum, step, initial, scale;
    const char *unit;
    float RhineDspConfig::*field;
    QString label(int raw) const {
        const double v = double(raw) / scale;
        return QString::number(QString::fromLatin1(unit) == "%" ? v * 100 : v) + unit;
    }
};
inline constexpr Parameter parameters[]{
    {"dsp-threshold", "阈值", "超过这个音量时开始压缩。", -360, 0, 5, -180, 10, " dB",
     &RhineDspConfig::thresholdDb},
    {"dsp-ratio", "压缩比", "调高后强音的起伏更小。", 10, 120, 5, 30, 10, ":1", &RhineDspConfig::ratio},
    {"dsp-attack", "启动时间", "缩短时间可以更快压低瞬态。", 1, 100, 1, 12, 1, " ms",
     &RhineDspConfig::attackMs},
    {"dsp-release", "压缩释放", "控制压缩后恢复音量的速度。", 20, 500, 5, 140, 1, " ms",
     &RhineDspConfig::releaseMs},
    {"dsp-makeup", "补偿增益", "补偿压缩降低的音量。", -20, 20, 1, 0, 1, " dB", &RhineDspConfig::makeupDb},
    {"dsp-input", "输入增益", "调整进入限幅器的音量。", 0, 120, 5, 0, 10, " dB", &RhineDspConfig::inputDb},
    {"dsp-ceiling", "输出上限", "限制输出峰值。", -120, -1, 1, -8, 10, " dB", &RhineDspConfig::ceilingDb},
    {"dsp-recovery", "限幅释放", "控制峰值过后恢复的速度。", 20, 300, 5, 80, 1, " ms",
     &RhineDspConfig::recoveryMs},
    {"dsp-fx-balance", "平衡", "向左或向右移动声像。", -100, 100, 5, 0, 100, "", &RhineDspConfig::balance},
    {"dsp-fx-tempo", "延迟倍率", "调高后回声间隔更短。", 500, 2000, 25, 1000, 1000, "×",
     &RhineDspConfig::tempo},
    {"dsp-fx-damp", "阻尼", "控制回声的衰减。", 0, 1000, 25, 350, 1000, "%", &RhineDspConfig::damp},
    {"dsp-fx-filter", "滤波", "调低后回声更暗。", 200, 18000, 100, 6800, 1, " Hz", &RhineDspConfig::filterHz},
    {"dsp-fx-delay", "延迟", "改变回声到达的时间。", 10, 1600, 10, 240, 1, " ms", &RhineDspConfig::delayMs},
    {"dsp-fx-size", "空间", "改变反射声的展开程度。", 0, 1000, 25, 550, 1000, "%", &RhineDspConfig::roomSize},
    {"dsp-fx-mix", "混合", "调节效果声与原声的比例。", 0, 1000, 25, 250, 1000, "%", &RhineDspConfig::roomMix},
    {"dsp-fx-feedback", "反馈", "调高后回声持续更久。", 0, 950, 25, 350, 1000, "%",
     &RhineDspConfig::feedback},
    {"dsp-fx-width", "宽度", "改变左右声道的分离程度。", 0, 200, 5, 100, 100, "%", &RhineDspConfig::width},
    {"dsp-boost", "音量增强", "将音量提高到原来的 1 至 2 倍。", 100, 200, 5, 100, 100, "%",
     &RhineDspConfig::boost},
};
inline const Parameter *parameter(const QString &id) {
    for (const auto &p : parameters) {
        if (id == p.key) {
            return &p;
        }
    }
    return nullptr;
}

struct Preset {
    const char *key;
    const char *name;
    std::array<double, 10> db;
};
inline constexpr Preset presets[]{{"flat", "平直", {}},
                                  {"bass", "低音增强", {6, 5, 4, 2, 0, -1, -2, -2, -2, -2}},
                                  {"voice", "人声", {-2, -2, -1, 1, 3, 4, 3, 1, -1, -2}},
                                  {"treble", "高音增强", {-2, -2, -2, -1, 0, 1, 3, 4, 5, 6}},
                                  {"gentle", "柔和", {-.5, -.2, .3, .8, 1.1, .7, .2, .9, 1.2, .8}}};
inline const Preset *preset(const QString &id) {
    for (const auto &p : presets) {
        if (id == p.key) {
            return &p;
        }
    }
    return nullptr;
}
inline QString bandKey(int hz) {
    return QStringLiteral("dsp-band-%1").arg(hz);
}

// 在创建播放项目或更新设置时读取。图形 EQ 和架式滤波器分别构造，避免频率下标偏移。
inline std::optional<RhineDspConfig> read(const QSettings &settings) {
    const auto value = [&](const QString &key) { return settings.value("panel/" + key).toString(); };
    if (value("dsp-bypass") == "on") {
        return {};
    }
    RhineDspConfig config;
    const auto eq = value("dsp-eq");
    const auto *selected = preset(eq);
    const bool automatic =
        eq == "custom" &&
        AutoEq::apply(QJsonDocument::fromJson(value("dsp-profile").toUtf8()).object(), config);
    if (!automatic && (selected || eq == "custom")) {
        auto add = [&](float hz, float db, float q, uint32_t kind) {
            if (std::isfinite(db) && db != 0) {
                config.bands[config.count++] = {hz, std::clamp(db, -20.f, 20.f), q, kind};
            }
        };
        add(80, value("dsp-low").toFloat(), .7f, 1);
        for (size_t i = 0; i < frequencies.size(); ++i) {
            const int hz = frequencies[i];
            add(hz, selected ? float(selected->db[i]) : value(bandKey(hz)).toFloat(), 1, 0);
        }
        add(1000, value("dsp-mid").toFloat(), .8f, 0);
        add(12000, value("dsp-high").toFloat(), .7f, 2);
    }
    // 老版本允许单独使用前级；只有用户明确关闭 EQ 后才一并旁路。
    const auto gain =
        eq == "off" && !value("dsp-last-eq").isEmpty() ? 0 : std::clamp(value("dsp-gain").toInt(), -24, 24);
    config.preampDb = std::clamp(config.preampDb + gain, -24.f, 24.f);
    config.crossfeed = value("dsp-crossfeed") == "on";
    const auto space = value("dsp-space");
    if (space == "wide") {
        config.width = 1.25f;
    } else if (space == "room") {
        config.roomMix = 0.18f;
        config.filterHz = 6500;
        config.delayMs = 38;
        config.feedback = .25f;
    }
    for (const auto &p : parameters) {
        if (space != "fx" && QString::fromLatin1(p.key).startsWith("dsp-fx-")) {
            continue;
        }
        bool ok = false;
        const int raw = value(p.key).toInt(&ok);
        config.*p.field = float(ok ? std::clamp(raw, p.minimum, p.maximum) : p.initial) / p.scale;
    }
    if (value("dsp-convolver") == "on") {
        const auto ir = QJsonDocument::fromJson(value("dsp-ir").toUtf8()).object();
        const auto rate = ir["rate"].toInt(), channels = ir["channels"].toInt();
        const auto bytes = QByteArray::fromBase64(ir["samples"].toString().toLatin1(),
                                                  QByteArray::AbortOnBase64DecodingErrors);
        if (rate >= 8000 && rate <= 192000 && (channels == 1 || channels == 2) && !bytes.isEmpty() &&
            bytes.size() <= 16384 * channels * 4 && bytes.size() % (channels * 4) == 0) {
            auto samples = std::make_shared<std::vector<float>>(size_t(bytes.size() / 4));
            std::memcpy(samples->data(), bytes.constData(), bytes.size());
            if (std::all_of(samples->begin(), samples->end(),
                            [](float v) { return std::isfinite(v) && std::abs(v) <= 16; })) {
                config.impulse = samples;
                config.irRate = rate;
                config.irChannels = channels;
                config.irMix = std::clamp(settings.value("panel/dsp-ir-mix", 1000).toInt(), 0, 1000) * .001f;
            }
        }
    }
    config.compressor = value("dsp-compressor") == "on";
    config.limiter = config.preampDb > 0 || value("dsp-protect") == "on" || value("dsp-limiter") == "on";
    config.tuning432 = value("dsp-432") == "on";
    if (!config.tuning432 && !config.hasEffects()) {
        return {};
    }
    return config;
}
}

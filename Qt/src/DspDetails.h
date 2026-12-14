#pragma once

#include <QVariantMap>
#include <cmath>

#ifdef Q_OS_WIN
#include "AudioOutputFormat.h"

// Qt 使用 Int32 表示部分 24 位格式，有效位数以打开的 WASAPI 客户端为准。
inline QString wasapiSubmission(const QVariantMap &audio) {
    const auto rate = audio.value("outputSampleRateHz").toInt();
    const auto channels = audio.value("outputChannels").toInt();
    const auto format = audio.value("outputSampleFormat").toInt();
    const auto valid = audio.value("outputValidBits").toInt();
    const auto container = audio.value("outputContainerBits").toInt();
    if (audio.value("outputClientFormatStatus").toInt() != 1 || valid <= 0 || container < valid ||
        format == QAudioFormat::Float) {
        return AudioOutputFormat::describe(rate, channels, format);
    }
    const auto bits = valid == container
                          ? QStringLiteral("PCM %1 位").arg(valid)
                          : QStringLiteral("PCM %1 位有效 / %2 位容器").arg(valid).arg(container);
    return QStringLiteral("%1 Hz / %2 / %3 声道").arg(rate).arg(bits).arg(channels);
}
#endif

// F10 使用播放快照，不读取下一首才生效的设置。系统流或客户端格式都不能推断 DAC 位深。
inline QString dspDetails(const QVariantMap &audio, bool floatOutput, const QString &outputLabel = {}) {
    QString output = QStringLiteral("未知");
    if (!outputLabel.isEmpty()) {
        output = outputLabel;
    } else if (audio.value("routeSampleRateHz").toInt() > 0) {
        output = QStringLiteral("%1 Hz / %2 声道 / 位深未知 · 系统路由")
                     .arg(audio.value("routeSampleRateHz").toInt())
                     .arg(audio.value("routeChannels").toInt());
    } else if (audio.value("outputSystemFormatStatus").toInt() > 0) {
        const auto bits = audio.value("outputSystemIntegerBits").toInt();
        const auto type = bits > 0      ? QStringLiteral("Int%1").arg(bits)
                          : floatOutput ? QStringLiteral("Float32")
                                        : QStringLiteral("位深未知");
        output = QStringLiteral("%1 Hz / %2 声道 / %3 · 系统流")
                     .arg(audio.value("outputSystemSampleRateHz").toInt())
                     .arg(audio.value("outputSystemChannels").toInt())
                     .arg(type);
    }

    const bool active = audio.contains("dspBypass") && !audio.value("dspBypass").toBool();
    const auto rate = audio.value("dspRateHz").toInt();
    const auto bands = audio.value("dspBands").toInt();
    const auto toggle = [&](const char *key) {
        return active && audio.value(key).toBool() ? QStringLiteral("ON") : QStringLiteral("OFF");
    };
    const auto unknown = QStringLiteral("—");
    QString text = QStringLiteral("\n\nAudio Processing\nEngine  Flick DSP\nInput  ");
    if (active) {
        text += QStringLiteral("%1 Hz / %2 / Float32\nProcessing  %1 Hz / Float32 · %3 帧")
                    .arg(rate)
                    .arg(audio.value("dspChannels").toInt() == 2 ? "Stereo" : "Mono")
                    .arg(audio.value("dspFrames").toLongLong());
    } else {
        text += QStringLiteral("—\nProcessing  —");
    }
    text += QStringLiteral("\nOutput  ") + output;
    text += QStringLiteral("\n\nEqualizer  ");
    text += active && bands > 0 ? QStringLiteral("ON · %1 %2").arg(bands).arg(bands == 1 ? "band" : "bands")
                                : QStringLiteral("OFF");
    text += QStringLiteral("\nPreamp  ") +
            (active ? QString::number(audio.value("dspPreampDb").toDouble()) + " dB" : unknown);
    if (audio.value("dsp432").toBool()) {
        text += QStringLiteral("\nReference pitch  432 Hz");
    }
    text += QStringLiteral("\nAutoEQ  ") + toggle("dspAutoEq");
    text += QStringLiteral("\nCrossfeed  %1\nStereo FX  %2\nCompressor  %3"
                           "\nLimiter  %4\nConvolver  %5")
                .arg(toggle("dspCrossfeed"),
                     active && audio.value("dspBalance").toDouble() != 0
                         ? QStringLiteral("平衡 %1").arg(audio.value("dspBalance").toDouble())
                     : active && audio.value("dspRoom").toBool() ? QStringLiteral("房间混响")
                     : active && audio.value("dspWidth").toBool()
                         ? QStringLiteral("宽度 %1%")
                               .arg(qRound(100 * audio.value("dspStereoWidth", 1.).toDouble()))
                         : QStringLiteral("OFF"),
                     toggle("dspCompressor"), toggle("dspLimiter"), toggle("dspConvolver"));
    if (active) {
        text +=
            QStringLiteral("\nVolume boost  %1%").arg(qRound(100 * audio.value("dspBoost", 1.).toDouble()));
    }
    const auto time = [&](const char *key) {
        return active ? QString::number(audio.value(key).toDouble(), 'f', 2) + QStringLiteral(" µs")
                      : unknown;
    };
    const double peak = audio.value("dspPeakAmplitude").toDouble();
    text += QStringLiteral("\n\nDSP Time  %1 · 最近一次\nDSP Peak  %2 · 最长耗时\nSignal Peak  %3"
                           "\nClipping  %4 · ≥ 0 dBFS 样本\nBypass  %5")
                .arg(time("dspTimeUs"), time("dspPeakUs"),
                     !active    ? unknown
                     : peak > 0 ? QString::number(20 * std::log10(peak), 'f', 2) + " dBFS"
                                : QStringLiteral("−∞ dBFS"),
                     active ? audio.value("dspClipping").toString() : unknown,
                     active                                 ? QStringLiteral("OFF")
                     : audio.value("dspRequested").toBool() ? QStringLiteral("ON · 暂未处理")
                     : audio.value("dsp432").toBool()       ? QStringLiteral("ON · 仅旁路 Rust 音效")
                                                            : QStringLiteral("ON"));
    return text;
}

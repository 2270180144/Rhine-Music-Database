#pragma once

#include <QVariantMap>
#include <cmath>

// F10 使用播放快照，不读取下一首才生效的设置。Output 是系统观测值，不能推断 DAC 位深。
inline QString appleDspDetails(const QVariantMap &audio, bool floatOutput) {
    QString output = QStringLiteral("未知");
    if (audio.value("routeSampleRateHz").toInt() > 0) {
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
    text += QStringLiteral("\nAutoEQ  OFF · 未接入\nCrossfeed  %1\nStereo FX  %2\nCompressor  %3"
                           "\nLimiter  %4\nConvolver  OFF · 未接入")
                .arg(toggle("dspCrossfeed"),
                     active && audio.value("dspRoom").toBool()    ? QStringLiteral("房间混响")
                     : active && audio.value("dspWidth").toBool() ? QStringLiteral("加宽")
                                                                  : QStringLiteral("OFF"),
                     toggle("dspCompressor"), toggle("dspLimiter"));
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
                                                            : QStringLiteral("ON"));
    return text;
}

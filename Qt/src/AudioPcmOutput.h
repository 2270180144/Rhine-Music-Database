#pragma once
#include "AudioOutputFormat.h"
#include "AudioResampler.h"
#include "WindowsAudioOutput.h"
#if defined(Q_OS_WIN) && RHINE_DSP
#include "../audio-dsp/RhineDsp.h"
#include <optional>
class WindowsDsp;
#endif
#include <QAudioSink>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QTimer>
#include <functional>
#include <memory>

// Decoded buffers and controls are serialized on the player's thread.
// The platform backend services the device on its render thread.
class AudioPcmOutput {
  public:
    AudioPcmOutput();
    ~AudioPcmOutput();
    void reset(const QAudioDevice &device, AudioOutputFormat::Policy policy, qint64 positionMs = 0,
               const AudioOutputFormat::SystemFormat *observedSystem = nullptr);
    bool push(const QAudioBuffer &buffer);
    void finish();
    void pause(bool paused);
    void setVolume(float volume);
    qint64 position() const;
    QJsonObject snapshot() const;
#if defined(Q_OS_WIN) && RHINE_DSP
    void updateDsp(const RhineDspConfig *config);
    void setDsp(const std::optional<RhineDspConfig> &config) {
        dspConfig = config;
    }
#endif
    void setExclusive(bool enabled) {
        exclusive = enabled;
    }
    bool active() const {
#ifdef Q_OS_WIN
        if (native) {
            return true;
        }
#endif
        return bool(sink);
    }
    bool complete() const {
        return drained;
    }
    bool failed() const {
        return failure != 0;
    }
    std::function<void(bool)> backpressure;
    std::function<void()> completed;
    std::function<void()> errorOccurred;

  private:
    bool open(const QAudioFormat &source);
    void pump();
    void fail(int code);
    void updatePressure();
    QAudioDevice device;
    AudioOutputFormat::Policy policy = AudioOutputFormat::Policy::System;
    AudioOutputFormat::SystemFormat system;
    QAudioFormat input, submitted;
    std::unique_ptr<AudioResampler> resampler;
    std::unique_ptr<QAudioSink> sink;
#ifdef Q_OS_WIN
    // 记录新速度对应的输出时间，已经排队的旧音频仍按原速推进。
    struct SpeedChange {
        qint64 outputUs;
        bool tuned;
    };
    QList<SpeedChange> speedChanges;
#if RHINE_DSP
    std::optional<RhineDspConfig> dspConfig;
    std::unique_ptr<WindowsDsp> dsp;
#endif
    std::unique_ptr<WindowsAudioOutput> native;
    int wasapiError = 0;
    quint64 nativeSubmittedFrames = 0;
#endif
    bool exclusive = false;
    QIODevice *writer = nullptr;
    QTimer timer;
    QElapsedTimer consumptionClock;
    qint64 consumedUs = 0;
    QByteArray pending;
    qsizetype offset = 0;
    qint64 writtenBytes = 0, baseMs = 0, minimumMs = 0;
    qint64 conversionNs = 0, conversionMaxNs = 0, conversionCalls = 0;
    int failure = 0, underruns = 0, rebuilds = 0;
    quint64 generation = 0;
    float volume = .7f;
    bool paused = true, ending = false, drained = false, pressured = false, heard = false;
};

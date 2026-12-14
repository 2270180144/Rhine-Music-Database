#pragma once
#include "AudioResampler.h"
#include "DspStats.h"
#include <memory>

// 和 PCM 输出同线程、同生命周期。每次 seek 或设备重建都丢弃原滤波历史。
class WindowsDsp {
  public:
    explicit WindowsDsp(const RhineDspConfig &config) : stats(config) {
    }
    bool prepare(const QAudioFormat &source);
    bool process(QAudioBuffer &buffer);
    const QAudioFormat &format() const {
        return processing;
    }
    DspStats stats;

  private:
    QAudioFormat processing;
    AudioResampler toFloat;
    std::unique_ptr<RhineDsp, decltype(&rhine_dsp_destroy)> processor{nullptr, rhine_dsp_destroy};
};

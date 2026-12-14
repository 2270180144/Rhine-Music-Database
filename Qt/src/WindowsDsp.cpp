#include "WindowsDsp.h"
#include <QElapsedTimer>

bool WindowsDsp::prepare(const QAudioFormat &source) {
    processor.reset(rhine_dsp_create(&stats.config, source.sampleRate(), source.channelCount()));
    processing = source;
    stats.rate = 0;
    if (!processor) {
        return true;
    }
    // 只展开到交错浮点，不改变源采样率和声道。最终量化、抖动仍交给输出转换器。
    processing.setSampleFormat(QAudioFormat::Float);
    if (!toFloat.configure(source, processing)) {
        return false;
    }
    stats.prepare(source.sampleRate(), source.channelCount());
    return true;
}

bool WindowsDsp::process(QAudioBuffer &buffer) {
    if (!processor) {
        return true;
    }
    QByteArray bytes;
    if (!toFloat.convert(buffer, bytes) || bytes.size() != processing.bytesForFrames(buffer.frameCount())) {
        return false;
    }
    const auto count = buffer.frameCount();
    auto *samples = reinterpret_cast<float *>(bytes.data());
    QElapsedTimer clock;
    clock.start();
    rhine_dsp_process(processor.get(), samples, count);
    const auto elapsed = clock.nsecsElapsed();
    DspBlock block;
    block.measure(samples, size_t(count) * processing.channelCount());
    stats.record(block, count, elapsed);
    buffer = QAudioBuffer(bytes, processing, buffer.startTime());
    return true;
}

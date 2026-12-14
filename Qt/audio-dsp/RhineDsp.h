#pragma once

#include <cstdint>
#include <memory>
#include <vector>

// kind 对应峰值、低架和高架滤波器。所有参数只在创建处理器时读取。
struct RhineBand {
    float hz;
    float db;
    float q;
    uint32_t kind;
};

struct RhineDspParams {
    RhineBand bands[31]{};
    uint32_t count = 0;
    float preampDb = 0;
    uint32_t crossfeed = 0;
    float width = 1;
    float roomMix = 0;
    uint32_t compressor = 0;
    uint32_t limiter = 0;
    float thresholdDb = -18.0f;
    float ratio = 3.0f;
    float attackMs = 12.0f;
    float releaseMs = 140.0f;
    float makeupDb = 0.0f;
    float inputDb = 0.0f;
    float ceilingDb = -0.8f;
    float recoveryMs = 80.0f;
    float balance = 0.0f;
    float tempo = 1.0f;
    float damp = 0.35f;
    float filterHz = 6800.0f;
    float delayMs = 240.0f;
    float roomSize = 0.55f;
    float feedback = 0.35f;
    float boost = 1.0f;
    uint32_t autoEq = 0;
    float irMix = 0;
    uint32_t irRate = 0;
    uint32_t irChannels = 0;
};

// C++ 保持 IR 所有权，Rust 仅在创建时借用连续的交错样本。
struct RhineDspConfig : RhineDspParams {
    std::shared_ptr<const std::vector<float>> impulse;
    // 播放速度由平台时钟管理，Rust 处理器始终按源帧数进出。
    bool tuning432 = false;
    bool hasEffects() const {
        return irMix || count || preampDb || crossfeed || width != 1 || roomMix || balance || boost != 1 ||
               compressor || limiter;
    }
};

struct RhineDsp;
extern "C" {
RhineDsp *rhine_dsp_create_raw(const RhineDspParams *config, uint32_t rate, uint32_t channels,
                               const float *ir, uint32_t length);
void rhine_dsp_destroy(RhineDsp *dsp);
void rhine_dsp_reset(RhineDsp *dsp);
// 同一实例串行调用，缓冲区包含 frames × channels 个交错 Float32 样本。
void rhine_dsp_process(RhineDsp *dsp, float *samples, uint32_t frames);
}

inline RhineDsp *rhine_dsp_create(const RhineDspConfig *config, uint32_t rate, uint32_t channels) {
    if (!config) {
        return nullptr;
    }
    const auto &ir = config->impulse;
    return rhine_dsp_create_raw(config, rate, channels, ir ? ir->data() : nullptr,
                                ir ? uint32_t(ir->size()) : 0);
}

#pragma once

#include <cstdint>

// kind 对应峰值、低架和高架滤波器。所有参数只在创建处理器时读取。
struct RhineBand {
    float hz;
    float db;
    float q;
    uint32_t kind;
};

struct RhineDspConfig {
    RhineBand bands[31]{};
    uint32_t count = 0;
    float preampDb = 0;
    uint32_t crossfeed = 0;
    float width = 1;
    float roomMix = 0;
    uint32_t compressor = 0;
    uint32_t limiter = 0;
};

struct RhineDsp;
extern "C" {
RhineDsp *rhine_dsp_create(const RhineDspConfig *config, uint32_t rate, uint32_t channels);
void rhine_dsp_destroy(RhineDsp *dsp);
void rhine_dsp_reset(RhineDsp *dsp);
// 同一实例串行调用，缓冲区包含 frames × channels 个交错 Float32 样本。
void rhine_dsp_process(RhineDsp *dsp, float *samples, uint32_t frames);
}

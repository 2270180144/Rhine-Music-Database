#include "RhineDsp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace {
void check(bool ok, const char *name) {
    if (!ok) {
        std::fprintf(stderr, "DSP regression: %s\n", name);
        std::exit(1);
    }
}

auto create(const RhineDspConfig &config, unsigned channels = 2) {
    auto *ptr = rhine_dsp_create(&config, 48000, channels);
    check(ptr, "create");
    return std::unique_ptr<RhineDsp, decltype(&rhine_dsp_destroy)>(ptr, rhine_dsp_destroy);
}

void checkFrequency(float hz) {
    RhineDspConfig config;
    config.bands[0] = {hz, -6, 1, 0};
    config.count = 1;
    auto dsp = create(config, 1);
    // 用整周期步进正弦扫频，稳态能量与 Q=1 峰值滤波器的理论响应比较。
    constexpr double radians = 6.283185307179586 / 48000;
    const double center = hz * radians;
    const double gain = std::pow(10.0, -6.0 / 20);
    std::vector<float> pcm(48000);
    for (int tone : {20,   32,   48,   64,   96,   125,  180,  250,   360,   500,  720,
                     1000, 1440, 2000, 2880, 4000, 5760, 8000, 11520, 16000, 20000}) {
        const double w = tone * radians;
        for (size_t i = 0; i < pcm.size(); ++i) {
            pcm[i] = std::sin(w * i);
        }
        rhine_dsp_process(dsp.get(), pcm.data(), pcm.size());
        double energy = 0;
        for (size_t i = 24000; i < pcm.size(); ++i) {
            energy += pcm[i] * pcm[i];
        }
        const double x = (std::cos(w) - std::cos(center)) / (0.5 * std::sin(center) * std::sin(w));
        const double expected = 10 * std::log10((x * x + gain) / (x * x + 1 / gain));
        check(std::abs(10 * std::log10(energy / 12000) - expected) < 0.1, "band sweep response");
    }
}
}

int main() {
    RhineDspConfig config;
    check(!rhine_dsp_create(&config, 48000, 6), "reject surround");
    check(!rhine_dsp_create(&config, 0, 2), "reject rate");
    config.count = 32;
    check(!rhine_dsp_create(&config, 48000, 2), "reject excessive bands");
    config.count = 0;
    const std::vector<float> input{0.3f, -0.4f, 0.8f, -0.0f};
    auto pcm = input;
    auto *bypass = rhine_dsp_create(&config, 48000, 2);
    check(!bypass, "no processor when disabled");
    rhine_dsp_process(bypass, pcm.data(), 2);
    check(std::memcmp(pcm.data(), input.data(), input.size() * sizeof(float)) == 0, "bit-exact bypass");
    for (float hz : {32, 64, 125, 250, 500, 1000, 2000, 4000, 8000, 16000}) {
        checkFrequency(hz);
    }
    config.crossfeed = 1;
    check(!rhine_dsp_create(&config, 48000, 1), "mono crossfeed bypass");
    config = {};
    config.count = 1;
    config.bands[0] = {16000, 3, 1, 0};
    check(!rhine_dsp_create(&config, 32000, 2), "Nyquist bypass");
    config = {};
    config.preampDb = -6;
    auto dsp = create(config);
    rhine_dsp_process(dsp.get(), pcm.data(), 2);
    check(std::abs(pcm[0] / input[0] - 0.501187f) < 0.0001f, "preamp");
    config.preampDb = 6;
    config.limiter = 1;
    dsp = create(config);
    pcm.assign(96000, 1);
    rhine_dsp_process(dsp.get(), pcm.data(), 48000);
    check(*std::max_element(pcm.begin(), pcm.end()) <= 1 && pcm.back() < 0.93f, "limiter");
    config = {};
    config.compressor = 1;
    dsp = create(config);
    pcm.assign(96000, 1);
    rhine_dsp_process(dsp.get(), pcm.data(), 48000);
    check(pcm.back() < 0.3f && pcm.back() > 0.2f, "compressor");
    config = {};
    config.width = 1.5f;
    dsp = create(config);
    pcm = {0.4f, -0.4f};
    rhine_dsp_process(dsp.get(), pcm.data(), 1);
    check(std::abs(pcm[0] - 0.6f) < 0.00001f && pcm[1] == -pcm[0], "width");
    config = {};
    config.roomMix = 0.25f;
    dsp = create(config);
    pcm.assign(8192, 0);
    pcm[0] = 0.5f;
    rhine_dsp_process(dsp.get(), pcm.data(), 4096);
    check(std::any_of(pcm.begin() + 128, pcm.end(), [](float x) { return x != 0; }), "room tail");
    rhine_dsp_reset(dsp.get());
    rhine_dsp_process(dsp.get(), pcm.data(), 64);
    rhine_dsp_reset(dsp.get());
    std::fill(pcm.begin(), pcm.end(), 0);
    rhine_dsp_process(dsp.get(), pcm.data(), 4096);
    check(pcm == std::vector<float>(8192), "no tail after seek");
    config = {};
    config.count = 1;
    config.bands[0] = {32, 12, 0.7f, 1};
    for (unsigned rate : {44100, 96000, 192000, 384000}) {
        auto *highRate = rhine_dsp_create(&config, rate, 1);
        if (!highRate && rate == 384000) {
            continue;
        }
        check(highRate, "high rate");
        pcm.assign(rate, 0.1f);
        rhine_dsp_process(highRate, pcm.data(), rate);
        check(std::all_of(pcm.begin(), pcm.end(), [](float x) { return std::abs(x) < 1; }), "stable EQ");
        rhine_dsp_destroy(highRate);
    }
    config.crossfeed = 1;
    config.roomMix = 0.25f;
    config.bands[0] = {200, 3, 0.7f, 1};
    config.count = 1;
    dsp = create(config);
    pcm.assign(96000, 0);
    pcm.front() = 0.5f;
    rhine_dsp_process(dsp.get(), pcm.data(), 48000);
    check(pcm[1] != 0, "crossfeed");
    const auto reference = pcm;
    rhine_dsp_reset(dsp.get());
    std::fill(pcm.begin(), pcm.end(), 0);
    pcm.front() = 0.5f;
    for (int i = 0; i < 48000; i += 240) {
        rhine_dsp_process(dsp.get(), pcm.data() + i * 2, 240);
    }
    check(pcm == reference, "seek reset and block boundaries");
    config.compressor = 1;
    config.limiter = 1;
    dsp = create(config);
    std::fill(pcm.begin(), pcm.end(), 0);
    rhine_dsp_process(dsp.get(), pcm.data(), 48000);
    check(std::all_of(pcm.begin(), pcm.end(), [](float x) { return std::isfinite(x) && x == 0; }),
          "silent input with effects");
}

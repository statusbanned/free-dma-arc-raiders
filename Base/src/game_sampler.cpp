// C++20, Windows x64, BasePanel: background game snapshot sampler.
#include "game_sampler.h"
#include "frame_pacer.h"
#include <algorithm>
#include <chrono>

namespace base {

GameSampler::~GameSampler() {
    stop();
}

void GameSampler::start(DmaClient* dma, GameModule* module, float rate_hz) {
    stop();
    dma_ = dma;
    module_ = module;
    rate_hz_.store(std::clamp(rate_hz, 1.f, 300.f));
    worker_ = std::jthread([this](std::stop_token stop) { run(stop); });
}

void GameSampler::stop() {
    if (worker_.joinable()) {
        worker_.request_stop();
        worker_.join();
    }
}

void GameSampler::set_rate(float rate_hz) {
    rate_hz_.store(std::clamp(rate_hz, 1.f, 300.f));
}

Snapshot GameSampler::latest() const {
    std::lock_guard lock(mutex_);
    return latest_;
}

void GameSampler::run(std::stop_token stop) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    FramePacer pacer;
    auto rate_mark = std::chrono::steady_clock::now();
    auto nextTick = std::chrono::steady_clock::now();
    auto nextMaintain = std::chrono::steady_clock::time_point{};
    unsigned long samples = 0;
    while (!stop.stop_requested()) {
        const auto tick = std::chrono::steady_clock::now();
        Snapshot sample;
        sample.status = "DMA not connected";
        if (dma_ && module_ && dma_->Connected()) {
            const auto started = std::chrono::steady_clock::now();
            try {
                module_->sample(*dma_, sample);
            } catch (...) {
                sample = {};
                sample.status = "sampler exception";
            }
            sample.work_ms = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - started).count();
            // TLB partial refresh is throttled (~66 Hz) so it does not steal a
            // significant part of a 144-240 Hz sample budget.
            if (nextMaintain == std::chrono::steady_clock::time_point{} ||
                std::chrono::steady_clock::now() >= nextMaintain) {
                dma_->Maintain();
                nextMaintain = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            }
        }
        {
            std::lock_guard lock(mutex_);
            latest_ = std::move(sample);
        }
        ++samples;
        const auto elapsed = tick - rate_mark;
        if (elapsed >= std::chrono::seconds(1)) {
            measured_rate_.store(static_cast<float>(samples) /
                std::chrono::duration<float>(elapsed).count());
            samples = 0;
            rate_mark = tick;
        }
        const auto step = std::chrono::nanoseconds(
            static_cast<long long>(1e9 / std::max(1.f, rate_hz_.load())));
        nextTick += step;
        const auto afterWork = std::chrono::steady_clock::now();
        if (nextTick < afterWork - step) nextTick = afterWork;
        pacer.WaitUntil(nextTick);
    }
}

} // namespace base

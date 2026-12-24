// C++20, Windows x64, BasePanel: background game snapshot sampler.
#pragma once
#include <atomic>
#include <mutex>
#include <thread>
#include "game_api.h"

namespace base {

class GameSampler {
public:
    GameSampler() = default;
    ~GameSampler();
    GameSampler(const GameSampler&) = delete;
    GameSampler& operator=(const GameSampler&) = delete;

    void start(DmaClient* dma, GameModule* module, float rate_hz);
    void stop();
    void set_rate(float rate_hz);
    Snapshot latest() const;
    float measured_rate() const { return measured_rate_.load(); }

private:
    void run(std::stop_token stop);
    DmaClient* dma_{};
    GameModule* module_{};
    std::atomic<float> rate_hz_{60.f};
    mutable std::mutex mutex_;
    Snapshot latest_;
    std::atomic<float> measured_rate_{};
    std::jthread worker_;
};

} // namespace base

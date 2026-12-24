// C++20, Windows x64, BasePanel: aim smoothing curves (EMA / Linear / Bezier / ABCurves).
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include "ABCurves/ABCurvesPlanner.h"
#include "ABCurves/ABCurvesRenderer.h"

namespace base {

enum class AimSmoothMode : int {
    Ema = 0,
    Linear = 1,
    Bezier = 2,
    AbCurves = 3,
};

struct AimCurveSettings {
    int algorithm{0};              // 0 EMA, 1 Linear, 2 Bezier, 3 ABCurves
    float speed{1.00f};            // EMA gain (existing Speed slider)
    float smoothness{0.35f};       // EMA alpha / curve response time
    float curve_speed{1.0f};       // 0.25 .. 3.0 travel speed multiplier for Linear/Bezier/ABCurves
    float bezier_bend{0.35f};      // 0.0 .. 1.0 lateral curve factor for Bezier
    float abcurves_scale{1.0f};    // 0.25 .. 4.0 scale into ABCurves common angular counts
    bool abcurves_renderer{false}; // 1 kHz GRU packet renderer
    int abcurves_seed{0};          // 0 = random per target, > 0 = fixed seed
    float deadzone_px{1.5f};
};

struct AimCurveState {
    std::size_t target_index{std::numeric_limits<std::size_t>::max()};
    bool has_target{};
    float residual_x{};
    float residual_y{};
    float smoothed_x{};
    float smoothed_y{};
    float curve_initial_dist{};
    float curve_t{};
    float curve_bend_sign{1.f};
    float curve_normal_x{};
    float curve_normal_y{};
    std::chrono::steady_clock::time_point last_tick{};
    bool has_last_tick{};
    Base::ABCurves::ContinuousStream ab_planner;
    Base::ABCurves::RendererStream ab_renderer;
    bool ab_planner_ready{};
    std::uint64_t ab_seed{};
};

inline void reset_aim_curve(AimCurveState& state) {
    state.target_index = std::numeric_limits<std::size_t>::max();
    state.has_target = false;
    state.residual_x = 0.f;
    state.residual_y = 0.f;
    state.smoothed_x = 0.f;
    state.smoothed_y = 0.f;
    state.curve_initial_dist = 0.f;
    state.curve_t = 0.f;
    state.curve_bend_sign = 1.f;
    state.curve_normal_x = 0.f;
    state.curve_normal_y = 0.f;
    state.last_tick = {};
    state.has_last_tick = false;
    state.ab_planner_ready = false;
    state.ab_seed = 0;
    state.ab_renderer.Reset();
}

namespace detail {

inline float aim_curve_response_ms(float smoothness) {
    // ARC smoothness is 0..0.95; map it to the reference 20..92 ms response window.
    return 15.f + 80.f * std::clamp(smoothness, 0.f, 0.95f);
}

inline std::uint64_t make_ab_seed(int configured_seed, std::size_t target_index,
    std::chrono::steady_clock::time_point now) {
    if (configured_seed > 0) return static_cast<std::uint64_t>(configured_seed);
    const auto ticks = static_cast<std::uint64_t>(
        now.time_since_epoch().count());
    return (static_cast<std::uint64_t>(target_index) + 1ull) * 0x9E3779B97F4A7C15ull ^ ticks;
}

inline float clamp_count(float value) {
    return std::clamp(value, -32767.f, 32767.f);
}

inline void quantize_curve_step(AimCurveState& state, float step_x, float step_y,
    int& move_x, int& move_y) {
    state.residual_x = std::clamp(state.residual_x + step_x, -32767.f, 32767.f);
    state.residual_y = std::clamp(state.residual_y + step_y, -32767.f, 32767.f);
    move_x = std::clamp(static_cast<int>(std::lround(state.residual_x)), -32767, 32767);
    move_y = std::clamp(static_cast<int>(std::lround(state.residual_y)), -32767, 32767);
    state.residual_x -= static_cast<float>(move_x);
    state.residual_y -= static_cast<float>(move_y);
}

inline void apply_packet_renderer_or_quantize(AimCurveState& state, float step_x, float step_y,
    float dt_sec, const AimCurveSettings& cfg, int& move_x, int& move_y) {
    if (cfg.abcurves_renderer && Base::ABCurves::RendererStream::Available()) {
        if (!state.ab_renderer.Active()) {
            if (!state.ab_seed) state.ab_seed = make_ab_seed(cfg.abcurves_seed, state.target_index, state.last_tick);
            state.ab_renderer.Begin(state.ab_seed);
        }
        const auto report = state.ab_renderer.Step(step_x, step_y, dt_sec, 127);
        move_x = report.dx;
        move_y = report.dy;
        state.residual_x = 0.f;
        state.residual_y = 0.f;
        return;
    }
    quantize_curve_step(state, step_x, step_y, move_x, move_y);
}

inline void compute_bezier_step(AimCurveState& state, float delta_x, float delta_y,
    float dt_sec, const AimCurveSettings& cfg, float& step_x, float& step_y) {
    const float dist = std::hypot(delta_x, delta_y);
    const float response_ms = aim_curve_response_ms(cfg.smoothness);
    const float speed_mul = std::clamp(cfg.curve_speed, 0.25f, 3.f);
    const float duration = std::clamp(response_ms * 0.0045f / speed_mul, 0.035f, 0.90f);
    const float prev_t = state.curve_t;
    state.curve_t = std::min(1.f, state.curve_t + dt_sec / duration);
    const auto cubic_progress = [](float u) {
        const float inv = 1.f - u;
        return 3.f * inv * inv * u * 0.15f + 3.f * inv * u * u * 0.85f + u * u * u;
    };
    const float p_prev = cubic_progress(prev_t);
    const float p_cur = cubic_progress(state.curve_t);
    const float rem_frac = std::max(1e-3f, 1.f - p_prev);
    const float step_frac = state.curve_t >= 0.999f
        ? std::min(1.f, 1.f - std::exp(-dt_sec * 1000.f / std::max(6.f, response_ms * 0.6f)))
        : std::clamp((p_cur - p_prev) / rem_frac, 0.f, 1.f);
    const float bend = std::clamp(cfg.bezier_bend, 0.f, 1.f);
    const float inv = 1.f - state.curve_t;
    const float arc = 3.f * inv * inv * state.curve_t + 3.f * inv * state.curve_t * state.curve_t * 0.65f;
    float nx = -delta_y / dist;
    float ny = delta_x / dist;
    if (state.curve_normal_x * nx + state.curve_normal_y * ny < 0.f) {
        nx = -nx;
        ny = -ny;
    }
    const float lateral = state.curve_bend_sign * bend * 0.35f * dist * arc * (1.f - state.curve_t);
    step_x = delta_x * step_frac + nx * lateral * step_frac;
    step_y = delta_y * step_frac + ny * lateral * step_frac;
}

} // namespace detail

// Advances the selected aim smoothing curve by one frame. target_index must stay
// stable while the same target is tracked; call reset_aim_curve when aim stops.
inline void compute_aim_curve(AimCurveState& state, std::size_t target_index,
    float delta_x, float delta_y, const AimCurveSettings& cfg,
    std::chrono::steady_clock::time_point now, int& move_x, int& move_y) {
    move_x = 0;
    move_y = 0;
    if (!std::isfinite(delta_x) || !std::isfinite(delta_y)) return;
    const int algorithm = std::clamp(cfg.algorithm, 0, 3);
    const bool target_changed = !state.has_target || state.target_index != target_index;
    if (target_changed) {
        state.target_index = target_index;
        state.has_target = true;
        state.residual_x = 0.f;
        state.residual_y = 0.f;
        state.curve_initial_dist = 0.f;
        state.curve_t = 0.f;
        state.curve_bend_sign = ((static_cast<unsigned>(target_index) ^
            (static_cast<unsigned>(target_index) >> 3)) & 1u) ? 1.f : -1.f;
        state.curve_normal_x = 0.f;
        state.curve_normal_y = 0.f;
        state.last_tick = {};
        state.has_last_tick = false;
        state.ab_planner_ready = false;
        state.ab_seed = detail::make_ab_seed(cfg.abcurves_seed, target_index, now);
        state.ab_renderer.Reset();
        if (algorithm == 0) {
            state.smoothed_x = delta_x;
            state.smoothed_y = delta_y;
        } else {
            state.smoothed_x = 0.f;
            state.smoothed_y = 0.f;
        }
    }
    float dt_sec = 0.006f;
    if (state.has_last_tick) {
        dt_sec = std::chrono::duration<float>(now - state.last_tick).count();
        dt_sec = std::clamp(dt_sec, 0.001f, 0.05f);
    }
    state.last_tick = now;
    state.has_last_tick = true;

    if (algorithm == 0) {
        // Legacy EMA path: keep existing ARC behavior bit-for-bit when no renderer is enabled.
        const float alpha = 1.f - std::clamp(cfg.smoothness, 0.f, 0.95f);
        state.smoothed_x += (delta_x - state.smoothed_x) * alpha;
        state.smoothed_y += (delta_y - state.smoothed_y) * alpha;
        constexpr float kDeadzonePixels = 1.5f;
        const bool inside_x = std::fabs(delta_x) <= kDeadzonePixels;
        const bool inside_y = std::fabs(delta_y) <= kDeadzonePixels;
        const float error_x = inside_x ? 0.f : state.smoothed_x;
        const float error_y = inside_y ? 0.f : state.smoothed_y;
        if (inside_x) state.residual_x = 0.f;
        if (inside_y) state.residual_y = 0.f;
        const float step_x = std::clamp(error_x * std::max(0.f, cfg.speed), -500.f, 500.f);
        const float step_y = std::clamp(error_y * std::max(0.f, cfg.speed), -500.f, 500.f);
        if (cfg.abcurves_renderer && Base::ABCurves::RendererStream::Available()) {
            detail::apply_packet_renderer_or_quantize(state, step_x, step_y, dt_sec, cfg, move_x, move_y);
        } else {
            state.residual_x += step_x;
            state.residual_y += step_y;
            move_x = std::clamp(static_cast<int>(std::lround(state.residual_x)), -32767, 32767);
            move_y = std::clamp(static_cast<int>(std::lround(state.residual_y)), -32767, 32767);
            state.residual_x -= static_cast<float>(move_x);
            state.residual_y -= static_cast<float>(move_y);
        }
        return;
    }

    const float dist = std::hypot(delta_x, delta_y);
    if (dist <= std::max(0.f, cfg.deadzone_px)) {
        state.residual_x = 0.f;
        state.residual_y = 0.f;
        return;
    }
    const float response_ms = detail::aim_curve_response_ms(cfg.smoothness);
    const float speed_mul = std::clamp(cfg.curve_speed, 0.25f, 3.f);
    const float max_step = 8000.f * dt_sec;
    float step_x = 0.f;
    float step_y = 0.f;

    if (algorithm == 1) {
        const float px_per_sec = (14000.f / std::max(8.f, response_ms)) * speed_mul;
        const float step_px = std::min(dist, px_per_sec * dt_sec);
        step_x = (delta_x / dist) * step_px;
        step_y = (delta_y / dist) * step_px;
    } else {
        const bool use_ab = algorithm == 3 && Base::ABCurves::ContinuousStream::Available();
        if (use_ab) {
            const float ab_scale = std::clamp(cfg.abcurves_scale, 0.25f, 4.f);
            if (!state.ab_planner_ready) {
                state.ab_planner.Reset(state.ab_seed ? state.ab_seed : 7ull);
                state.ab_planner_ready = true;
            }
            const double err_x = static_cast<double>(delta_x) * ab_scale;
            const double err_y = -static_cast<double>(delta_y) * ab_scale;
            const double ab_dt = static_cast<double>(std::clamp(dt_sec * speed_mul, 0.001f, 0.05f));
            const auto ab_delta = state.ab_planner.StepTowardError(err_x, err_y, ab_dt);
            step_x = static_cast<float>(ab_delta.dx / ab_scale);
            step_y = static_cast<float>(-ab_delta.dy / ab_scale);
        } else {
            // Bezier: also the fallback when abcurves_continuous.bin is unavailable.
            if (state.curve_initial_dist <= 0.f || dist > state.curve_initial_dist * 1.45f) {
                state.curve_initial_dist = dist;
                state.curve_t = 0.f;
                state.curve_normal_x = -delta_y / dist;
                state.curve_normal_y = delta_x / dist;
            }
            detail::compute_bezier_step(state, delta_x, delta_y, dt_sec, cfg, step_x, step_y);
        }
    }
    const float len = std::hypot(step_x, step_y);
    if (len > max_step && len > 0.f) {
        step_x *= max_step / len;
        step_y *= max_step / len;
    }
    detail::apply_packet_renderer_or_quantize(state, step_x, step_y, dt_sec, cfg, move_x, move_y);
}

} // namespace base

// C++20, Windows x64, BasePanel: aim smoothing curve tests (EMA, Linear, Bezier, ABCurves).
#include "aim_curves.h"
#include "aim_math.h"
#include <cmath>
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <string>

int main() {
    try {
        const auto check = [](bool value, const char* message) { if (!value) throw std::runtime_error(message); };
        const auto finite_move = [](int x, int y) { return x != 0 || y != 0; };
        using Clock = std::chrono::steady_clock;

        check(Base::ABCurves::ContinuousStream::EnsureLoaded(),
            "abcurves_continuous.bin did not load from the test executable directory");
        check(Base::ABCurves::ContinuousStream::Available(), "ABCurves planner unavailable");
        check(Base::ABCurves::RendererStream::Available(), "ABCurves renderer unavailable");

        const auto now = Clock::now();
        base::AimCurveSettings cfg;
        cfg.smoothness = 0.35f;
        cfg.curve_speed = 1.f;
        cfg.abcurves_scale = 1.f;
        cfg.abcurves_seed = 7;
        cfg.abcurves_renderer = false;

        // EMA must remain compatible with the legacy single-step path.
        {
            base::AimCurveState curved;
            base::AimSmoothingState legacy;
            cfg.algorithm = 0;
            int cx = 0, cy = 0, lx = 0, ly = 0;
            base::compute_aim_curve(curved, 5, 40.f, -20.f, cfg, now, cx, cy);
            const auto now2 = now + std::chrono::milliseconds(4);
            base::compute_aim_move(legacy, 5, 40.f, -20.f, cfg.speed, cfg.smoothness, lx, ly);
            check(cx == lx && cy == ly, "EMA curve differs from legacy compute_aim_move");
            int cx2 = 0, cy2 = 0, lx2 = 0, ly2 = 0;
            base::compute_aim_curve(curved, 5, 35.f, -15.f, cfg, now2, cx2, cy2);
            base::compute_aim_move(legacy, 5, 35.f, -15.f, cfg.speed, cfg.smoothness, lx2, ly2);
            check(cx2 == lx2 && cy2 == ly2, "EMA curve differs on second frame");
        }

        // Linear: moves toward the target without overshooting the sign.
        {
            base::AimCurveState state;
            cfg.algorithm = 1;
            int total_x = 0, total_y = 0;
            float rem_x = 120.f, rem_y = 80.f;
            for (int i = 0; i < 80; ++i) {
                int x = 0, y = 0;
                base::compute_aim_curve(state, 1, rem_x, rem_y, cfg, now + std::chrono::milliseconds(i * 4), x, y);
                check(std::abs(x) <= 400 && std::abs(y) <= 400, "Linear step out of bounds");
                total_x += x;
                total_y += y;
                rem_x -= static_cast<float>(x);
                rem_y -= static_cast<float>(y);
                if (std::hypot(rem_x, rem_y) <= cfg.deadzone_px) break;
            }
            check(total_x > 0 && total_y > 0, "Linear did not move toward target");
            check(total_x <= 122 && total_y <= 82, "Linear overshot the target");
        }

        // Bezier: bends toward target and respects carry quantization.
        {
            base::AimCurveState state;
            cfg.algorithm = 2;
            int total_x = 0, total_y = 0;
            float rem_x = 100.f, rem_y = 60.f;
            for (int i = 0; i < 160; ++i) {
                int x = 0, y = 0;
                base::compute_aim_curve(state, 2, rem_x, rem_y, cfg, now + std::chrono::milliseconds(i * 4), x, y);
                total_x += x;
                total_y += y;
                rem_x -= static_cast<float>(x);
                rem_y -= static_cast<float>(y);
                if (std::hypot(rem_x, rem_y) <= cfg.deadzone_px) break;
            }
            check(total_x > 0 && total_y > 0, "Bezier did not move toward target");
            check(total_x <= 102 && total_y <= 62, "Bezier overshot the target");
        }

        // ABCurves planner: model-driven stream makes progress toward target.
        {
            base::AimCurveState state;
            cfg.algorithm = 3;
            int total_x = 0, total_y = 0;
            float rem_x = 80.f, rem_y = 40.f;
            for (int i = 0; i < 240; ++i) {
                int x = 0, y = 0;
                base::compute_aim_curve(state, 3, rem_x, rem_y, cfg, now + std::chrono::milliseconds(i * 4), x, y);
                total_x += x;
                total_y += y;
                rem_x -= static_cast<float>(x);
                rem_y -= static_cast<float>(y);
                if (std::hypot(rem_x, rem_y) <= cfg.deadzone_px) break;
            }
            check(total_x > 0 && total_y > 0, "ABCurves did not move toward target");
            check(total_x <= 82 && total_y <= 42, "ABCurves overshot the target");
        }

        // Reset and target change must not leak old residual into a new target.
        {
            base::AimCurveState state;
            cfg.algorithm = 3;
            int x = 0, y = 0;
            base::compute_aim_curve(state, 3, 80.f, 40.f, cfg, now, x, y);
            base::reset_aim_curve(state);
            check(!state.has_target && state.residual_x == 0.f && state.residual_y == 0.f,
                "reset_aim_curve did not clear state");
            base::compute_aim_curve(state, 4, -80.f, -40.f, cfg, now + std::chrono::milliseconds(5), x, y);
            int last_x = 0, last_y = 0;
            for (int i = 0; i < 60; ++i)
                base::compute_aim_curve(state, 4, -80.f, -40.f, cfg, now + std::chrono::milliseconds(10 + i * 4), last_x, last_y);
            check(last_x <= 0 && last_y <= 0, "target change leaked previous direction");
            (void)finite_move;
        }

        // Optional 1 kHz ABCurves packet renderer path.
        {
            base::AimCurveState state;
            cfg.algorithm = 3;
            cfg.abcurves_renderer = true;
            int total_x = 0, total_y = 0;
            float rem_x = 60.f, rem_y = 30.f;
            for (int i = 0; i < 240; ++i) {
                int x = 0, y = 0;
                base::compute_aim_curve(state, 5, rem_x, rem_y, cfg, now + std::chrono::milliseconds(i * 4), x, y);
                check(std::abs(x) <= 127 && std::abs(y) <= 127, "packet renderer exceeded HID limit");
                total_x += x;
                total_y += y;
                rem_x -= static_cast<float>(x);
                rem_y -= static_cast<float>(y);
                if (std::hypot(rem_x, rem_y) <= cfg.deadzone_px) break;
            }
            check(total_x > 0 && total_y > 0, "ABCurves packet renderer did not move toward target");
        }

        std::cout << "Aim curve tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << std::endl;
        return 1;
    }
}

// C++20, Windows x64, BasePanel: projection, vector and distance-color helpers.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "game_api.h"

namespace base {

struct ScreenPoint {
    float x{};
    float y{};
    float w{};
    bool visible{};
};

inline Vec3 subtract(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline float dot_product(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

inline float vector_length(const Vec3& v) {
    return std::sqrt(dot_product(v, v));
}

inline float distance_3d(const Vec3& a, const Vec3& b) {
    return vector_length(subtract(a, b));
}

// Projects a world position through a row-vector view-projection matrix.
// clip = [x y z 1] * matrix, so translation lives in m[12..14].
inline bool project_point(const Mat4& vp, const Vec3& point, float width, float height, ScreenPoint& out) {
    out = {};
    if (!(width > 0.f) || !(height > 0.f)) return false;
    const float cx = point.x * vp.m[0] + point.y * vp.m[4] + point.z * vp.m[8] + vp.m[12];
    const float cy = point.x * vp.m[1] + point.y * vp.m[5] + point.z * vp.m[9] + vp.m[13];
    const float cz = point.x * vp.m[2] + point.y * vp.m[6] + point.z * vp.m[10] + vp.m[14];
    const float cw = point.x * vp.m[3] + point.y * vp.m[7] + point.z * vp.m[11] + vp.m[15];
    if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz) || !std::isfinite(cw) || cw <= 1e-4f)
        return false;
    const float ndc_x = cx / cw;
    const float ndc_y = cy / cw;
    out.x = (ndc_x * 0.5f + 0.5f) * width;
    out.y = (0.5f - ndc_y * 0.5f) * height;
    out.w = cw;
    out.visible = ndc_x >= -1.f && ndc_x <= 1.f && ndc_y >= -1.f && ndc_y <= 1.f;
    return true;
}

// Builds a row-vector view-projection from a POV camera basis (UE5-style axes:
// forward/right/up, horizontal FOV in degrees). Matches the UE5 world-to-screen
// formula: ndc_x = (d.right)/(tan(fov/2)*aspect*d.forward), ndc_y = (d.up)/(tan(fov/2)*d.forward).
inline Mat4 view_projection_from_camera(const Vec3& location, const Vec3& right, const Vec3& up,
    const Vec3& forward, float horizontal_fov_deg, float aspect) {
    Mat4 out{};
    if (!(aspect > 0.01f) || !(horizontal_fov_deg > 1.f) || !(horizontal_fov_deg < 179.f) ||
        !std::isfinite(aspect) || !std::isfinite(horizontal_fov_deg)) return out;
    const double tan_half = std::tan(static_cast<double>(horizontal_fov_deg) * 3.14159265358979323846 / 360.0);
    if (!(tan_half > 1e-6)) return out;
    const double sx = tan_half * static_cast<double>(aspect);
    const double sy = tan_half;
    const double dot_r = location.x * right.x + location.y * right.y + location.z * right.z;
    const double dot_u = location.x * up.x + location.y * up.y + location.z * up.z;
    const double dot_f = location.x * forward.x + location.y * forward.y + location.z * forward.z;
    out.m[0] = static_cast<float>(right.x / sx);
    out.m[4] = static_cast<float>(right.y / sx);
    out.m[8] = static_cast<float>(right.z / sx);
    out.m[12] = static_cast<float>(-dot_r / sx);
    out.m[1] = static_cast<float>(up.x / sy);
    out.m[5] = static_cast<float>(up.y / sy);
    out.m[9] = static_cast<float>(up.z / sy);
    out.m[13] = static_cast<float>(-dot_u / sy);
    out.m[2] = 0.f;
    out.m[6] = 0.f;
    out.m[10] = 1.f;
    out.m[14] = 0.f;
    out.m[3] = forward.x;
    out.m[7] = forward.y;
    out.m[11] = forward.z;
    out.m[15] = static_cast<float>(-dot_f);
    return out;
}

inline std::array<float, 3> distance_gradient(float distance, float max_distance) {
    const float t = max_distance > 0.f ? std::clamp(distance / max_distance, 0.f, 1.f) : 0.f;
    return {t, 1.f - t, 0.25f};
}

} // namespace base

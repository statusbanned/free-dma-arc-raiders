// C++20, Windows x64, BasePanel ARC Raiders module: POV camera to projection helpers.
#pragma once
#include <cmath>
#include "../esp_math.h"

namespace arc {

struct CameraPov {
    double x{};
    double y{};
    double z{};
    double pitch{};
    double yaw{};
    double roll{};
    float fov{80.f};
};

inline void camera_axes(const CameraPov& camera, base::Vec3& right, base::Vec3& up, base::Vec3& forward) {
    constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
    const double sp = std::sin(camera.pitch * kDegToRad);
    const double cp = std::cos(camera.pitch * kDegToRad);
    const double sy = std::sin(camera.yaw * kDegToRad);
    const double cy = std::cos(camera.yaw * kDegToRad);
    const double sr = std::sin(camera.roll * kDegToRad);
    const double cr = std::cos(camera.roll * kDegToRad);
    // UE5 POV basis, same handedness as the reference implementation's W2S.
    forward = {static_cast<float>(cp * cy), static_cast<float>(cp * sy), static_cast<float>(sp)};
    right = {static_cast<float>(sr * sp * cy - cr * sy),
        static_cast<float>(sr * sp * sy + cr * cy), static_cast<float>(-sr * cp)};
    up = {static_cast<float>(-(cr * sp * cy + sr * sy)),
        static_cast<float>(cy * sr - cr * sp * sy), static_cast<float>(cr * cp)};
}

inline base::Mat4 camera_view_projection(const CameraPov& camera, float aspect) {
    base::Vec3 right{}, up{}, forward{};
    camera_axes(camera, right, up, forward);
    const base::Vec3 location{static_cast<float>(camera.x), static_cast<float>(camera.y),
        static_cast<float>(camera.z)};
    return base::view_projection_from_camera(location, right, up, forward, camera.fov, aspect);
}

} // namespace arc

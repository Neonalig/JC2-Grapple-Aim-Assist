#pragma once

#include <cmath>
#include <cstdint>

namespace grapple
{
struct Point
{
    float x, y, z;

    Point operator+(Point other) const { return {x + other.x, y + other.y, z + other.z}; }
    Point operator-(Point other) const { return {x - other.x, y - other.y, z - other.z}; }
    Point operator*(float scale) const { return {x * scale, y * scale, z * scale}; }
};

inline float Dot(Point a, Point b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

struct Ray
{
    Point origin, direction;
};

struct Contact
{
    Point point, normal;
};

constexpr std::uint64_t kHoldMilliseconds = 180;
constexpr std::uint64_t kShotMilliseconds = 100;

inline float StockStyleCosine(float fieldOfView, float speedSquared)
{
    // JC3 compares acos(direction dot forward) / camera FOV to its last-valid limit.
    return std::cos(fieldOfView * (speedSquared >= 3.0f * 3.0f ? 0.30f : 0.25f));
}

inline bool Fresh(std::uint64_t now, std::uint64_t then, std::uint64_t window)
{
    return now >= then && now - then <= window;
}

inline bool RetentionRay(Ray camera, Point target, float start, float limit, float cosine, Ray& candidate)
{
    const Point delta = target - camera.origin;
    const float length = std::sqrt(Dot(delta, delta));
    if (!(length > start && length < limit && length > 0.0f) || !std::isfinite(length))
        return false;
    const Point direction = delta * (1.0f / length);
    if (!(Dot(direction, camera.direction) >= cosine))
        return false;
    candidate = {camera.origin, direction};
    return true;
}

inline bool SameSurface(Contact previous, Contact current)
{
    const Point delta = current.point - previous.point;
    return Dot(delta, delta) <= 0.25f * 0.25f && Dot(previous.normal, current.normal) >= 0.8f;
}
}

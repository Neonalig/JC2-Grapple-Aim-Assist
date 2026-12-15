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

inline bool Fresh(std::uint64_t now, std::uint64_t then, std::uint64_t window)
{
    return now >= then && now - then <= window;
}

struct LookMotion
{
    Point direction{};
    std::uint64_t sampledAt{};
    std::uint64_t quickTurnAt{};

    void Sample(Point next, std::uint64_t now, float fieldOfView)
    {
        if (now == sampledAt)
            return;
        if (sampledAt && Fresh(now, sampledAt, 250))
        {
            const float seconds = static_cast<float>(now - sampledAt) * 0.001f;
            // JC2's aim ray gives us the visible turn for both mouse and stick input.
            const float chord = 2.0f * std::sin(0.5f * 0.8f * fieldOfView * seconds);
            const Point change = next - direction;
            if (Dot(change, change) > chord * chord)
                quickTurnAt = now;
        }
        else
        {
            quickTurnAt = 0;
        }
        direction = next;
        sampledAt = now;
    }

    bool QuickTurn(std::uint64_t now) const
    {
        return quickTurnAt && Fresh(now, quickTurnAt, 999);
    }
};

inline float StockStyleCosine(float fieldOfView, float speedSquared, bool quickTurn)
{
    // JC3 expresses each retention limit as a fraction of the camera FOV.
    if (speedSquared >= 3.0f * 3.0f)
        return std::cos(fieldOfView * 0.30f);
    return std::cos(fieldOfView * (quickTurn ? 0.25f : 0.08f));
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

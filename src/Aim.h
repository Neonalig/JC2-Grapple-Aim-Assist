#pragma once

#include <cmath>
#include <cstdint>
#include <initializer_list>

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

struct WallHold
{
    const void* wire{};
    std::uint64_t since{};
    std::uint64_t last{};
    bool attempted{};

    bool Ready(const void* current, std::uint64_t now)
    {
        if (!current || current != wire || now - last > 150)
            *this = {current, now, now, false};
        last = now;
        if (!current || attempted || now - since < 180)
            return false;
        attempted = true;
        return true;
    }
};

struct StepPath
{
    Point landing{}, forward{};

    bool Guide(Point feet, Point& velocity) const
    {
        const auto delta = landing - feet;
        const auto remaining = Dot(delta, forward);
        if (!(remaining > 0.08f && remaining < 2.4f && delta.y > -0.7f && delta.y < 2.0f &&
              std::abs(delta.x * forward.z - delta.z * forward.x) < 0.32f))
            return false;
        // Clear the lip before crossing it, then let gravity finish the landing.
        const float rise = delta.y + 0.30f;
        const float speed = rise > 0.15f ? 0.0f : std::fmin(5.5f, remaining * 16.0f);
        velocity = forward * speed;
        velocity.y = std::fmin(8.0f, rise * 18.0f);
        return true;
    }
};

template<class Cast>
bool ClearLedge(Point feet, Point normal, Cast cast, StepPath& path)
{
    const float horizontal = std::hypot(normal.x, normal.z);
    if (!(horizontal > 0.9f && horizontal < 1.1f && std::abs(normal.y) < 0.25f))
        return false;
    const Point forward{-normal.x / horizontal, 0, -normal.z / horizontal};
    constexpr Point up{0, 1, 0};
    Contact wall{}, landing{}, obstruction{};
    if (!cast(Ray{feet + up * 0.4f, forward}, 1.25f, wall) || !(Dot(wall.normal, forward) < -0.9f))
        return false;
    const float reach = Dot(wall.point - feet, forward) + 0.65f;
    const Point high = feet + up * 3.8f;
    if (!cast(Ray{high + forward * reach, up * -1.0f}, 3.5f, landing))
        return false;
    const float rise = landing.point.y - feet.y;
    if (!(landing.normal.y >= 0.85f && rise >= 0.45f && rise <= 1.75f))
        return false;
    const Point side{forward.z, 0, -forward.x};
    for (float width : {0.0f, -0.28f, 0.28f})
    {
        const Point start = feet + side * width;
        if (cast(Ray{start + up, up}, rise + 1.3f, obstruction) ||
            cast(Ray{start + up * (rise + 0.1f), forward}, reach, obstruction) ||
            cast(Ray{start + up * (rise + 1.1f), forward}, reach, obstruction) ||
            cast(Ray{start + up * (rise + 2.3f), forward}, reach, obstruction))
            return false;
        if (width != 0)
        {
            Contact edge{};
            if (!cast(Ray{landing.point + side * width + up * 0.35f, up * -1.0f}, 0.7f, edge) ||
                !(edge.normal.y >= 0.85f && std::abs(edge.point.y - landing.point.y) <= 0.12f))
                return false;
        }
    }
    path = {landing.point, forward};
    return true;
}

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

inline float StockStyleCosine(float fieldOfView, float speedSquared, bool quickTurn,
                              float generalScale = 1.0f, float flickScale = 1.0f)
{
    // JC3 expresses each retention limit as a fraction of the camera FOV.
    if (speedSquared >= 3.0f * 3.0f)
        return std::cos(fieldOfView * 0.30f * generalScale);
    const float general = 0.08f * generalScale;
    const float flick = 0.25f * flickScale;
    return std::cos(fieldOfView * (quickTurn && flick > general ? flick : general));
}

struct alignas(16) Transform
{
    struct Axis { Point vector; float w; };
    Axis x, y, z, origin;

    bool Valid() const
    {
        return std::abs(Dot(x.vector, x.vector) - 1.0f) < 0.05f &&
               std::abs(Dot(y.vector, y.vector) - 1.0f) < 0.05f &&
               std::abs(Dot(z.vector, z.vector) - 1.0f) < 0.05f &&
               std::abs(Dot(x.vector, y.vector)) < 0.05f &&
               std::abs(Dot(x.vector, z.vector)) < 0.05f &&
               std::abs(Dot(y.vector, z.vector)) < 0.05f &&
               std::isfinite(Dot(origin.vector, origin.vector));
    }

    Contact Local(Contact world) const
    {
        const Point delta = world.point - origin.vector;
        return {{Dot(x.vector, delta), Dot(y.vector, delta), Dot(z.vector, delta)},
                {Dot(x.vector, world.normal), Dot(y.vector, world.normal), Dot(z.vector, world.normal)}};
    }

    Contact World(Contact local) const
    {
        return {origin.vector + x.vector * local.point.x + y.vector * local.point.y + z.vector * local.point.z,
                x.vector * local.normal.x + y.vector * local.normal.y + z.vector * local.normal.z};
    }
};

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

inline bool SameSurface(Contact previous, Contact current, bool sameObject = false)
{
    const Point delta = current.point - previous.point;
    // Adjacent faces of the same prop can have different normals at an edge.
    return Dot(delta, delta) <= 0.25f * 0.25f && (sameObject || Dot(previous.normal, current.normal) >= 0.8f);
}

inline unsigned RangeMultiplier(unsigned value)
{
    return value == 2 || value == 3 || value == 5 || value == 10 ? value : 1;
}

inline bool PreferRetained(unsigned mode)
{
    return mode == 0;
}
}

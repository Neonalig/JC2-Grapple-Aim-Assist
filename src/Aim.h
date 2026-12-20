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
    std::uint64_t nextProbe{};

    bool Ready(const void* current, std::uint64_t now)
    {
        if (!current || current != wire || now - last > 150)
            *this = {current, now, now, 0};
        last = now;
        if (!current || now < nextProbe || now - since < 180)
            return false;
        nextProbe = now + 250;
        return true;
    }
};

struct StepPath
{
    Point landing{}, forward{};
    float extraLift{};

    bool Guide(Point feet, Point& velocity) const
    {
        const auto delta = landing - feet;
        const auto remaining = Dot(delta, forward);
        if (!(remaining > 0.08f && remaining < 2.4f && delta.y + extraLift > -0.85f && delta.y < 2.3f &&
              std::abs(delta.x * forward.z - delta.z * forward.x) < 0.32f))
            return false;
        // Clear the lip before crossing it, then let gravity finish the landing.
        const float rise = delta.y + 0.30f + extraLift;
        const float speed = rise > 0.15f ? 0.0f : std::fmin(5.5f, remaining * 16.0f);
        velocity = forward * speed;
        velocity.y = std::fmin(8.0f, rise * 18.0f);
        return true;
    }
};

struct LedgeProbe
{
    const char* blockedBy = "wall direction";
    float wallDistance{};
    float rise{};
    float roofSlope{};
};

template<class Cast>
bool ClearLedge(Point feet, Point anchor, Point normal, Cast cast, StepPath& path, LedgeProbe& probe)
{
    probe = {};
    const float horizontal = std::hypot(normal.x, normal.z);
    if (!(horizontal > 0.05f && std::isfinite(horizontal)))
        return false;
    const Point forward{-normal.x / horizontal, 0, -normal.z / horizontal};
    constexpr Point up{0, 1, 0};
    constexpr float minRise = -0.55f;
    constexpr float maxRise = 2.1f;
    constexpr float roofStart = 3.8f;
    // The native fixed wall grip already marks the wall plane.
    probe.wallDistance = Dot(anchor - feet, forward);
    probe.blockedBy = "wall distance";
    if (!(probe.wallDistance >= -0.45f && probe.wallDistance <= 1.45f))
        return false;

    Contact landing{}, obstruction{};
    float reach{};
    bool foundRoof = false;
    const Point high = feet + up * roofStart;
    probe.blockedBy = "roof ray";
    for (const float inset : {0.65f, 1.0f})
    {
        reach = probe.wallDistance + inset;
        if (reach >= 2.4f || !cast(Ray{high + forward * reach, up * -1.0f}, roofStart - minRise + 0.05f, landing))
            continue;
        probe.rise = landing.point.y - feet.y;
        probe.roofSlope = landing.normal.y;
        probe.blockedBy = "roof slope or height";
        if (probe.roofSlope >= 0.85f && probe.rise >= minRise && probe.rise <= maxRise)
        {
            foundRoof = true;
            break;
        }
    }
    if (!foundRoof)
        return false;
    const float clearance = std::fmax(0.0f, probe.rise);
    const Point side{forward.z, 0, -forward.x};
    const float startOffset = std::fmin(0.0f, probe.wallDistance - 0.15f);
    for (float width : {-0.28f, 0.28f})
    {
        probe.blockedBy = "roof width";
        Contact edge{};
        if (!cast(Ray{landing.point + side * width + up * 0.35f, up * -1.0f}, 0.7f, edge) ||
            !(edge.normal.y >= 0.85f && std::abs(edge.point.y - landing.point.y) <= 0.12f))
            return false;
    }
    probe.blockedBy = "jump clearance";
    const float span = reach - startOffset;
    for (float lift : {0.0f, 0.35f, 0.70f, 1.05f})
    {
        const float height = clearance + lift;
        if (height > maxRise)
            break;
        bool clear = true;
        for (float width : {0.0f, -0.28f, 0.28f})
        {
            const Point start = feet + side * width + forward * startOffset;
            if (cast(Ray{start + up, up}, height + 1.3f, obstruction) ||
                cast(Ray{start + up * (height + 0.1f), forward}, span, obstruction) ||
                cast(Ray{start + up * (height + 1.1f), forward}, span, obstruction) ||
                cast(Ray{start + up * (height + 2.3f), forward}, span, obstruction))
            {
                clear = false;
                break;
            }
        }
        if (!clear)
            continue;
        probe.blockedBy = nullptr;
        path = {landing.point, forward, height - probe.rise};
        return true;
    }
    return false;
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

constexpr float kRetainedSurfaceRadius = 0.25f;

inline bool RetentionRay(Ray camera, Point target, float start, float limit, float cosine, Ray& candidate,
                         float* probeLimit = nullptr)
{
    const Point delta = target - camera.origin;
    const float length = std::sqrt(Dot(delta, delta));
    if (!(length > start && length < limit && length > 0.0f) || !std::isfinite(length))
        return false;
    const Point direction = delta * (1.0f / length);
    if (!(Dot(direction, camera.direction) >= cosine))
        return false;
    candidate = {camera.origin, direction};
    if (probeLimit)
        *probeLimit = std::fmin(limit, length + kRetainedSurfaceRadius);
    return true;
}

inline bool SameSurface(Contact previous, Contact current, bool sameObject = false)
{
    const Point delta = current.point - previous.point;
    // Adjacent faces of the same prop can have different normals at an edge.
    return Dot(delta, delta) <= kRetainedSurfaceRadius * kRetainedSurfaceRadius &&
           (sameObject || Dot(previous.normal, current.normal) >= 0.8f);
}

constexpr float kReachMargin = 2.0f;

/// Returns the aim ray length that covers a grapple range measured from Rico.
/// <remarks>start is the ray distance to Rico. The result is never shorter than limit.</remarks>
inline float GrappleReach(float start, float limit, float range)
{
    const float reach = start + range + kReachMargin;
    return range > 0 && std::isfinite(reach) && reach > limit ? reach : limit;
}

inline float RangeMultiplier(float value)
{
    return value >= 1 && value <= 10 ? value : 1.0f;
}

inline bool PreferRetained(unsigned mode)
{
    return mode == 0;
}

/// Returns how far a hook may pass beside a retained point and still be steered onto it.
/// <remarks>distance is the shot length from Rico and drift the hook's inherited displacement, both in metres.</remarks>
inline float HomingTolerance(float distance, float drift)
{
    return std::fmin(4.0f, std::fmax(0.75f, distance * 0.03f)) + drift;
}

/// Builds a ray from a hook's collision step to a retained point beside it.
/// <remarks>direction is a unit vector and length the step length. Succeeds while the point lies within one step
/// along the hook's path and within tolerance of it. lateral always receives the point's distance from the path.</remarks>
inline bool HomingRay(Ray step, float length, Point target, float tolerance, Ray& homing, float& distance, float& lateral)
{
    const Point delta = target - step.origin;
    const float along = Dot(delta, step.direction);
    const float squared = Dot(delta, delta);
    lateral = std::sqrt(std::fmax(0.0f, squared - along * along));
    distance = std::sqrt(squared);
    if (!(lateral <= tolerance && along >= -length && along <= length && distance > 0.0f))
        return false;
    homing = {step.origin, delta * (1.0f / distance)};
    return true;
}

/// Returns how much further a shot reaches because Rico closes on its aim line during the hook's flight.
/// <remarks>velocity in m/s, direction a unit vector and flight in seconds. Zero when Rico is not moving along the aim.</remarks>
inline float CarryReach(Point velocity, Point direction, float flight)
{
    const float carry = Dot(velocity, direction) * flight;
    return carry > 0 && std::isfinite(carry) ? carry : 0.0f;
}

/// <summary>Hook speed observed in flight, in m/s.</summary>
constexpr float kHookSpeed = 180.0f;
/// <summary>Metres a retained point keeps inside the live grapple range.</summary>
constexpr float kRangeMargin = 1.0f;

/// Returns whether a retained point stays within the grapple range when the hook lands.
/// <remarks>delta runs from Rico to the point and velocity is Rico's, in m/s. Rico moving away during the hook's
/// flight lengthens the shot; moving closer is not credited.</remarks>
inline bool WithinRange(Point delta, Point velocity, float range)
{
    const float distance = std::sqrt(Dot(delta, delta));
    if (!(distance > 0.0f) || !std::isfinite(distance))
        return false;
    const float receding = -Dot(velocity, delta) / distance;
    const float landing = distance + (receding > 0.0f ? receding * distance / kHookSpeed : 0.0f);
    return landing <= range - kRangeMargin;
}

/// Expresses a hit distance along ray as a fraction of a fixed step length.
/// <remarks>Moves the ray origin forward when the hit lies beyond the step, keeping origin + direction * length * fraction
/// on the hit.</remarks>
inline float StepFraction(Ray& ray, float hit, float length)
{
    if (hit < length)
        return hit / length;
    ray.origin = ray.origin + ray.direction * (hit - 0.5f * length);
    return 0.5f;
}
}

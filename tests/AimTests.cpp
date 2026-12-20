#include "Aim.h"

#include <limits>

int main()
{
    using namespace grapple;
    WallHold hold;
    int wire{}, other{};
    if (hold.Ready(&wire, 100) || hold.Ready(&wire, 200) || !hold.Ready(&wire, 280) ||
        hold.Ready(&wire, 380) || hold.Ready(&other, 400) || hold.Ready(nullptr, 500) ||
        hold.Ready(&other, 600) || hold.Ready(&other, 1000))
        return 14;
    StepPath path{};
    LedgeProbe ledgeProbe;
    const auto ledge = [&](float wallZ, float roofY, float slope, float roofStart, bool narrow, bool overhang,
                           float parapet = 0.0f) {
        return ClearLedge({}, {0, 0, wallZ}, {0, 0, -1}, [&](Ray ray, float distance, Contact& hit) {
            if (ray.direction.y < 0 && ray.origin.z > roofStart && ray.origin.y - distance <= roofY &&
                (!narrow || ray.origin.x == 0.0f))
                hit = {{ray.origin.x, roofY, ray.origin.z}, {0, slope, 0}};
            else if (overhang && ray.direction.y > 0)
                hit = {ray.origin + ray.direction * 0.1f, {0, -1, 0}};
            else if (ray.direction.z > 0 && ray.origin.y < parapet &&
                     ray.origin.z < wallZ && ray.origin.z + distance > wallZ)
                hit = {{ray.origin.x, ray.origin.y, wallZ}, {0, 0, -1}};
            else
                return false;
            return true;
        }, path, ledgeProbe);
    };
    if (!ledge(0.5f, 1.2f, 1, 0.5f, false, false) || ledge(0.5f, 2.2f, 1, 0.5f, false, false) ||
        ledge(0.5f, 1, 0.5f, 0.5f, false, false) || ledge(0.5f, 1, 1, 0.5f, true, false) ||
        ledge(0.5f, 1, 1, 0.5f, false, true) || ledge(0.5f, 1, 1, 2.0f, false, false))
        return 15;
    for (const float wallZ : {-0.2f, 0.0f})
    {
        for (const float roofY : {-0.5f, 0.0f, 1.75f})
        {
            Point velocity{};
            if (!ledge(wallZ, roofY, 1, wallZ + 0.8f, false, false) || !path.Guide({}, velocity) ||
                ledgeProbe.blockedBy || std::abs(path.landing.z - wallZ - 1.0f) > 0.001f)
                return 21;
        }
    }
    for (const float height : {0.45f, 1.2f, 1.75f, 2.1f})
    {
        if (!ledge(0.5f, height, 1, 0.5f, false, false))
            return 16;
        for (float dt : {1.0f / 20, 1.0f / 60, 1.0f / 144})
        {
            Point feet{}, velocity{};
            for (float time = 0; time < 0.85f && path.Guide(feet, velocity); time += dt)
            {
                if (velocity.z < 0 || (velocity.z > 0 && feet.y < height + 0.14f))
                    return 17;
                feet = feet + velocity * dt;
            }
            if (feet.z < 1.06f || feet.z > 1.2f || feet.y < height || feet.y > height + 0.4f)
                return 18;
        }
    }
    Point command{};
    if (path.Guide({1, 0, 0}, command) || path.Guide({0, 0, -2}, command) ||
        path.Guide({0, 0, 2}, command) || path.Guide({0, -5, 0}, command))
        return 19;
    if (ledge(0.0f, -0.38f, 1.0f, 0.55f, false, false, 2.3f) ||
        !ledge(0.0f, -0.38f, 1.0f, 0.55f, false, false, 0.83f))
        return 23;
    Point feet{}, velocity{};
    for (int frame = 0; frame < 51 && path.Guide(feet, velocity); ++frame)
    {
        if (velocity.z > 0 && feet.y < 0.83f)
            return 24;
        feet = feet + velocity * (1.0f / 60.0f);
    }
    if (feet.z < 0.55f)
        return 25;
    const Ray camera{{0, 0, 0}, {0, 0, 1}};
    constexpr float cosine = 0.999657325f;
    Ray candidate{};
    float probeLimit{};
    if (!RetentionRay(camera, {1, 0, 50}, 0, 100, cosine, candidate, &probeLimit) ||
        candidate.direction.x <= 0 || !(probeLimit > 50.25f && probeLimit < 50.27f))
        return 1;
    if (RetentionRay(camera, {2, 0, 50}, 0, 100, cosine, candidate) ||
        RetentionRay(camera, {0, 0, -50}, 0, 100, cosine, candidate) ||
        RetentionRay(camera, {0, 0, 101}, 0, 100, cosine, candidate) ||
        RetentionRay(camera, {0, 0, std::numeric_limits<float>::infinity()}, 0, 100, cosine, candidate))
        return 2;

    const Contact original{{0, 0, 50}, {0, 0, -1}};
    if (!SameSurface(original, {{0, 0.03f, 50}, {0, 0, -1}}) ||
        SameSurface(original, {{0, 0, 45}, {0, 0, -1}}) ||
        SameSurface(original, {{0, 0, 50}, {0, 1, 0}}))
        return 3;
    if (!Fresh(1100, 1000, kShotMilliseconds) || Fresh(1101, 1000, kShotMilliseconds) ||
        Fresh(999, 1000, kShotMilliseconds))
        return 4;
    if (std::abs(StockStyleCosine(1.0f, 8.99f, false) - std::cos(0.08f)) > 0.0001f ||
        std::abs(StockStyleCosine(1.0f, 8.99f, true) - std::cos(0.25f)) > 0.0001f ||
        std::abs(StockStyleCosine(1.0f, 9.0f, false) - std::cos(0.30f)) > 0.0001f ||
        !(StockStyleCosine(0.5f, 0.0f, false) > StockStyleCosine(1.0f, 0.0f, false)))
        return 5;

    LookMotion motion{};
    motion.Sample({0, 0, 1}, 1000, 1.0f);
    motion.Sample({0.005f, 0, 1}, 1016, 1.0f);
    if (motion.QuickTurn(1016))
        return 6;
    motion.Sample({0.1f, 0, 0.995f}, 1032, 1.0f);
    if (!motion.QuickTurn(1032) || !motion.QuickTurn(2031) || motion.QuickTurn(2032))
        return 7;
    motion.Sample({1, 0, 0}, 1400, 1.0f);
    if (motion.QuickTurn(1400))
        return 8;

    if (std::abs(StockStyleCosine(1.0f, 0.0f, true, 0.5f, 0.0f) - std::cos(0.04f)) > 0.0001f ||
        std::abs(StockStyleCosine(1.0f, 0.0f, true, 2.0f, 0.5f) - std::cos(0.16f)) > 0.0001f ||
        std::abs(StockStyleCosine(1.0f, 0.0f, true, 1.0f, 2.0f) - std::cos(0.50f)) > 0.0001f ||
        std::abs(StockStyleCosine(1.0f, 9.0f, true, 0.5f, 2.0f) - std::cos(0.15f)) > 0.0001f)
        return 9;

    const Transform initial{{{1, 0, 0}, 0}, {{0, 1, 0}, 0}, {{0, 0, 1}, 0}, {{10, 0, 0}, 1}};
    const Transform moved{{{0, 1, 0}, 0}, {{-1, 0, 0}, 0}, {{0, 0, 1}, 0}, {{20, 0, 0}, 1}};
    const Contact movingAnchor{{11, 2, 0}, {1, 0, 0}};
    if (!initial.Valid() || !moved.Valid() || Transform{}.Valid() ||
        !SameSurface(initial.World(initial.Local(movingAnchor)), movingAnchor) ||
        !SameSurface(moved.World(initial.Local(movingAnchor)), {{18, 1, 0}, {0, 1, 0}}))
        return 10;

    if (!PreferRetained(0) || PreferRetained(1) || PreferRetained(2) || PreferRetained(3))
        return 11;
    if (!SameSurface(original, {{0, 0, 50}, {0, 1, 0}}, true) ||
        SameSurface(original, {{0, 0, 49}, {0, 1, 0}}, true))
        return 13;
    for (float n = 0; n <= 11; n += 0.5f)
        if (RangeMultiplier(n) != ((n >= 1 && n <= 10) ? n : 1.0f))
            return 12;

    Ray extended{};
    if (GrappleReach(4, 100, 120) != 126 || GrappleReach(4, 300, 120) != 300 || GrappleReach(4, 100, 0) != 100 ||
        GrappleReach(4, 100, std::numeric_limits<float>::infinity()) != 100 ||
        RetentionRay({{0, 0, 0}, {0, 0, 1}}, {0, 0, 115}, 4, 100, 0.99f, extended) ||
        !RetentionRay({{0, 0, 0}, {0, 0, 1}}, {0, 0, 115}, 4, GrappleReach(4, 100, 120), 0.99f, extended))
        return 15;

    if (HomingTolerance(10, 0) != 0.75f || HomingTolerance(100, 0) != 3.0f || HomingTolerance(500, 2) != 6.0f)
        return 26;
    const Ray step{{0, 0, 0}, {0, 0, 1}};
    Ray homing{};
    float reach{}, lateral{};
    if (!HomingRay(step, 120, {1, 0, 100}, 3, homing, reach, lateral) || std::abs(lateral - 1) > 0.001f ||
        std::abs(reach * reach - 10001) > 0.1f || homing.direction.x <= 0 ||
        HomingRay(step, 120, {5, 0, 100}, 3, homing, reach, lateral) || std::abs(lateral - 5) > 0.001f ||
        !HomingRay({{0, 0, 98}, {0, 0, 1}}, 4.7f, {1, 0, 100}, 3, homing, reach, lateral) ||
        !HomingRay({{0, 0, 102}, {0, 0, 1}}, 4.7f, {1, 0, 100}, 3, homing, reach, lateral) ||
        HomingRay({{0, 0, 90}, {0, 0, 1}}, 4.7f, {1, 0, 100}, 3, homing, reach, lateral) ||
        HomingRay({{0, 0, 106}, {0, 0, 1}}, 4.7f, {1, 0, 100}, 3, homing, reach, lateral))
        return 27;
    Ray near{{0, 0, 0}, {0, 0, 1}}, far{{0, 0, 0}, {0, 0, 1}};
    const float nearFraction = StepFraction(near, 2, 4);
    const float farFraction = StepFraction(far, 6, 4);
    if (nearFraction != 0.5f || near.origin.z != 0 || farFraction != 0.5f ||
        std::abs(far.origin.z + far.direction.z * 4 * farFraction - 6) > 0.001f)
        return 28;
    if (CarryReach({0, -40, 0}, {0, -1, 0}, 1.8f) != 72.0f || CarryReach({0, -40, 0}, {1, 0, 0}, 1.8f) != 0.0f ||
        CarryReach({0, -40, 0}, {0, 1, 0}, 1.8f) != 0.0f)
        return 29;
    // 118 m is inside 120 m standing still or closing, but not when Rico recedes at 30 m/s for the 0.66 s flight.
    if (!WithinRange({0, 0, 118}, {0, 0, 0}, 120) || WithinRange({0, 0, 119.5f}, {0, 0, 0}, 120) ||
        !WithinRange({0, 0, 118}, {0, 0, 30}, 120) || WithinRange({0, 0, 118}, {0, 0, -30}, 120) ||
        WithinRange({0, 0, 0}, {0, 0, 0}, 120))
        return 30;
}

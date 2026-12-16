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
    const auto ledge = [&](float height, float slope, int block) {
        int probe = 0;
        return ClearLedge({}, {0, 0, -1}, [&](Ray ray, float distance, Contact& hit) {
            ++probe;
            if (probe == 1)
                hit = {{0, 0.4f, 0.5f}, {0, 0, -1}};
            else if (ray.direction.y == -1)
            {
                if (ray.origin.z < 1.0f || probe == block || ray.origin.y - distance > height)
                    return false;
                hit = {{0, height, ray.origin.z}, {0, slope, 0}};
            }
            else
                return probe == block;
            return true;
        }, path);
    };
    if (!ledge(1.2f, 1, 0) || ledge(2, 1, 0) || ledge(1, 0.5f, 0) || ledge(1, 1, 3) ||
        ledge(1, 1, 4) || ledge(1, 1, 5) || ledge(1, 1, 11) || ledge(1, 1, 16))
        return 15;
    for (const float height : {0.45f, 1.2f, 1.75f})
    {
        if (!ledge(height, 1, 0))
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
    const Ray camera{{0, 0, 0}, {0, 0, 1}};
    constexpr float cosine = 0.999657325f;
    Ray candidate{};
    if (!RetentionRay(camera, {1, 0, 50}, 0, 100, cosine, candidate) || candidate.direction.x <= 0)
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
    for (unsigned n = 0; n <= 11; ++n)
        if (RangeMultiplier(n) != ((n == 2 || n == 3 || n == 5 || n == 10) ? n : 1))
            return 12;
}

#include "Aim.h"

#include <limits>

int main()
{
    using namespace grapple;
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

    if (!PreferRetained(0, false, {}, original.point, {}) ||
        !PreferRetained(3, false, {}, original.point, {0, 0, 80}) ||
        PreferRetained(3, false, {}, original.point, {0, 0, 51}) ||
        PreferRetained(3, true, {}, original.point, {0, 0, 80}) ||
        PreferRetained(2, false, {}, original.point, {0, 0, 80}))
        return 11;
    const Point prop{0, 0, 5};
    if (!PreferRetained(3, false, {}, prop, {0, 0, 5.5f}, true) ||
        PreferRetained(3, true, {}, prop, {0, 0, 5.5f}, true) ||
        PreferRetained(3, false, {}, prop, {0, 0, 4.5f}, true) ||
        PreferRetained(3, false, {}, prop, {0, 0, 5.5f}) ||
        !SameSurface(original, {{0, 0, 50}, {0, 1, 0}}, true) ||
        SameSurface(original, {{0, 0, 49}, {0, 1, 0}}, true))
        return 13;
    for (unsigned n = 0; n <= 11; ++n)
        if (RangeMultiplier(n) != ((n == 2 || n == 3 || n == 5 || n == 10) ? n : 1))
            return 12;
}

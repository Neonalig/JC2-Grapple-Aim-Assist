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
    if (!Fresh(1180, 1000, kHoldMilliseconds) || Fresh(1181, 1000, kHoldMilliseconds) ||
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
}

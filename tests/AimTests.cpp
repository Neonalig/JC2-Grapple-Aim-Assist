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
}

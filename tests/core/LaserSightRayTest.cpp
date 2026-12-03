#include "core/LaserSightRay.h"
#include "core/LaserSightLine.h"
#include <cassert>
#include <cstdio>
#include <cmath>
#include <initializer_list>
using namespace downwell;
int main() {
    using C = LaserSightRay::Coordinate;
    {
        const auto line = LaserSightLine::from(C{-2,524288}, C{3,524288},
            {C{4,524288}, C{-3,524288}}, 10, 20);
        assert(line.x0 == -12 && line.y0 == -8 && line.x1 == -6 && line.y1 == -22);
        // Every octant, both endpoint directions, horizontal/vertical/point.
        for (int dx = -16; dx <= 16; ++dx) for (int dy = -16; dy <= 16; ++dy) {
            LaserSightLine sample{7,9,7+dx,9+dy};
            int count = 0, previousX = 7, previousY = 9;
            sample.draw([&](int x, int y) {
                if (!count) assert(x == 7 && y == 9);
                else assert(std::abs(x-previousX) <= 1 && std::abs(y-previousY) <= 1 &&
                            (x != previousX || y != previousY));
                previousX = x; previousY = y; ++count;
            });
            assert(previousX == 7+dx && previousY == 9+dy);
            assert(count == (std::abs(dx) > std::abs(dy) ? std::abs(dx) : std::abs(dy)) + 1);
        }
    }
    for (int value = -92160; value <= 92160; ++value) {
        const auto expected = static_cast<std::uint32_t>(
            (static_cast<std::int64_t>(value) * 0x100000000LL) / (360*256));
        assert(LaserSightRay::turnsFromQ8Degrees(value) == expected);
        const auto coordinate = LaserSightRay::fromQ8(value, 176);
        assert(coordinate.fraction < MachineGunTrajectory::unit);
        assert((std::int64_t(coordinate.pixel)-176)*MachineGunTrajectory::unit + coordinate.fraction ==
               std::int64_t(value)*4096);
    }
    for (std::int32_t value : {INT32_MIN, INT32_MAX}) {
        assert(LaserSightRay::turnsFromQ8Degrees(value) == static_cast<std::uint32_t>(
            (std::int64_t(value)*0x100000000LL) / (360*256)));
    }
    int wallCalls = 0, enemyCalls = 0;
    auto emptyWall = [&](const ProjectileSegment&) { ++wallCalls; return false; };
    auto emptyEnemy = [&](const ProjectileSegment&) { ++enemyCalls; return false; };
    auto ray = LaserSightRay::trace(C{10,0}, C{20,0}, C{36,0}, 0, emptyWall, emptyEnemy);
    assert(ray.x.pixel == 10 && ray.x.fraction == 0 && ray.y.pixel == 44);
    assert(wallCalls == 3 && enemyCalls == 3); // 20,28,36; no query at 44.
    wallCalls = enemyCalls = 0;
    ray = LaserSightRay::trace(C{10,0}, C{20,0}, C{36,0}, 0,
        [&](const ProjectileSegment& s) { ++wallCalls; return s.intersects(9,11,20,21); }, emptyEnemy);
    assert(ray.y.pixel == 20 && wallCalls == 1 && enemyCalls == 0);
    ray = LaserSightRay::trace(C{10,0}, C{20,0}, C{36,0}, 0, emptyWall,
        [](const ProjectileSegment& s) { return s.intersects(9,11,23,24); });
    assert(ray.y.pixel == 28); // Not exact collision y=23.
    // Horizontal preview responds to player speed, not zero-spread bullets.
    const std::uint32_t oneDegree = 0x100000000ull / 360;
    auto left = LaserSightRay::trace(C{10,0}, C{20,0}, C{36,0}, oneDegree, emptyWall, emptyEnemy);
    auto right = LaserSightRay::trace(C{10,0}, C{20,0}, C{36,0}, 0u-oneDegree, emptyWall, emptyEnemy);
    assert(left.x.pixel == 9 && right.x.pixel == 10);
    assert(left.x.fraction + right.x.fraction == MachineGunTrajectory::unit);
    // Nonzero aim changes both components, but speed changes only X. The
    // independent trig oracle bounds the existing Q20 approximation; endpoint
    // advancement and strict bottom behavior are exact in that representation.
    const auto turns = [](int degrees) {
        return static_cast<std::uint32_t>((std::int64_t(degrees) * 0x100000000LL) / 360);
    };
    for (int aim : {-30, -15, 0, 15, 30}) for (int speed : {-5, 0, 5}) {
        const auto dx = MachineGunTrajectory::sineVelocity(turns(aim)-turns(speed));
        const auto dy = MachineGunTrajectory::sineVelocity(0x40000000u+turns(aim));
        const double radians = std::acos(-1.0) / 180;
        assert(std::abs(double(dx)/MachineGunTrajectory::unit - 8*std::sin((aim-speed)*radians)) < 0.001);
        assert(std::abs(double(dy)/MachineGunTrajectory::unit - 8*std::cos(aim*radians)) < 0.001);
        for (int top = -10; top < 90; ++top) {
            C expectedX{10, 1}, expectedY{-5, 524288};
            while (!(expectedY.pixel >= top && -5 < top+1)) {
                expectedX.advance(dx); expectedY.advance(dy);
                if (expectedY.pixel > 70 || (expectedY.pixel == 70 && expectedY.fraction > 524288)) break;
            }
            ray = LaserSightRay::trace(C{10,1}, C{-5,524288}, C{70,524288}, turns(speed),
                [&](const ProjectileSegment& s) { return s.intersects(-1000,1000,top,top+1); },
                [](const ProjectileSegment&) { return false; }, turns(aim));
            assert(ray.x.pixel == expectedX.pixel && ray.x.fraction == expectedX.fraction &&
                ray.y.pixel == expectedY.pixel && ray.y.fraction == expectedY.fraction);
        }
    }
    // Exhaustive vertical wall placements, including fractional starts/bottoms:
    // compare incremental queries to an independently evaluated cumulative line.
    for (int fraction : {0, 1, 524288, 1048575}) {
        for (int top = -20; top < 100; ++top) {
            const double start = -5 + double(fraction) / MachineGunTrajectory::unit;
            double expected = start;
            while (!(expected >= top && start < top+1)) {
                expected += 8;
                if (expected > 70.5) break;
            }
            ray = LaserSightRay::trace(C{10,0}, C{-5,static_cast<unsigned>(fraction)},
                C{70,524288}, 0,
                [&](const ProjectileSegment& s) { return s.intersects(9,11,top,top+1); }, emptyEnemy);
            assert(ray.y.pixel + double(ray.y.fraction)/MachineGunTrajectory::unit == expected);
        }
    }
    {   // W3.14: a rectangle outside testedBounds meets no tested segment,
        // so filtering candidates by it keeps every endpoint.
        unsigned seed = 12345, rays = 0, dropped = 0;
        const auto next = [&]() { seed = seed * 1103515245u + 12345u; return seed >> 8; };
        for (int trial = 0; trial < 3000; ++trial) {
            const C ox{int(next() % 160), next() % MachineGunTrajectory::unit};
            const C oy{int(next() % 100), next() % MachineGunTrajectory::unit};
            const C bottom{oy.pixel + 8 + int(next() % 300), next() % MachineGunTrajectory::unit};
            const std::uint32_t speed = (next() % 41 - 20) * oneDegree;
            const std::uint32_t aim = (next() % 31 - 15) * oneDegree;
            const auto box = LaserSightRay::testedBounds(ox, oy, bottom, speed, aim);
            for (int r = 0; r < 20; ++r) {
                const int l = box.left - 12 + int(next() % (box.right - box.left + 25)), w = 1 + int(next() % 16);
                const int t = box.top - 12 + int(next() % (box.bottom - box.top + 25)), h = 1 + int(next() % 16);
                const bool near = l <= box.right && l + w > box.left && t <= box.bottom && t + h > box.top;
                bool met = false;
                LaserSightRay::walk(ox, oy, bottom, speed, aim, [&](const ProjectileSegment& segment) {
                    assert(segment.x.pixel >= box.left && segment.endX.pixel <= box.right ||
                           segment.endX.pixel >= box.left && segment.x.pixel <= box.right);
                    met = met || segment.intersects(l, l + w, t, t + h);
                    return false;
                });
                assert(near || !met);
                dropped += !near;
                const auto filtered = LaserSightRay::trace(ox, oy, bottom, speed,
                    [&](const ProjectileSegment& s) { return near && s.intersects(l, l + w, t, t + h); }, emptyEnemy, aim);
                const auto reference = LaserSightRay::trace(ox, oy, bottom, speed,
                    [&](const ProjectileSegment& s) { return s.intersects(l, l + w, t, t + h); }, emptyEnemy, aim);
                assert(filtered.x.pixel == reference.x.pixel && filtered.x.fraction == reference.x.fraction &&
                       filtered.y.pixel == reference.y.pixel && filtered.y.fraction == reference.y.fraction);
                ++rays;
            }
        }
        std::printf("Laser Sight bounds: %u rays, %u rectangles outside the box dropped\n", rays, dropped);
    }
    std::puts("Laser Sight stepped endpoint tests passed");
}

#ifndef DOWNWELL_CORE_LASER_SIGHT_RAY_H
#define DOWNWELL_CORE_LASER_SIGHT_RAY_H
#include "ProjectileSegment.h"
namespace downwell {
// playerDraw's stepped ray. Angles are unsigned Q32 turns (negatives wrap);
// xSpeedTurns is xsp interpreted as degrees, independently of bullet spread.
// As with the source's downward aim range, aim must give positive Y progress.
struct LaserSightRay {
    using Coordinate = MachineGunTrajectory::Coordinate;
    Coordinate x, y;
    // Convert the shared player's Q8 position without rounding away subpixels.
    static Coordinate fromQ8(std::int32_t value, int origin = 0) {
        std::int32_t whole = value / 256, remainder = value % 256;
        if (remainder < 0) { --whole; remainder += 256; }
        return {origin + whole, static_cast<std::uint32_t>(remainder) << 12};
    }
    // Exact truncation to Q32 turns from Q8 degrees, modulo one revolution.
    // 2^32/(360*256) = 2^21/45. Split before multiplying so the 68000 path
    // needs neither a 64-bit product nor a 64-bit division helper.
    static std::uint32_t turnsFromQ8Degrees(std::int32_t value) {
        const auto reduced = value % (360*256);
        const auto magnitude = static_cast<std::uint32_t>(reduced < 0 ? -reduced : reduced);
        const auto turns = (magnitude / 45u << 21) + ((magnitude % 45u) << 21) / 45u;
        return reduced < 0 ? 0u - turns : turns;
    }
    template<class Walls, class Enemies>
    static LaserSightRay trace(Coordinate originX, Coordinate originY,
                               Coordinate viewBottom, std::uint32_t xSpeedTurns,
                               Walls walls, Enemies enemies,
                               std::uint32_t aimTurns = 0) {
        return walk(originX, originY, viewBottom, xSpeedTurns, aimTurns,
            [&](const ProjectileSegment& segment) { return walls(segment) || enemies(segment); });
    }
    // W3.14: the pixel box of every segment trace can test, [left, right] x
    // [top, bottom]. ProjectileSegment::intersects needs a rectangle
    // [l, r) x [t, b) to overlap its segment's pixel range on both axes, so
    // a rectangle with l > right, r <= left, t > bottom or b <= top meets no
    // tested segment: callers drop such candidates once per ray instead of
    // testing them at every step, with the same endpoint.
    struct Bounds { int left, right, top, bottom; };
    static Bounds testedBounds(Coordinate originX, Coordinate originY, Coordinate viewBottom,
                               std::uint32_t xSpeedTurns, std::uint32_t aimTurns = 0) {
        Bounds box{originX.pixel, originX.pixel, originY.pixel, originY.pixel};
        const auto extend = [&](int x, int y) {
            if (x < box.left) box.left = x;
            if (x > box.right) box.right = x;
            if (y < box.top) box.top = y;
            if (y > box.bottom) box.bottom = y;
        };
        walk(originX, originY, viewBottom, xSpeedTurns, aimTurns, [&](const ProjectileSegment& segment) {
            extend(segment.x.pixel, segment.y.pixel); extend(segment.endX.pixel, segment.endY.pixel);
            return false;
        });
        return box;
    }
    template<class Test>
    static LaserSightRay walk(Coordinate originX, Coordinate originY, Coordinate viewBottom,
                              std::uint32_t xSpeedTurns, std::uint32_t aimTurns, Test test) {
        const auto dx = MachineGunTrajectory::sineVelocity(aimTurns - xSpeedTurns);
        const auto dy = MachineGunTrajectory::sineVelocity(0x40000000u + aimTurns);
        ProjectileSegment segment(originX, originY, 0, 0);
        for (;;) {
            // All earlier segments were empty. Their union with this segment
            // is the source's cumulative line, so testing only its new portion
            // preserves the stepped endpoint for a stable collision snapshot.
            // Queries must be pure: no RNG, actor mutation or event dispatch.
            if (test(segment)) return {segment.endX, segment.endY};
            segment = ProjectileSegment(segment.endX, segment.endY, dx, dy);
            // Source tests the strict bottom limit AFTER advancing, BEFORE
            // querying collisions. Do not clamp to bottom or exact contact.
            if (segment.endY.pixel > viewBottom.pixel ||
                (segment.endY.pixel == viewBottom.pixel &&
                 segment.endY.fraction > viewBottom.fraction))
                return {segment.endX, segment.endY};
        }
    }
};
}
#endif

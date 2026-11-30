#ifndef DOWNWELL_CORE_GARDEN_GROUND_H
#define DOWNWELL_CORE_GARDEN_GROUND_H

#include "core/Input.h"
#include "core/ProjectileSegment.h"

// W1.14: rmMenu's solids, as the garden's objPlayer_n meets them. Room
// coordinates in pixels; all boxes are inclusive.
// - 162 objWall_n 60 (sprTile1, origin 8), material foliage: columns
//   x -32..288 and 368..448, rows y 528..608, so the floor top is 520 and the
//   well's gap is x 296..359.
// - objWell 315 at (272,512) creates four objInvisWall 98 (rock) at x 272,
//   288, 368 and 384, y 512: the rim, a 16 px step above the floor.
// - objInvisWall 104223 (-16,288) and 104222 (432,480), scaleY 100: the room
//   ends. 104226 (288,704) and 104225 (368,704), scaleY 11: the shaft.
// - groundBench 318 (parentThinwall 87, metal) at (112,512): sprBench's top
//   row 514. A thin wall carries the player only from above.
// The player's mask is sprPlayerIdle's x-4..x+3, y-4..y+7 whatever it shows.
namespace downwell {

struct GardenGround {
    enum Material : unsigned char { foliage, rock, metal };
    // soundLand's global.sfxJl and soundFootstep's global.sfxFs first ids.
    static int landingSound(Material m) { return m == metal ? 77 : m == rock ? 73 : 69; }
    static int footstepSound(Material m) { return m == metal ? 59 : m == rock ? 55 : 51; }

    static constexpr int floorStand = 512, rimStand = 496, benchStand = 506;
    // No support below (the shaft): objTeleportMain ends the fall first.
    static constexpr int noLanding = 4096;

    static bool span(int left, int right, int a, int b) { return right >= a && left <= b; }
    static bool floorColumns(int left, int right) {
        return span(left, right, -40, 295) || span(left, right, 360, 455);
    }
    static bool rimColumns(int left, int right) {
        return span(left, right, 264, 295) || span(left, right, 360, 391);
    }
    static bool benchColumns(int left, int right) { return span(left, right, 101, 124); }

    // rmMenu's wall instances as inclusive room-pixel spans. A nonzero pitch
    // is a run of pitch-sized instances (the floor's sprTile1 objWall_n and
    // the rim's objInvisWall); the room ends and the shaft are one each. The
    // floor's walls precede the invisible walls in instance order.
    struct Wall { int left, top, right, bottom, pitch; Material material; };
    static constexpr unsigned wallCount = 8;
    static const Wall& wall(unsigned i) {
        static constexpr Wall walls[wallCount] = {
            {-40, 520, 295, 615, 16, foliage}, {360, 520, 455, 615, 16, foliage},
            {264, 504, 295, 519, 16, rock}, {360, 504, 391, 519, 16, rock},
            {280, 616, 295, 791, 0, rock}, {360, 616, 375, 791, 0, rock},
            {-24, -512, -9, 1087, 0, rock}, {424, -320, 439, 1279, 0, rock}};
        return walls[i];
    }

    // sParentSolid at one pixel, except the bench (a thin wall never blocks
    // from the side or below).
    static bool solid(int x, int y) {
        for (unsigned i = 0; i < wallCount; ++i) {
            const Wall& w = wall(i);
            if (x >= w.left && x <= w.right && y >= w.top && y <= w.bottom) return true;
        }
        return false;
    }

    // The wall instances a half-open room rectangle [left,right) x
    // [top,bottom) meets, counting at most limit.
    static unsigned contacts(int left, int right, int top, int bottom, unsigned limit) {
        unsigned count = 0;
        for (unsigned i = 0; i < wallCount && count < limit; ++i) {
            const Wall& w = wall(i);
            const int x0 = left > w.left ? left : w.left, x1 = right < w.right + 1 ? right : w.right + 1;
            const int y0 = top > w.top ? top : w.top, y1 = bottom < w.bottom + 1 ? bottom : w.bottom + 1;
            if (x0 >= x1 || y0 >= y1) continue;
            unsigned n = 1;
            if (w.pitch)
                n = unsigned((x1 - 1 - w.left) / w.pitch - (x0 - w.left) / w.pitch + 1) *
                    unsigned((y1 - 1 - w.top) / w.pitch - (y0 - w.top) / w.pitch + 1);
            count = n < limit - count ? count + n : limit;
        }
        return count;
    }

    // The first wall instance run a line in room offsets (x - 240, y - 176)
    // meets, of the given material or any (-1); -1 for none. Each run is
    // clipped to the line's pixel box, which holds the line, so this equals
    // testing every covered pixel. soundBullet(thatWall)'s wall is the floor's
    // objWall_n (foliage) when the line meets one, else objInvisWall (rock).
    static int segmentWall(const ProjectileSegment& path, int material) {
        const int left = (path.x.pixel < path.endX.pixel ? path.x.pixel : path.endX.pixel) + 240;
        const int right = (path.x.pixel > path.endX.pixel ? path.x.pixel : path.endX.pixel) + 240;
        const int top = (path.y.pixel < path.endY.pixel ? path.y.pixel : path.endY.pixel) + 176;
        const int bottom = (path.y.pixel > path.endY.pixel ? path.y.pixel : path.endY.pixel) + 176;
        for (unsigned i = 0; i < wallCount; ++i) {
            const Wall& w = wall(i);
            if (material >= 0 && w.material != material) continue;
            const int x0 = left > w.left ? left : w.left, x1 = right < w.right ? right : w.right;
            const int y0 = top > w.top ? top : w.top, y1 = bottom < w.bottom ? bottom : w.bottom;
            if (x0 <= x1 && y0 <= y1 && path.intersects(x0 - 240, x1 + 1 - 240, y0 - 176, y1 + 1 - 176))
                return int(i);
        }
        return -1;
    }

    // camLocker 104227 at (328,448), sprCamLocker (100x160, origin 50,80)
    // scaled 1.8 x 2.5: instance_place(xx, yy, camLocker) with the player's
    // mask sets global.pCamFocus to its pointerx/pointery.
    static constexpr int lockerX = 328, lockerY = 448;
    static bool inLocker(int x, int y) {
        return x + 4 > 238 && x - 4 < 418 && y + 8 > 248 && y - 4 < 648;
    }
    // roomEndSetter 104219 at y 624: camMain.roomEnd = y - 160 - 16.
    static constexpr int roomEnd = 448, roomWidth = 416;

    // The standing y of the highest support at or below minimumY for a
    // player at x: the floor, the rim tops, or the bench from above.
    static int landing(int x, int minimumY) {
        const int left = x - 4, right = x + 3;
        int nearest = noLanding;
        if (minimumY <= benchStand && benchColumns(left, right)) nearest = benchStand;
        if (minimumY <= rimStand && rimColumns(left, right) && rimStand < nearest) nearest = rimStand;
        if (minimumY <= floorStand && floorColumns(left, right) && floorStand < nearest) nearest = floorStand;
        return nearest;
    }

    // soundLand/soundFootstep's instance_place(x, y + 2, sParentSolid).
    // Under the bench the probe meets both the bench and the floor; the
    // floor's walls come first in the room's instance order (approximation:
    // the runner's parent iteration order is not confirmed).
    static Material under(int x, int y) {
        const int left = x - 4, right = x + 3, top = y - 2, bottom = y + 9;
        if (span(top, bottom, 504, 519) && rimColumns(left, right)) return rock;
        if (span(top, bottom, 520, 615) && floorColumns(left, right)) return foliage;
        if (span(top, bottom, 514, 515) && benchColumns(left, right)) return metal;
        return foliage;
    }
};

// The garden's natural input-only route for the verifiers and replays (also
// in tools/verify-world-one-native.py and tools/verify-menus-native.py):
// right until over the well; fire held from x 240 until then, so one jump
// carries the player over the rim before it drops into the gap.
inline Input gardenRouteInput(int x) {
    Input input;
    input.right = x < 300;
    input.fire = x >= 240 && x < 300;
    return input;
}

} // namespace downwell

#endif

#ifndef DOWNWELL_CORE_JUMPY_SKULL_H
#define DOWNWELL_CORE_JUMPY_SKULL_H
#include "CheckCollisionUnits.h"
#include <cstdint>
namespace downwell {
// enmJumpySkull 126 (C1.3) on the frog's fixed point: x and xsp in Q16, y and
// ysp in fifths of Q8 (ugrav 0.15 is exactly 192, jumpsp -2.2 exactly
// -2816). Area 2's constants only; area 3's lighter gravity is not admitted.
//
// State lives in the compact enemy record; this owns the arithmetic and the
// order of the Step, Alarm 0/1 and Collision-with-itself bodies. Ops:
// - meeting(object, x, y, hit) for 87 (thin walls), 57 (walls) and 56 (all
//   solids), with mask 243 at room offsets in those units;
// - randomWord() for one random() draw, chooseIndex(count) for choose().
struct JumpySkullMotion {
    std::int32_t x, xsp;      // Q16
    std::int32_t y, ysp;      // fifths of Q8
    bool grounded;
    bool active;              // the Step's own first-run latch, not activation
    bool hitStun;
    int leapState;            // 0 before the first Step, 1 waiting, 2 airborne
    int alarm0, alarm1;       // -1 inactive
    int facing;               // image_xscale

    static constexpr std::int32_t gravity = 192;
    static constexpr std::int32_t maximumFall = 7 * 1280;
    static constexpr std::int32_t jumpSpeed = -2816;
    static constexpr int leapTimer = 30;
    // xscaleXsp: |xsp| > 0.2 in Q16 (13107.2).
    static constexpr std::int32_t facingThreshold = 13107;

    // random_range(-half, half) in fifths of Q8: -half + random(2 * half).
    template<class Ops> static std::int32_t randomRange(Ops& ops, std::int32_t half) {
        const std::uint32_t span = std::uint32_t(2 * half);
        return std::int32_t((std::uint64_t(ops.randomWord()) * span + 0x80000000u) >> 32) - half;
    }

    struct StepEffects { bool succeeded, hitSound; };
    // The unstopped Step body up to x = round(xx), y = round(yy). hit is the
    // queued bullet hit; inView is scrInView(0, 0, 32) on the old x, y.
    template<class Ops> StepEffects step(bool hit, bool inView, Ops& ops) {
        ysp += gravity;
        if (ysp >= maximumFall) ysp = maximumFall;
        if (hit) {
            hitStun = true;
            alarm0 += 3; // an inactive alarm (-1) becomes 2
        }
        if (!active) {
            active = true;
            alarm1 = 10 + int(ops.irandom(5));
            leapState = 1;
        }
        CheckCollisionUnits<65536, 1280> walk;
        const auto against = [&ops](int object) {
            return [&ops, object](std::int32_t qx, std::int32_t qy, bool& found) {
                return ops.meeting(object, qx, qy, found);
            };
        };
        if (!walk.run(x, y, xsp, ysp, against(87))) return {false, hit};
        if (walk.ycollision == 1) {
            bool inside;
            if (!ops.meeting(87, x, y, inside)) return {false, hit};
            if (!inside) { grounded = true; ysp = 0; }
        }
        if (!walk.run(x, y, xsp, ysp, against(57))) return {false, hit};
        if (walk.xcollision) xsp = -xsp;
        if (walk.ycollision) { ysp = 0; if (walk.ycollision == 1) grounded = true; }
        bool below;
        if (!ops.meeting(56, x, y + 1280, below)) return {false, hit};
        if (below) { if (ysp > 0) grounded = true; }
        else grounded = false;
        if (grounded && leapState == 2) { alarm1 = leapTimer; leapState = 1; }
        if (inView && !hitStun) {
            if (!grounded) x += xsp;
            y += ysp;
        }
        if (xsp > facingThreshold) facing = 1;
        else if (xsp < -facingThreshold) facing = -1;
        return {true, hit};
    }

    // Alarm 1 and the Collision with another grounded skull: a leap when
    // grounded (true: image_index = 0), otherwise wait another leapTimer.
    template<class Ops> bool leap(std::int32_t half, Ops& ops) {
        if (!grounded) { alarm1 = leapTimer; return false; }
        leapState = 2;
        ysp = jumpSpeed + randomRange(ops, half);
        grounded = false;
        if (ops.chooseIndex(4) == 3) xsp = -xsp; // choose(1, 1, 1, -1)
        return true;
    }
    template<class Ops> bool alarmLeap(Ops& ops) { return leap(384, ops); }  // +-0.3
    template<class Ops> bool bumpLeap(Ops& ops) { return leap(256, ops); }   // +-0.2

    // End of Step (stopped or not): the sprite, and whether the jump pose
    // stops its animation (image_speed = 0) for the next advance.
    struct Pose { int sprite; bool holdImage; };
    Pose pose(unsigned imagePhase) const {
        if (hitStun) return {245, false};
        if (grounded) return {242, false};
        if (ysp < 0) return {244, imagePhase > 2u * 256u};
        return {244, imagePhase > 4u * 256u};
    }
};
}
#endif

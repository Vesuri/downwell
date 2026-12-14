#include "core/SkeletonThrower.h"
#include <cstdint>
#include <cstdlib>
#include <iostream>
using downwell::BoneShot;
using downwell::SkeletonThrower;

static void require(bool ok, const char* what) {
    if (!ok) { std::cerr << "FAILED: " << what << '\n'; std::exit(1); }
}

struct Random {
    std::uint32_t word = 0;
    unsigned draws = 0;
    std::uint32_t nextU32() { ++draws; return word; }
};

// The runner's animation advance at imgSp twentieths: Q8 phase plus a
// fifth-of-Q8 residual, as GameplayWorld's advanceEnemyImageQ8.
static void advance(unsigned& phase, unsigned& fifths, unsigned rate) {
    const unsigned total = fifths + rate * 256u * 5u / 20u;
    phase += total / 5u;
    fifths = total % 5u;
}

int main() {
    // First Step: idle 208 becomes the throw at frame 0 and imgSp 0.3; the
    // facing follows the player while image_index < 3.
    {
        SkeletonThrower t; unsigned phase = 0;
        auto e = t.step(false, true, phase);
        require(t.sprite == 207 && t.rate == 6 && t.facing == -1 && e.resetImage && !e.throwBone,
                "first Step starts the throw facing the player");
    }
    // The throw cycle: image_speed takes imgSp at each Step's start, so the
    // bone leaves on the Step where image_index first exceeds 4 (0.3 * 14),
    // the animation stops past 6 with alarm[2] = 30, Alarm 2 rewinds it and
    // Alarm 3 restarts it 15 updates later.
    {
        SkeletonThrower t; unsigned phase = 0, fifths = 0, speed = 0;
        unsigned throwStep = 0, stopStep = 0;
        for (unsigned step = 1; step <= 40; ++step) {
            advance(phase, fifths, speed);
            speed = t.rate;
            const auto e = t.step(false, false, phase);
            if (e.throwBone) { require(!throwStep, "one bone per cycle"); throwStep = step; }
            if (!stopStep && t.alarm[2] == 30) stopStep = step;
        }
        require(throwStep == 16 && t.facing == 1, "bone thrown when image_index passes 4");
        require(stopStep == 23 && t.rate == 0 && t.shot, "animation stops past frame 6");
        t.alarmEvent(2, phase);
        require(phase == 0 && !t.shot && t.alarm[3] == 15, "Alarm 2 rewinds and rearms Alarm 3");
        t.alarmEvent(3, phase);
        require(t.rate == 6, "Alarm 3 restarts the animation");
    }
    // A hit stuns: alarm[1] += 5 (an idle alarm becomes 4), frame 0, imgSp 0
    // and alarm[3] = 30; the Step's tail shows sprite 205 at frame 0.
    {
        SkeletonThrower t; unsigned phase = 0;
        t.step(false, false, phase);
        phase = 3 * 256 + 128;
        const auto e = t.step(true, true, phase);
        t.finish(phase);
        require(e.hitSound && t.hitStun && t.alarm[1] == 4 && t.alarm[3] == 30 && t.rate == 0,
                "hit stun timers");
        require(t.sprite == 205 && phase == 0 && t.facing == -1, "stunned pose faces the player");
        t.alarmEvent(1, phase);
        t.step(false, false, phase);
        t.finish(phase);
        require(!t.hitStun && t.sprite == 207, "Alarm 1 ends the stun");
    }
    // Bone: Create spends three words (xsp, ysp, imgSp), imgSp 0.05..0.5;
    // a rightward throw spins backwards. Gravity 0.1 in exact tenths.
    {
        Random random; random.word = 0;
        BoneShot b; b.create(100, 50, random);
        require(random.draws == 3 && b.sampled == 3277, "bone Create draws three words");
        random.word = 0xffffffffu; b.create(100, 50, random);
        require(b.sampled == 3277 + 29491, "imgSp reaches 0.5");
        b.launch(12, -31);
        require(b.sampled < 0 && b.speed == 65536, "rightward throw reverses the spin");
        b.step();
        require(b.xx == 1012 && b.yy == 470 && b.ysp == -30 && b.x == 101 && b.y == 47, "first bone Step");
        int peak = b.y;
        for (int n = 0; n < 40; ++n) { b.step(); if (b.y < peak) peak = b.y; }
        require(peak == 47 - 43 && b.ysp == 10, "the arc peaks 43 pixels up (3.5 rounds to 4)");
        b.objHp = 0;
        require(b.step() && !b.active && b.speed == 0, "a blast-spent bone ends on its Step");
    }
    // round() halves to even.
    require(BoneShot::roundTenths(25) == 2 && BoneShot::roundTenths(35) == 4 &&
            BoneShot::roundTenths(-25) == -2 && BoneShot::roundTenths(-26) == -3 &&
            BoneShot::roundTenths(14) == 1, "round halves to even");
    // The animation wraps either way over four frames.
    {
        BoneShot b; b.speed = -65536 / 4; b.advanceImage();
        require(b.frame() == 3, "a backwards spin wraps to frame 3");
    }
    std::cout << "skeleton throw cycle, hit stun and bone arc pass\n";
    return 0;
}

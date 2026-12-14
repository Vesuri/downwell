#include "core/JumpySkull.h"
#include <cstdlib>
#include <iostream>
using downwell::JumpySkullMotion;

static void require(bool ok, const char* what) {
    if (!ok) { std::cerr << "FAILED: " << what << '\n'; std::exit(1); }
}

// A flat floor at room pixel y >= floorY (fifths of Q8 at room offsets, as
// GameplayWorld's ops receive them), scripted draws, and a draw count.
struct Ops {
    int floorY = 64;
    std::uint32_t word = 0x80000000u, choice = 0, irandomValue = 2;
    unsigned draws = 0;
    bool meeting(int object, std::int32_t, std::int32_t y, bool& hit) {
        // Mask 243 reaches 8 pixels below the origin.
        const std::int32_t pixel = (y >= 0 ? y : y - 1279) / 1280;
        hit = object != 87 && pixel + 8 > floorY;
        return true;
    }
    std::uint32_t randomWord() { ++draws; return word; }
    std::uint32_t irandom(unsigned) { ++draws; return irandomValue; }
    std::uint32_t chooseIndex(unsigned) { ++draws; return choice; }
};

static JumpySkullMotion fresh(int y) {
    JumpySkullMotion m{};
    m.x = 100 * 65536; m.xsp = 32768; m.y = y * 1280; m.ysp = 0;
    m.alarm0 = -1; m.alarm1 = 30; m.facing = 1;
    return m;
}

int main() {
    // First Step: active latch with alarm[1] = 10 + irandom(5), leapState 1.
    {
        Ops ops; auto m = fresh(56);
        auto e = m.step(false, true, ops);
        require(e.succeeded && m.active && m.leapState == 1 && m.alarm1 == 12 && ops.draws == 1,
                "first Step latches active and redraws the leap alarm");
        require(m.grounded && m.ysp == 0, "standing on the floor");
        require(m.x == 100 * 65536, "grounded skulls do not move sideways");
        e = m.step(false, true, ops);
        require(ops.draws == 1, "the latch draws once");
    }
    // Alarm 1 grounded: leap -2.2 +- 0.3 and choose(1,1,1,-1); airborne: wait.
    {
        Ops ops; auto m = fresh(56); m.step(false, true, ops);
        ops.word = 0x80000000u; ops.choice = 3;
        require(m.alarmLeap(ops) && m.leapState == 2 && !m.grounded, "a grounded skull leaps");
        require(m.ysp == -2816, "jumpsp plus a centred random_range");
        require(m.xsp == -32768, "the fourth choice reverses");
        ops.choice = 0;
        require(!m.alarmLeap(ops) && m.alarm1 == 30, "an airborne skull waits leapTimer");
        // Rise, fall and land: leapState 2 -> 1 with alarm[1] = 30.
        bool landed = false;
        for (int i = 0; i < 80 && !landed; ++i) {
            m.alarm1 = -1;
            m.step(false, true, ops);
            landed = m.grounded;
        }
        require(landed && m.leapState == 1 && m.alarm1 == 30, "landing rearms the leap");
        require(m.facing == -1, "facing follows xsp beyond 0.2");
    }
    // The leap's random range spans +-0.3 (alarm) and +-0.2 (bump).
    {
        Ops ops; auto m = fresh(56); m.step(false, true, ops);
        ops.word = 0; m.alarmLeap(ops);
        require(m.ysp == -2816 - 384, "random_range low end");
        m.grounded = true; ops.word = 0xffffffffu; m.bumpLeap(ops);
        require(m.ysp == -2816 + 256, "bump range high end");
    }
    // A hit: hitStun, alarm[0] += 3 (inactive -1 becomes 2), no motion.
    {
        Ops ops; auto m = fresh(20); m.step(false, true, ops);
        const auto y = m.y;
        auto e = m.step(true, true, ops);
        require(e.hitSound && m.hitStun && m.alarm0 == 2 && m.y == y, "hit stuns in place");
        m.step(true, true, ops);
        require(m.alarm0 == 5, "repeated hits extend the stun");
        require(m.pose(0).sprite == 245, "stunned pose");
    }
    // Out of view: gravity accumulates but the position holds.
    {
        Ops ops; auto m = fresh(20); m.step(false, true, ops);
        const auto y = m.y;
        m.step(false, false, ops);
        require(m.y == y && m.ysp > 0, "outside the view nothing moves");
    }
    // Pose: idle when grounded; the jump holds past frame 2 rising, frame 4 falling.
    {
        auto m = fresh(20);
        m.grounded = true;
        require(m.pose(900).sprite == 242 && !m.pose(900).holdImage, "idle pose");
        m.grounded = false; m.ysp = -10;
        require(m.pose(2 * 256).sprite == 244 && !m.pose(2 * 256).holdImage && m.pose(2 * 256 + 1).holdImage,
                "rising holds past frame 2");
        m.ysp = 10;
        require(!m.pose(4 * 256).holdImage && m.pose(4 * 256 + 1).holdImage, "falling holds past frame 4");
    }
    // Gravity caps at maxgrav 7.
    {
        Ops ops; ops.floorY = 100000; auto m = fresh(0); m.step(false, true, ops);
        for (int i = 0; i < 100; ++i) m.step(false, true, ops);
        require(m.ysp == 7 * 1280, "fall speed capped");
    }
    std::cout << "jumpy skull: first Step, leap, landing, hit stun, view gate, pose and fall cap pass\n";
}

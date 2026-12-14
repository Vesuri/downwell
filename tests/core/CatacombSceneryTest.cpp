// C1.2: spikeTrap, catacombThings, Cobweb and Chain events (CatacombScenery.h)
// against scripted queries: the trap's timing, frames and damage window, its
// rusty choice and propagation, hard mode and time stop, and the decor's first
// Step.
#include "core/CatacombScenery.h"
#include "core/GameMakerRandom.h"
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
using namespace downwell;
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << "FAILED: " << message << '\n'; std::exit(1); }
}
struct World {
    std::vector<CompactSpikeTrapRecord> traps;
    int level = 1, damage = 0, arts = 0;
    bool hard = false, hardActivate = false, stopped = false, bound = false;
    bool onTop = false, inSpikes = false;
    std::vector<int> sounds;
    unsigned flashes = 0;
    CompactSpikeTrapRecord* at(int x, int y) {
        for (auto& t : traps) if (t.live && t.x == x && t.y == y) return &t;
        return nullptr;
    }
};
struct Ops {
    World& w;
    bool stopped() const { return w.stopped; }
    bool boundToField(bool& b) { b = w.bound; return true; }
    bool hardActivate() const { return w.hardActivate; }
    bool hard() const { return w.hard; }
    int level() const { return w.level; }
    CompactSpikeTrapRecord* trapAt(int x, int y) { return w.at(x, y); }
    bool playerOnTop(bool& on) { on = w.onTop; return true; }
    bool playerInSpikes(bool& hit) { hit = w.inSpikes; return true; }
    bool damage() { ++w.damage; return true; }
    bool sound(int id) { w.sounds.push_back(id); return true; }
    bool flash() { ++w.flashes; return true; }
    bool art() { ++w.arts; return true; }
    bool artOf(const CompactSpikeTrapRecord&) { ++w.arts; return true; }
};
CompactSpikeTrapRecord trap(int x, int y) {
    CompactSpikeTrapRecord t; t.x = x; t.y = y; t.live = true; return t;
}
// One update: alarms (index 0, 1), then the Step, as GameplayWorld runs them.
void update(World& w, GameMakerRandom& random) {
    for (unsigned alarm = 0; alarm < 2; ++alarm)
        for (auto& t : w.traps)
            if (t.live && t.alarm[alarm] > 0 && --t.alarm[alarm] == 0) {
                t.alarm[alarm] = -1;
                if (alarm == 0) t.alarm0(); else t.alarm1();
            }
    Ops ops{w};
    for (auto& t : w.traps) require(t.step(random, ops), "trap step");
}

void testCycle() {
    World w; w.level = 3; // level 3: never rusty, no draw
    w.traps.push_back(trap(176, 400));
    GameMakerRandom random(7);
    const auto draws = random.drawCount();
    update(w, random);
    auto& t = w.traps[0];
    require(t.allSet && t.image == 3 && t.rusty == 0 && t.sprite() == 573, "lone trap: frame 3, not rusty");
    require(random.drawCount() == draws, "level 3 draws nothing");
    // Standing on it, grounded: spikes out, sound 190 and the flash.
    w.onTop = true; update(w, random); w.onTop = false;
    require(t.spikeOut == 1 && t.spikeTenths == 40 && t.alarm[0] == 30, "triggered");
    require(w.sounds.size() == 1 && w.sounds[0] == 190 && w.flashes == 1, "trigger sound and flash");
    require(t.spikesDrawn() && t.spikeFrame() == 4, "tips drawn while triggered");
    // Spikes in at a damage-free height until Alarm 0, 30 updates later.
    w.inSpikes = true;
    for (int i = 0; i < 29; ++i) update(w, random);
    require(t.spikeOut == 1 && w.damage == 0, "no damage before the rise");
    update(w, random);
    // Alarm 0 then the Step's first rise: 4.3.
    require(t.spikeOut == 2 && t.spikeTenths == 43 && t.spikeFrame() == 5, "rising");
    // 4.6, 4.9, 5.2 (damage from here), 5.5 (just below: no shink), 5.8.
    const int expect[] = {46, 49, 52, 55, 58};
    for (int i = 0; i < 5; ++i) { update(w, random); require(t.spikeTenths == expect[i], "rise sequence"); }
    require(w.damage == 3, "damage once spikeImage > 5");
    require(w.sounds.size() == 2 && w.sounds[1] == 189 && t.shink, "shink once past 5.5");
    // 6.1 .. 6.999999999999998 (still below 7) .. 7.3; then out.
    for (int i = 0; i < 5; ++i) update(w, random);
    require(t.spikeTenths == 73 && t.spikeOut == 2 && t.spikeFrame() == 0, "7.3 draws frame 8, wrapping to 0");
    update(w, random);
    require(t.spikeOut == 3 && t.alarm[1] == 30 && !t.shink, "out");
    for (int i = 0; i < 30; ++i) update(w, random);
    // Alarm 1 then the first fall: 6.8 ... 3.8, then in.
    require(t.spikeOut == 4 && t.spikeTenths == 68, "falling");
    for (int i = 0; i < 5; ++i) update(w, random);
    require(t.spikeTenths == 43 && t.spikeOut == 4, "falling to 4.3");
    update(w, random);
    require(t.spikeTenths == 38 && t.spikeOut == 0 && !t.spikesDrawn(), "in again");
    // Damage every update while above 5: 52..73 (8) + 3 out-updates + ... .
    require(w.damage > 0, "damaged while out");
}

void testRustyRun() {
    // Three traps in a row, left to right, at level 1: the left end chooses
    // choose(0,1,1); if rusty it passes rusty on to the right, each picks
    // choose(2,2,2,2,3).
    for (unsigned seed = 1; seed < 64; ++seed) {
        World w; w.level = 1;
        w.traps = {trap(176, 400), trap(192, 400), trap(208, 400)};
        GameMakerRandom random(seed), mirror(seed);
        update(w, random);
        const bool rusty = mirror.chooseIndexSmall(3) != 0;
        require(w.traps[0].image == 0 && w.traps[1].image == 1 && w.traps[2].image == 2, "row frames");
        if (!rusty) {
            for (auto& t : w.traps) require(!t.rusty && t.sprite() == 573, "clean run");
            continue;
        }
        // Creation order: the middle and right traps run their (repeated)
        // first Step in the same update, after their left neighbour.
        for (auto& t : w.traps) {
            const int pick = mirror.chooseIndexSmall(5) == 4 ? 3 : 2;
            require(t.rusty == pick && t.sprite() == 574, "rusty run");
        }
        // A rusty 2 never fires; a rusty 3 fires once with no spikes drawn.
        w.onTop = true;
        update(w, random);
        for (auto& t : w.traps) {
            require(!t.spikesDrawn(), "rusty traps draw no spikes");
            require((t.spikeOut == 1) == (t.rusty == 3) && t.alarm[0] < 0, "rusty 3 triggers, never rises");
        }
    }
}

void testHardAndStop() {
    World w; w.level = 1; w.hard = true;
    w.traps.push_back(trap(176, 400));
    GameMakerRandom random(3);
    update(w, random);
    require(w.traps[0].rusty == 0, "hard mode: never rusty");
    // Standing does not trigger in hard mode; the controller's pulse does.
    w.onTop = true; update(w, random);
    require(w.traps[0].spikeOut == 0, "hard: standing does not trigger");
    w.hardActivate = true; update(w, random); w.hardActivate = false;
    require(w.traps[0].spikeOut == 1 && w.traps[0].alarm[0] == 30, "hard pulse triggers");
    // Time stop outside a field holds the alarm; inside, it runs.
    w.stopped = true;
    for (int i = 0; i < 10; ++i) update(w, random);
    require(w.traps[0].alarm[0] == 30, "held by time stop");
    w.bound = true; update(w, random);
    require(w.traps[0].alarm[0] == 29 && w.traps[0].spikeOut == 1, "a field lets the alarm run, the Step stays stopped");
}

struct DecorOps {
    std::vector<std::pair<int, int>> walls; // cell origins
    int arts = 0;
    bool wall(int mask, int x, int y, bool& hit) {
        const int half = mask == 575 ? 4 : mask == 586 ? 6 : 8;
        hit = false;
        for (auto& c : walls)
            hit = hit || (x - half < c.first + 8 && c.first - 8 < x + half && y - half < c.second + 8 && c.second - 8 < y + half);
        return true;
    }
    bool art() { ++arts; return true; }
};
void testDecor() {
    DecorOps ops; ops.walls = {{192, 400}, {176, 304}};
    CompactCatacombDecorRecord web; web.objectId = 299; web.x = 176; web.y = 400; web.live = true;
    require(web.firstStep(ops) && web.flip && ops.arts == 1, "cobweb faces away from a wall on its right");
    CompactCatacombDecorRecord thing; thing.objectId = 297; thing.x = 160; thing.y = 400; thing.live = true;
    require(thing.firstStep(ops) && !thing.flip, "no wall on the right: unflipped");
    // Chain at 176,400: walls at 304 (6 cells up); links every 16 below that.
    CompactCatacombDecorRecord chain; chain.objectId = 300; chain.x = 176; chain.y = 400; chain.live = true;
    require(chain.firstStep(ops) && chain.length == 96, "chain length to the wall above");
    require(chain.chainStep(ops) && chain.frame == 1, "nothing below: frame 1");
    ops.walls.push_back({176, 416});
    CompactCatacombDecorRecord hung = chain; hung.frame = 0;
    require(hung.chainStep(ops) && hung.frame == 0, "a wall below keeps frame 0");
    CompactCatacombDecorRecord open; open.objectId = 300; open.x = 400; open.y = 400; open.live = true;
    require(open.firstStep(ops) && open.length == 176, "no wall within 160: chainLength stops at 176");
}
}

int main() {
    testCycle();
    testRustyRun();
    testHardAndStop();
    testDecor();
    std::cout << "catacomb scenery: spike trap cycle, rusty runs, hard mode, time stop, decor\n";
}

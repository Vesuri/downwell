// W1.16: rmMenu, the garden, as a ground room of GameplayWorld. The geometry
// and walk checks carry over from the old GardenMotion test; the gun, grass,
// wall sounds, "EMPTY!", the landing recharge and camMain's freeCam are new.
#include "core/GameplayWorld.h"
#include "core/GardenGround.h"
#include "core/GardenRoom.h"
#include "core/Replay.h"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <vector>

namespace {
void require(bool ok, const char* what) {
    if (!ok) { std::cerr << "FAILED: " << what << "\n"; std::exit(1); }
}

std::vector<std::uint8_t> readFile(const char* path) {
    std::ifstream in(path, std::ios::binary);
    require(bool(in), path);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
}

downwell::Input make(bool left, bool right, bool fire) {
    downwell::Input input; input.left = left; input.right = right; input.fire = fire; return input;
}

struct Garden {
    std::unique_ptr<GameplayWorld> world;
    std::map<int, unsigned> plays;
    explicit Garden(const downwell::CompactGrassRecord* grass = nullptr, unsigned count = 0, int x = 112) {
        world = std::make_unique<GameplayWorld>(0, true, 0, true, GameplayWorld::EnemyLifecycleBinding{},
            GameplayWorld::BreakableLifecycleBinding{}, GameplayWorld::PlayerLifecycleBinding{}, nullptr, nullptr,
            GameplayWorld::PlayerBirthTiming::construction);
        require(world->effectsSucceeded() && world->enterGardenRoom(x, 512, 1, grass, count), "garden room entered");
    }
    void drain() {
        world->soundRequests().drain([&](const downwell::SoundRequest& r) {
            if (r.kind == downwell::SoundRequest::play) ++plays[r.asset];
        });
    }
    void wake(bool fire = false) { require(world->wakeGardenPlayer(fire), "wake"); drain(); }
    void step(const downwell::Input& input) {
        (void)world->step(downwell::packReplayInput(input));
        require(world->effectsSucceeded(), "garden step succeeds");
        drain();
    }
    int x() const { return 240 + world->player().offsetX(); }
    int y() const { return 176 + world->player().offsetY(); }
    unsigned count(std::initializer_list<int> sounds) const {
        unsigned n = 0;
        for (int s : sounds) { auto i = plays.find(s); if (i != plays.end()) n += i->second; }
        return n;
    }
};
} // namespace

int main(int argc, char** argv) {
    using downwell::GardenGround;
    require(argc == 3, "usage: garden-room-test rooms.dwrm objects.dwob");
    // Geometry: rim tops, the bench from above only, the floor and the gap.
    require(GardenGround::landing(112, 500) == GardenGround::benchStand, "bench carries from above");
    require(GardenGround::landing(112, 507) == GardenGround::floorStand, "bench is thin from below");
    require(GardenGround::landing(280, 400) == GardenGround::rimStand, "rim top");
    require(GardenGround::landing(328, 400) == GardenGround::noLanding, "well gap");
    require(GardenGround::solid(270, 510) && !GardenGround::solid(112, 514), "rim solid, bench thin");
    require(GardenGround::under(112, 506) == GardenGround::metal && GardenGround::under(280, 496) == GardenGround::rock &&
            GardenGround::under(40, 512) == GardenGround::foliage, "landing materials");

    // objGrass's survivors from rmMenu's Create walk (the front end's RNG).
    const auto roomBytes = readFile(argv[1]), objectBytes = readFile(argv[2]);
    const downwell::RoomPack rooms(roomBytes.data(), roomBytes.size());
    const downwell::ObjectPack objects(objectBytes.data(), objectBytes.size());
    downwell::CompactGrassRecord grass[downwell::CompactScenery::grassCapacity];
    unsigned grassCount = 0;
    require(downwell::collectGardenGrass(rooms, objects, grass, grassCount) && grassCount > 0 && grassCount <= 14,
            "garden grass from the room walk");
    for (unsigned i = 0; i < grassCount; ++i)
        require(grass[i].y == 512 && grass[i].sprite >= 635 && grass[i].sprite <= 638 &&
                grass[i].speed16 >= 9830 && grass[i].speed16 < 16384, "grass sprite, place and sway speed");

    // Napping: camMain follows, nothing moves; roomEnd 448 holds the view.
    {
        Garden g;
        for (int i = 0; i < 60; ++i) g.step(make(false, true, true));
        require(g.x() == 112 && g.y() == 512 && g.world->bulletSlotEnd() == 0, "the napping player stays put");
        require(g.world->mainCamera().pixelY() == GardenGround::roomEnd, "roomEnd clamps camMain at 448");
        require(g.world->mainCamera().pixelX() == 112, "the camera rests on the sleeper (xAhead 0 once centred)");
    }

    // Walking right from the bench stops at the rim's side.
    Garden walk;
    walk.wake();
    require(walk.count({69, 70, 71, 72}) == 1, "the wake's foliage soundLand");
    for (int i = 0; i < 150; ++i) walk.step(make(false, true, false));
    require(walk.world->player().grounded() && walk.y() == 512 && walk.x() == 260, "the rim stops a walking player");
    require(walk.count({51, 52, 53, 54}) > 0 && walk.count({86}) == 0, "foliage footsteps, no jump");
    // A jump while holding right lifts it onto the rim and over the gap.
    bool sawRim = false, fell = false;
    for (int i = 0; i < 20; ++i) walk.step(make(false, true, true));
    for (int i = 0; i < 200 && !fell; ++i) {
        const bool overGap = walk.x() >= 300;
        walk.step(make(false, !overGap, false));
        sawRim = sawRim || walk.y() < 500;
        fell = walk.y() >= 625;
    }
    require(walk.count({86}) == 1 && sawRim && fell, "one jump clears the rim into the well");
    require(walk.x() >= 300 && walk.x() <= 356, "the drop stays inside the shaft");
    require(walk.world->bulletSlotEnd() == 0 && walk.world->player().ammo() == 8, "a held jump fires nothing");

    // A jump straight up from the bench's floor lands on the bench (metal).
    Garden bench;
    bench.wake();
    for (int i = 0; i < 121; ++i) bench.step(make(false, false, true));
    require(bench.world->player().grounded() && bench.y() == GardenGround::benchStand, "a held jump lands on the bench");
    require(bench.count({86}) == 1 && bench.count({77, 78, 79, 80}) == 1, "jump 86 and a metal landing");

    // Fire held through the wake is not a jump.
    Garden held;
    held.wake(true);
    for (int i = 0; i < 10; ++i) held.step(make(false, false, true));
    require(held.count({86}) == 0 && held.world->player().grounded(), "wake press is not a jump");

    // The gun (no room check stops scrPlayerShootN): jump, then airborne
    // presses fire the level-0 machine gun down at the floor and the grass.
    Garden gun(grass, grassCount, 176);
    gun.wake();
    for (int i = 0; i < 31; ++i) gun.step(make(false, false, false)); // noControl's first 30 Steps
    gun.step(make(false, false, true));
    gun.step(make(false, false, false));
    unsigned shots = 0, airborne = 0;
    for (int i = 0; i < 200 && airborne < 200; ++i, ++airborne) {
        gun.step(make(false, false, (i & 1) == 0));
        if (gun.world->player().grounded()) break;
        shots = 8 - unsigned(gun.world->player().ammo());
    }
    require(gun.count({18}) >= 1, "sfxGunShot 18 on the gunshot channel");
    require(gun.count({29}) >= 1, "a bullet into the floor sounds foliage 29");
    require(gun.world->compactGuns().casingEnd >= 1, "bulletCasing");
    unsigned laid = 0;
    for (unsigned i = 0; i < gun.world->compactScenery().grassEnd; ++i)
        if (!gun.world->compactScenery().grass[i].active) ++laid;
    (void)shots;
    std::cout << "garden gun: shots " << gun.count({18}) << " walls " << gun.count({29}) << " laid " << laid
              << " empty " << gun.count({26}) << " recharge " << gun.count({27}) << "\n";
    // Hover and empty the charge: every airborne press while the rof allows.
    Garden empty(grass, grassCount, 176);
    empty.wake();
    for (int i = 0; i < 31; ++i) empty.step(make(false, false, false));
    empty.step(make(false, false, true));
    empty.step(make(false, false, false));
    for (int i = 0; i < 400 && !empty.world->player().grounded(); ++i) empty.step(make(false, false, (i & 1) == 0));
    require(empty.world->player().grounded(), "lands after emptying");
    require(empty.count({26}) >= 1, "sfxGunEmpty 26 on the emptying shot");
    require(empty.count({27}) == 1 && empty.world->player().ammo() == 8, "the landing recharge and sfxGunRecharge 27");

    std::cout << "Garden room tests passed\n";
    return 0;
}

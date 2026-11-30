#ifndef DOWNWELL_TESTS_AMIGA_GARDEN_TEST_HOST_H
#define DOWNWELL_TESTS_AMIGA_GARDEN_TEST_HOST_H
// W1.16: the title garden is a GameplayWorld ground room; host tests own it
// on the heap the way DownwellAmiga owns it in public memory.
#include "core/GameplayWorld.h"
#include "core/GardenGround.h"
#include "platform/amiga/AmigaSceneRuntime.h"

inline void configureTestGarden(AmigaSceneRuntime& runtime,
                                const downwell::CompactGrassRecord* grass = nullptr, unsigned count = 0) {
    AmigaSceneRuntime::GardenHost host;
    host.create = [](void*) {
        return new GameplayWorld(0, true, 0, true, GameplayWorld::EnemyLifecycleBinding{},
            GameplayWorld::BreakableLifecycleBinding{}, GameplayWorld::PlayerLifecycleBinding{}, nullptr, nullptr,
            GameplayWorld::PlayerBirthTiming::construction);
    };
    host.destroy = [](void*, GameplayWorld* world) { delete world; };
    runtime.configureGarden(host, grass, count);
}
#endif

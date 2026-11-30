#ifndef DOWNWELL_CORE_GARDEN_ROOM_H
#define DOWNWELL_CORE_GARDEN_ROOM_H

#include "core/CompactScenery.h"
#include "core/GameMakerRandom.h"
#include "core/ObjectPack.h"
#include "core/RoomPack.h"
#include <cstdint>

namespace downwell {

// rmMenu (room 20), the garden: its serialized instances in placement order
// with the recovered Create events applied on the front end's own stream
// (GameMakerRandom(2); the first run starts from the builder checkpoint, so
// the garden draws nothing from the game's RNG).
struct GardenInstance {
    PackedRoomInstance instance;
    PackedObject object;
    int spriteId;
    unsigned frame;
    bool active;
    std::uint32_t speedWord; // objGrass: the image_speed draw
};

constexpr int gardenRoomId = 20;

inline void applyGardenCreate(int codeId, GameMakerRandom& random, GardenInstance& g) {
    switch (codeId) {
    case 836: // groundPlayerSet: genuine irandom(5), not the choose builtin.
        random.irandomSmall(5);
        break;
    case 2478: // objTree: five chances of frame zero, one of frame one.
        g.frame = random.chooseIndexSmall(6) == 5 ? 1U : 0U;
        break;
    case 2480: // groundTrees: static random frame.
        g.frame = random.irandomSmall(3);
        break;
    case 2486: // objGrass: sprite, image_speed, image_index, 10% removal.
        g.spriteId = 635 + static_cast<int>(random.chooseIndexSmall(4));
        g.speedWord = random.nextU32();
        g.frame = random.irandomSmall(3);
        g.active = random.randomIntegerSmall(10) != 0;
        break;
    default:
        break;
    }
}

// Visits every instance; visit(const GardenInstance&) returns false to fail.
template<class Visit>
bool visitGardenInstances(const RoomPack& rooms, const ObjectPack& objects,
                          GameMakerRandom& random, Visit visit) {
    PackedRoom room;
    if (!rooms.findRoom(gardenRoomId, room)) return false;
    for (unsigned index = 0; index < room.instanceCount; ++index) {
        GardenInstance g{};
        PackedObjectEvent create;
        if (!rooms.roomInstance(room, index, g.instance) ||
            !objects.findObject(g.instance.objectId, g.object))
            return false;
        g.spriteId = g.instance.objectId == 60 ? 76 : g.object.spriteId;
        g.frame = 0;
        {
            // image_index from the room (a non-negative binary32).
            union { float value; std::uint32_t bits; } f = {g.instance.imageIndex};
            const unsigned exponent = (f.bits >> 23U) & 0xffU;
            if (!(f.bits & 0x80000000U) && exponent >= 127U && exponent <= 150U)
                g.frame = ((f.bits & 0x007fffffU) | 0x00800000U) >> (150U - exponent);
        }
        g.active = true;
        if (objects.findEvent(g.instance.objectId, 0, 0, create))
            applyGardenCreate(create.codeId, random, g);
        if (!visit(static_cast<const GardenInstance&>(g))) return false;
    }
    return true;
}

// objGrass Create's surviving instances as world scenery. image_speed is
// random_range(0.15, 0.25) in Q16; image_index irandom(3).
inline CompactGrassRecord gardenGrass(const GardenInstance& g) {
    CompactGrassRecord r{};
    r.live = true; r.x = g.instance.x; r.y = g.instance.y; r.sprite = g.spriteId;
    r.phase16 = std::int32_t(g.frame) << 16;
    r.speed16 = 9830 + std::int32_t(((g.speedWord >> 16) * 6554u) >> 16);
    return r;
}

template<unsigned Capacity>
bool collectGardenGrass(const RoomPack& rooms, const ObjectPack& objects,
                        CompactGrassRecord (&grass)[Capacity], unsigned& count) {
    GameMakerRandom random(2);
    count = 0;
    return visitGardenInstances(rooms, objects, random, [&](const GardenInstance& g) {
        if (g.instance.objectId != 313 || !g.active) return true;
        if (count == Capacity) return false;
        grass[count++] = gardenGrass(g);
        return true;
    });
}

} // namespace downwell

#endif

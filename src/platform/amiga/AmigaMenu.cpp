#include "AmigaMenu.h"
#include "core/GardenRoom.h"
#include "core/GameMakerRandom.h"
#include "core/ObjectPack.h"
#include "core/RoomPack.h"

namespace {

constexpr int playerObjectId = 35;

} // namespace

bool amigaBuildMenuDrawList(const downwell::RoomPack& rooms,
                            const downwell::ObjectPack& objects,
                            AmigaMenuDrawList& list) {
    downwell::PackedRoom room;
    downwell::GameMakerRandom random(2);
    list.count = 0;
    list.randomDrawCount = 0;
    if (!rooms.findRoom(downwell::gardenRoomId, room))
        return false;
    // Creates consume RNG in placement order (core/GardenRoom.h).
    if (!downwell::visitGardenInstances(rooms, objects, random,
            [&](const downwell::GardenInstance& g) {
        if (!g.active || !g.object.visible() || g.spriteId < 0 ||
            g.instance.objectId == playerObjectId)
            return true;
        if (list.count == AmigaMenuDrawList::capacity)
            return false;
        list.items[list.count++] = {g.instance.instanceId, g.instance.x, g.instance.y,
            g.instance.objectId, g.spriteId, g.frame, g.object.depth};
        return true;
    }))
        return false;
    list.randomDrawCount = random.drawCount();

    // Creates above must consume RNG in placement order. Painting is a
    // separate order: the selected GMS2 runner traverses layers backwards,
    // and reserves serialized instance elements at the head of each layer.
    // Reorder in place, without another cache-sized allocation on the 68000.
    unsigned destination = 0;
    for (unsigned layerIndex = room.layerCount; layerIndex > 0; --layerIndex) {
        downwell::PackedRoomLayer layer;
        if (!rooms.roomLayer(room, layerIndex - 1, layer)) return false;
        if (layer.type == 1) continue; // Solid room background; cache is cleared.
        if (layer.type != 2 || !layer.visible()) return false;
        for (unsigned member = layer.membershipCount; member > 0; --member) {
            std::uint32_t id;
            if (!rooms.membership(layer.firstMembership + member - 1, id)) return false;
            unsigned source = destination;
            while (source < list.count && list.items[source].instanceId != id) ++source;
            if (source == list.count) continue; // Invisible, inactive or player sprite.
            const auto selected = list.items[source];
            list.items[source] = list.items[destination];
            list.items[destination] = selected;
            list.items[destination++].depth = layer.depth;
        }
    }
    // This static scene adapter only owns serialized scenery. Do not silently
    // append objects missing from its source layers using a legacy sort.
    if (destination != list.count) return false;
    return true;
}

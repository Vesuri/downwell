#include "platform/amiga/AmigaSceneRuntime.h"
#include "GardenTestHost.h"
#include "../../core/OwnedTerrainFixture.h"
#include "platform/amiga/AmigaPortRuntime.h"
#include "platform/amiga/AmigaTerrain.h"
#include "platform/amiga/AmigaGameplayGeneration.h"
#include "platform/amiga/AmigaNaturalRouteVerification.h"
#include "platform/amiga/AmigaOverflowProfileEntry.h"
#include "core/BuilderPatternPack.h"
#include "core/ObjectPack.h"
#include "core/EnemyAlarmEvents.h"
#include "core/Replay.h"
#include "core/GardenGround.h"
#include "core/RoomPack.h"
#include "core/GameMakerRounding.h"
#include "core/GameplayContactProfileInput.h"
#include "core/GameplayEncounterSession.h"
#include "../../core/CollisionOwnerFixture.h"
#include "GameplayEncounterCoverage.h"
#include "../../core/SoundRequestLog.h"
#include "../../../generated/downwell-area-titles.h"
#include "../../../generated/downwell-shop-speech.h"
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>
#include <map>
#include <set>
#include <array>
#include <algorithm>
#include <memory>

namespace {
int parityFrame = 0;
downwell::StateDigest nativeTerrainDigest;
unsigned nativeTerrainPeak=0,nativeRunPeak=0;

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAILED: " << message
                  << " (parity frame " << parityFrame << ")\n";
        std::exit(1);
    }
}

struct LiveSceneWorld {
    AmigaTerrainFragment fragments[amigaAreaOneTerrainFragmentCapacity];
    AmigaTerrainIndex index;
    AmigaAreaOneTerrainBuilder builder{fragments, amigaAreaOneTerrainFragmentCapacity};
    AmigaTerrainCollisionContext collision;
    const downwell::BuilderPatternPack& patterns;
    const downwell::ObjectPack& objects;
    AmigaPortRuntime* runtime = nullptr;
    AmigaTerrainTiles tiles;
    std::unique_ptr<AmigaGameplayGeneration::TerrainLifetimes> terrainLifetimes{
        new AmigaGameplayGeneration::TerrainLifetimes};
    AmigaGameplayGeneration generation;
    downwell::GameplayDitherAbove adoptedDither;

    LiveSceneWorld(const downwell::BuilderPatternPack& pack,
                   const downwell::ObjectPack& definitions)
        : collision{nullptr, nullptr, &pack, nullptr, 0, nullptr},
          patterns(pack), objects(definitions), generation(builder, pack, definitions, index, tiles,terrainLifetimes.get()) {
        downwell::GameMakerRandom random(31);
        require(!generation.step(random, 8192) && random.drawCount() == 0 &&
            builder.fragmentCount() == 0, "unbound generation rejects without RNG or terrain effects");
    }
    static bool generate(void* opaque, AmigaPortRuntime&,
                         downwell::GameMakerRandom& random, int bottom) {
        auto& world = *static_cast<LiveSceneWorld*>(opaque);
        const bool ok = world.generation.step(random, bottom);
        if(ok)world.checkTerrainIdentities();
        require(world.generation.dirtyFirst >= 0 &&
            world.generation.dirtyFirst <= AmigaGameplayGeneration::worldRows &&
            world.generation.dirtyEnd >= 0 &&
            world.generation.dirtyEnd <= AmigaGameplayGeneration::worldRows,
            "generation damage stays within the backing raster");
        return ok;
    }
    void checkTerrainIdentities()const{
        require(terrainLifetimes->valid(),"native terrain identity owner stays valid");
        nativeTerrainPeak=std::max(nativeTerrainPeak,terrainLifetimes->size());
        nativeRunPeak=std::max(nativeRunPeak,terrainLifetimes->runStorage().runsUsed());
        nativeTerrainDigest.addU32(terrainLifetimes->size());
        require(terrainLifetimes->visit([&](const auto& id,bool active,bool destroyed){
            nativeTerrainDigest.addI32(id.object);nativeTerrainDigest.addI32(id.x);nativeTerrainDigest.addI32(id.y);
            nativeTerrainDigest.addU32(id.source);nativeTerrainDigest.addI32(id.creationCode);
            nativeTerrainDigest.addBool(active);nativeTerrainDigest.addBool(destroyed);return true;
        }),"capture native terrain identity replay");
        if(runtime->nativeTerrainInstances()==terrainLifetimes.get()){
            require(terrainLifetimes->visit([&](const auto& id,bool,bool){
                int sprite;unsigned index;bool created;
                if(id.object==60){
                    downwell::WallEndStepState state,expected;
                    if(!terrainLifetimes->initialWallState(id.handle,state)||
                        !downwell::wallRoomCreation(id.creationCode,expected)||state.pillar!=expected.pillar)return false;
                }
                return terrainLifetimes->appearance(id.handle,sprite,index,created)&&created&&
                    sprite==(id.object==99?-2:downwell::terrainTileForArea(runtime->runStage().area))&&
                    index==(id.object==93?23u:0u);
            }),"native room and generated terrain retain source Create appearance");
        }
        if(const auto* reference=runtime->terrainInstances()){
            require(reference->size()==terrainLifetimes->size(),"native identities match scalar birth count");
            unsigned ordinal=0;
            require(terrainLifetimes->visit([&](const auto& id,bool active,bool destroyed){
                const auto* r=reference->find(reference->handle(ordinal++));
                return r&&r->objectId==id.object&&r->x==id.x&&r->y==id.y&&r->sourceInstanceId==id.source&&
                    r->creationCodeId==id.creationCode&&r->active==active&&r->destroyRequested==destroyed;
            }),"native run identities preserve scalar source birth order and state");
        }
    }
    // A native room-entry checkpoint: the builder and gameplay RNG as the
    // main room's Create leaves them, before the entrance field's Create.
    using EntryCheckpoint = bool (*)(AmigaAreaOneTerrainBuilder&, downwell::GameMakerRandom&);
    void bind(AmigaPortRuntime& port, const downwell::RoomPack& rooms,
              const downwell::PackedRoom& room, bool continuing = false,
              EntryCheckpoint entry = nullptr) {
        runtime = &port;
        tiles.clear();
        collision.index = nullptr; collision.runtime = nullptr; collision.fragmentCount = 0;
        require(amigaBuildTerrainIndex(collision, index), "live scene index initializes empty");
        downwell::PreparedRoomTerrain prepared;
        require(prepared.prepare(rooms,room),"live scene admits immutable room terrain");
        collision.index = &index;
        collision.runtime = &port;
        const int emptyBlock = 0;
        port.configureBreakables(&emptyBlock, &emptyBlock, 0);
        if (continuing) {
            require(generation.loadRoomWithStartField(port,rooms,room,&prepared,nullptr,
                [](AmigaPortRuntime& world,AmigaAreaOneTerrainBuilder& builder,
                   const downwell::PackedRoomInstance& instance,void*){
                    return world.resetAreaOneBuilder(builder,instance.x,instance.y);
                }),"continuation builder Create and field follow authored room order");
        } else {
            require(generation.loadRoomWithStartField(port,rooms,room,&prepared,nullptr,
                [](AmigaPortRuntime& world,AmigaAreaOneTerrainBuilder& builder,
                   const downwell::PackedRoomInstance& instance,void* context){
                    require(instance.x==-16&&instance.y==704,"native checkpoint uses authored builder position");
                    downwell::GameMakerRandom random;
                    if(const auto checkpoint=*static_cast<const EntryCheckpoint*>(context)){
                        if(!checkpoint(builder,random))return false;
                    }else builder.resetInitialCheckpointBeforeEntrance(random);
                    world.configureEnemyRandom(random);return true;
                },&entry),"native initial checkpoint and field follow authored room order");
        }
        generation.dirtyFirst = 0; generation.dirtyEnd = AmigaGameplayGeneration::worldRows;
        checkTerrainIdentities();
        generation.bind(port,std::getenv("DOWNWELL_SCALAR_TERRAIN")==nullptr);
        require(generation.dirtyFirst == AmigaGameplayGeneration::worldRows && generation.dirtyEnd == 0,
            "room binding retires previous generation damage");
        port.configureGenerationStep(generate, this);
        port.configureLandingResolver(amigaResolveTerrainLanding, &collision);
        // The normal Amiga build's resolver set (DownwellAmiga.cpp).
        port.configureSolidResolver(amigaResolveTerrainSolid, &collision, amigaResolveTerrainSegment,
            amigaResolveTerrainPlayerMask, amigaResolveTerrainWallContacts, amigaResolveTerrainPlatformContact,
            amigaResolveTerrainCorners, amigaResolveTerrainSolidContact);
        port.configureSolidCells(amigaTerrainSolidCells(collision));
        port.configureTerrainRemoval([](void* context,int,int x,int y){
            return amigaRemoveTerrainWall(*static_cast<AmigaTerrainIndex*>(context),x,y);
        },&index);
    }
};

// The seed-4 natural-route checkpoint includes the entrance field's draw;
// LiveSceneWorld::bind needs the state before it. Rewind by replaying one
// draw fewer and confirm the next draw reaches the published checkpoint.
bool seedFourEntryBeforeEntrance(AmigaAreaOneTerrainBuilder& builder,
                                 downwell::GameMakerRandom& random) {
    downwell::GameMakerRandom published;
    AmigaNaturalRouteVerification::entry(builder, published);
    random.setSeed(4);
    while (random.drawCount() + 1 < published.drawCount()) random.nextU32();
    downwell::GameMakerRandom next(random);
    next.nextU32();
    if (next.drawCount() != published.drawCount() || next.stateIndex() != published.stateIndex())
        return false;
    for (unsigned word = 0; word < 16; ++word)
        if (next.stateWord(word) != published.stateWord(word)) return false;
    return true;
}

bool seedTwoEntryBeforeEntrance(AmigaAreaOneTerrainBuilder& builder,
                                downwell::GameMakerRandom& random) {
    builder.resetInitialCheckpointBeforeEntrance(random);
    return true;
}

// Only seeds with a native room-entry checkpoint can enter gameplay without
// the retired startup reference.
LiveSceneWorld::EntryCheckpoint nativeEntryCheckpoint(unsigned seed) {
    if (seed == 2) return seedTwoEntryBeforeEntrance;
    if (seed == 4) return seedFourEntryBeforeEntrance;
    if (seed == amigaOverflowSeed) return amigaOverflowProfileEntry;
    std::cerr << "FAILED: no native room-entry checkpoint for seed " << seed << '\n';
    std::exit(1);
}

// W1.16: the garden runs in its own world (core/GardenRoom.h's grass
// omitted: these checks only walk and jump).
void configureGarden(AmigaSceneRuntime& runtime) { configureTestGarden(runtime); }

void pressFire(AmigaSceneRuntime& runtime) {
    downwell::Input fire;
    fire.fire = true;
    runtime.step(fire);
    runtime.step(downwell::Input{});
}

std::vector<std::uint8_t> readFile(const char* path) {
    std::ifstream input(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(input),
                                     std::istreambuf_iterator<char>());
}

// W1.14: the garden's natural route (the rim stops a walk).
downwell::Input gardenRoute(const AmigaSceneRuntime& runtime) {
    return downwell::gardenRouteInput(runtime.menuPlayerX());
}

void testGeneratedWorldHandoff(const downwell::ObjectPack& objects) {
    {
        GameplayWorld presentation(0);
        downwell::GameMakerRandom oracle(presentation.randomState());
        presentation.registerLevelExit(4000);
        downwell::GoalTimeField::nextRadius(oracle); // Synchronous Create.
        for (unsigned frame = 0; frame < 100; ++frame) {
            const auto radius = downwell::GoalTimeField::nextRadius(oracle);
            presentation.step(0);
            require(presentation.goalField().radius.equal(radius) &&
                    presentation.randomDrawCount() == oracle.drawCount() &&
                    presentation.randomState().stateIndex() == oracle.stateIndex(),
                    "live world consumes exactly one exit-field Draw value per update");
            for (unsigned word = 0; word < 16; ++word)
                require(presentation.randomState().stateWord(word) == oracle.stateWord(word),
                        "live field Draw preserves the exact RNG stream");
        }
    }
    GameplayWorld world(0), direct(0);
    unsigned terrainCalls = 0;
    const auto terrain = [&](const downwell::DeferredCreateInstance&) { ++terrainCalls; return true; };
    downwell::DeferredCreateInstance rejected{111, 248, 192};
    downwell::DeferredCreateInstance fieldCommand{82,240,900};
    fieldCommand.setTimeFieldRadiusWord(0xffffffffu);
    require(!world.createGeneratedTerrain(fieldCommand,terrain)&&terrainCalls==0&&
        world.timeFields().size()==0&&world.effectsSucceeded(),
        "terrain-only transaction rejects unrelated objects without invoking backend or changing world");
    const auto fieldDraws=world.randomDrawCount();
    require(world.createGeneratedInstance(fieldCommand,objects,terrain) && terrainCalls==0 &&
        world.timeFields().size()==1 && world.timeFields().at(0)->x==240 &&
        world.timeFields().at(0)->y==900 && world.timeFields().at(0)->radius.equal(
            downwell::OrdinaryTimeField::radiusFromWord(0xffffffffu)) && world.randomDrawCount()==fieldDraws,
        "time field registration adopts Create without terrain painting or a second RNG draw");
    require(!world.createGeneratedInstance(rejected, objects,
                [](const downwell::DeferredCreateInstance&) { return false; }) && world.enemyCount() == 0,
            "terrain-registration failure prevents actor creation");
    const downwell::ObjectPack empty(nullptr, 0);
    require(!world.createGeneratedInstance(rejected, empty, terrain) && world.enemyCount() == 0,
            "missing actor metadata fails without registering a partial actor");
    for (int id : {111, 112, 113, 116, 117, 119}) {
        downwell::DeferredCreateInstance command{id, 248, 192};
        command.integerVelocityX = 64; command.integerVelocityY = -26;
        command.velocityX = 99; command.velocityY = 99; // Must use target-neutral integer payload.
        command.integerDirection = 27; command.integerMoveSpeed = 320;
        command.motionState = -1; command.auxiliaryState = 1;
        command.alarms.set(0, 3); command.alarms.set(1, 17);
        command.active = id != 116; command.grounded = id == 111 || id == 112;
        const unsigned slot = world.enemyCount();
        require(world.createGeneratedInstance(command, objects, terrain), "core handoff accepts supported enemy birth");
        downwell::PackedObject definition;
        require(objects.findObject(id, definition), "generated enemy metadata exists");
        const auto& actor = world.enemyAt(slot);
        const auto profile = downwell::enemyCreateProfile(id);
        require(actor.objectId == id && actor.spriteId == definition.spriteId && actor.x == 8 && actor.y == 16 &&
                actor.health == profile.health && actor.reward == profile.reward && actor.imageSpeed == profile.animationRate &&
                actor.speedX == 64 && actor.speedY == -26 && actor.direction == 27 && actor.moveSpeed == 320 &&
                actor.motionState == -1 && actor.auxiliaryState == 1 && actor.alarm0 == 3 && actor.alarm1 == 17 &&
                actor.active == command.active && actor.grounded == command.grounded && actor.awake &&
                actor.activationPending == !command.active,
                "core birth preserves coordinates, metadata, motion, alarms and activation state");
    }
    require(world.randomDrawCount() == direct.randomDrawCount(), "actor handoff does not repeat builder RNG draws");
    require(world.createGeneratedInstance({92, 248, 192}, objects, terrain) && world.breakableActiveAt(8, 16),
            "breakable births use the same world-origin mapping");
    const unsigned beforeShop = terrainCalls;
    require(world.createGeneratedInstance({62, 385, 1024}, objects, terrain) &&
            direct.registerSideCameraLocker(385, 1024) && terrainCalls == beforeShop &&
            world.sideCameraDigest() == direct.sideCameraDigest(),
            "locker Create registers its normalized position synchronously without terrain or RNG work");
    require(world.createGeneratedInstance({277, 384, 1024}, objects, terrain) &&
            direct.registerShop(384, 1024) && terrainCalls == beforeShop,
            "shop Create is synchronous and bypasses plain terrain registration");
    require(world.createGeneratedInstance({306, 480, 2000}, objects,
                [&](const downwell::DeferredCreateInstance&) { return world.levelExitPresent(); }),
            "exit Create precedes its terrain callback");
    direct.registerLevelExit(2000);
    require(world.randomDrawCount() == direct.randomDrawCount() &&
            world.randomState().stateIndex() == direct.randomState().stateIndex(), "handoff retains synchronous Create RNG consumption");
    for (unsigned i = 0; i < 16; ++i)
        require(world.randomState().stateWord(i) == direct.randomState().stateWord(i), "handoff retains all Create RNG words");
    while (world.enemyCount() < world.enemyCapacity)
        require(world.createGeneratedInstance(rejected, objects, terrain), "birth fills remaining actor slots");
    require(!world.createGeneratedInstance(rejected, objects, terrain) && world.enemyCount() == world.enemyCapacity,
            "full world reports failed generation rather than dropping a birth silently");
}

void testDecodedScene(const char* roomPath, const char* objectPath,
                      const char* builderPatternPath) {
    const std::vector<std::uint8_t> roomBytes = readFile(roomPath);
    const std::vector<std::uint8_t> objectBytes = readFile(objectPath);
    const std::vector<std::uint8_t> patternBytes = readFile(builderPatternPath);
    const downwell::RoomPack rooms(roomBytes.data(), roomBytes.size());
    const downwell::ObjectPack objects(objectBytes.data(), objectBytes.size());
    testGeneratedWorldHandoff(objects);
    for (int object : {111, 112, 113, 116, 117, 119}) {
        unsigned mask = 0;
        for (int alarm = 0; alarm < 12; ++alarm) {
            downwell::PackedObjectEvent event;
            if (objects.findEvent(object, 2, alarm, event)) mask |= 1u << alarm;
        }
        require(mask == downwell::enemyAlarmEvents(object),
                "compact native enemy alarm masks match recovered inherited event metadata");
    }
    const downwell::BuilderPatternPack patterns(patternBytes.data(),
                                                patternBytes.size());
    require(rooms.valid() && objects.valid() && patterns.valid(),
            "generated recovery packs are valid for the scene fixtures");
    AmigaSceneRuntime amiga;
    configureGarden(amiga);
    downwell::Input fire;
    fire.fire = true;
    for (int stage = 0; stage < 5; ++stage) {
        amiga.step(fire);
        amiga.step(downwell::Input{});
    }
    amiga.step(fire);
    require(amiga.scene() == AmigaScene::menu,
            "Amiga runtime enters menu on the sixth press");

    downwell::Input released;
    for (int tick = 0; tick < 30; ++tick) {
        amiga.step(released);
        require(amiga.scene() == AmigaScene::menu, "Amiga remains in the garden while idle");
    }

    downwell::Input right;
    right.right = true;
    for (int tick = 0; tick < 500 && amiga.scene() == AmigaScene::menu; ++tick)
        amiga.step(gardenRoute(amiga));
    require(amiga.scene() == AmigaScene::styleSelect,
            "the garden route reaches style select");

    for (int tick = 0; tick < 100; ++tick) {
        amiga.step(released);
        require(amiga.scene() == AmigaScene::styleSelect, "Amiga remains in style select");
    }

    amiga.step(right);
    require(amiga.styleCursor() == 1,
            "style select moves to the locked second style");

    amiga.step(fire);
    require(!amiga.styleSelected(),
            "style select rejects the locked style");

    downwell::Input left;
    left.left = true;
    amiga.step(left);
    require(amiga.styleCursor() == 0,
            "style select returns to the default style");

    amiga.step(released);
    amiga.step(fire);
    require(amiga.styleSelected(),
            "style select confirms the default style");

    for (int tick = 0; tick < 63; ++tick) {
        amiga.step(released);
        require(amiga.scene() == AmigaScene::styleSelect, "style descent stays in style select");
    }
    amiga.step(released);
    require(amiga.scene() == AmigaScene::gameplay,
            "style descent enters gameplay on the pinned frame");

    AmigaPortRuntime forecast(300, false, 1201 - 176, true);
    downwell::PackedRoom terrainRoom;
    AmigaTerrainFragment terrain[amigaInitialTerrainFragmentCount];
    AmigaTerrainEnemy generatedEnemies[AmigaPortRuntime::enemyCapacity];
    AmigaTerrainDecoration
        generatedDecorations[amigaTerrainDecorationCapacity];
    unsigned generatedEnemyCount = 0;
    unsigned generatedDecorationCount = 0;
    downwell::GameMakerRandom gameplayRandom(2);
    int breakableX[amigaTerrainBreakableCapacity];
    int breakableY[amigaTerrainBreakableCapacity];
    require(rooms.findRoom(11, terrainRoom) &&
                amigaBuildInitialAreaOneTerrain(
                    patterns, terrain, amigaInitialTerrainFragmentCount,
                    generatedEnemies, AmigaPortRuntime::enemyCapacity,
                    generatedEnemyCount, &gameplayRandom,
                    generatedDecorations, amigaTerrainDecorationCapacity,
                    &generatedDecorationCount),
            "native forecast terrain is recovered");
    bool sawPlant = false;
    bool sawSpecial = false;
    for (unsigned index = 0; index < generatedDecorationCount; ++index) {
        const AmigaTerrainDecoration& decoration =
            generatedDecorations[index];
        if (decoration.objectId == 289) {
            sawPlant = true;
            require(decoration.spriteId == 550 &&
                        decoration.frame >= 0 && decoration.frame <= 16,
                    "native plants retain recovered sprite frames");
        } else {
            sawSpecial = true;
            require(decoration.objectId == 293 ||
                        decoration.objectId == 296 ||
                        decoration.objectId == 109 ||
                        decoration.objectId == 306,
                    "native decoration list contains SDL-visible objects");
        }
    }
    require(generatedDecorationCount > 0 &&
                generatedDecorationCount <= amigaTerrainDecorationCapacity &&
                sawPlant && sawSpecial,
            "complete recovered decoration population fits native storage");
    const unsigned breakableCount = amigaCollectTerrainBreakables(
        patterns, terrain, amigaInitialTerrainFragmentCount,
        breakableX, breakableY, amigaTerrainBreakableCapacity);
    unsigned expectedBreakables = 0;
    for (const auto& fragment : terrain) {
        for (unsigned row = 0; row < fragment.pattern.rowCount; ++row) {
            std::uint32_t width = 0;
            require(patterns.rowWidth(fragment.pattern, row, width),
                    "forecast pattern row is readable");
            for (unsigned column = 0; column < width; ++column) {
                char symbol = 0;
                require(patterns.cell(fragment.pattern, column, row, symbol),
                        "forecast pattern cell is readable");
                if (symbol != 'B') continue;
                require(expectedBreakables < breakableCount,
                        "each forecast B cell fits native breakable storage");
                const int x = fragment.reversed ? 320 - (column + 1) * 16
                                                : 160 + (column + 1) * 16;
                require(breakableX[expectedBreakables] == x - 240 &&
                        breakableY[expectedBreakables] == fragment.y + int(row) * 16 - 176,
                        "forecast B cells retain serialized positions and order");
                ++expectedBreakables;
            }
        }
    }
    require(expectedBreakables > 0 && breakableCount == expectedBreakables,
            "forecast breakables contain exactly the selected pattern B cells");
    AmigaTerrainCollisionContext terrainContext = {
        &rooms, &terrainRoom, &patterns, terrain,
        amigaInitialTerrainFragmentCount, &forecast
    };
    forecast.configureBreakables(breakableX, breakableY, breakableCount);
    static AmigaTerrainIndex index;
    require(amigaBuildTerrainIndex(terrainContext, index), "terrain fits spatial index");
    auto indexedContext = terrainContext;
    indexedContext.index = &index;
    for (int y = -16; y < 4200; y += 7)
        for (int x = -24; x < 520; x += 7)
            require(amigaResolveTerrainSolid(&terrainContext, x - 240, y - 176) ==
                    amigaResolveTerrainSolid(&indexedContext, x - 240, y - 176),
                    "indexed solid queries match serialized oracle");
    for (int y = -16; y < 4200; y += 31)
        for (int x = -24; x < 520; x += 11)
            require(amigaResolveTerrainLanding(&terrainContext, x - 240, y - 176) ==
                    amigaResolveTerrainLanding(&indexedContext, x - 240, y - 176),
                    "indexed landing queries match serialized oracle");
    terrainContext.index = &index;
    forecast.configureLandingResolver(amigaResolveTerrainLanding,
                                      &terrainContext);
    forecast.configureSolidResolver(amigaResolveTerrainSolid,
                                    &terrainContext);
    forecast.configureEnemyRandom(gameplayRandom);
    require(generatedEnemyCount > 3 &&
                generatedEnemyCount <= AmigaPortRuntime::enemyCapacity,
            "complete recovered enemy population fits native storage");
    for (unsigned enemyIndex = 0;
         enemyIndex < generatedEnemyCount; ++enemyIndex) {
        downwell::PackedObject definition;
        const AmigaTerrainEnemy& enemy = generatedEnemies[enemyIndex];
        require(objects.findObject(enemy.objectId, definition) &&
                    forecast.configureEnemy(
                        enemyIndex, enemy.objectId, definition.spriteId,
                        enemy.x, enemy.y, enemy.speedX, enemy.speedY,
                        amigaEnemyHealth(enemy.objectId),
                        amigaEnemyReward(enemy.objectId),
                        enemy.motionState, enemy.auxiliaryState,
                        enemy.alarm0, enemy.alarm1,
                        enemy.direction, enemy.moveSpeed,
                        enemy.objectId != 116),
                "generated native enemy is configured from recovered data");
    }
    AmigaPortRuntime gameplay(300, false, 1201 - 176, true);
    gameplay.initializeEntryInput(false);
    LiveSceneWorld live(patterns, objects);
    live.bind(gameplay, rooms, terrainRoom);
    for (int tick = 0; tick < 220; ++tick) {
        parityFrame = 534 + tick;
        gameplay.step(0);
        require(gameplay.generationSucceeded(),
                "live terrain generation succeeds until the entrance landing");
        if (gameplay.player().grounded())
            break;
    }
    require(gameplay.player().grounded(),
            "native gameplay lands on the recovered entrance floor");
    // Isolated shop and exit fixture on the landed entrance, not a
    // modification of ordinary 1-1 generation.
    const auto nativeDraws = gameplay.randomDrawCount();
    require(!gameplay.levelExitPresent(), "entrance does not already contain a level exit");
    gameplay.registerLevelExit(4000);
    require(gameplay.levelExitPresent() && gameplay.levelExit().x == 240 &&
        gameplay.levelExit().y == 4000 && gameplay.goalField().x == 240 &&
        gameplay.goalField().y == 4032,
        "exit Create synchronously places the centered exit and offset goal field");
    require(gameplay.randomDrawCount() == nativeDraws + 1,
        "goal-field Create consumes one RNG draw before shop stock creation");
    // Approach from outside the invisible wall, while overlapping counter mask.
    const int x = 240 + gameplay.player().offsetX() + 12;
    const int y = 176 + gameplay.player().offsetY();
    auto* nativeShop = gameplay.registerShop(x, y);
    require(nativeShop, "the world registers a shop");
    const unsigned basePrices[] = {300, 150, 500, 250, 400, 1000};
    const unsigned memberPrices[] = {270, 135, 450, 225, 360, 900};
    for (const auto& item : nativeShop->stock.items)
        require(item.price == basePrices[item.upgrade - 100],
                "unowned Member's Card does not discount live stock");
    require(gameplay.grantUpgrade(14), "the world acquires Member's Card after the first shop exists");
    auto* nativeMemberShop = gameplay.registerShop(x + 1000, y);
    require(nativeMemberShop, "subsequent live shops can be created with the card");
    for (unsigned i = 0; i < 3; ++i) {
        const auto& a = nativeMemberShop->stock.items[i];
        require(a.price == memberPrices[a.upgrade - 100],
                "new shops snapshot the source ten-percent member discount");
        require(nativeShop->stock.items[i].price == basePrices[nativeShop->stock.items[i].upgrade - 100],
            "acquisition does not reprice existing shop stock");
    }
    auto tickShop = [&](bool pressed, bool goLeft = false, bool goRight = false) {
        downwell::Input input; input.fire = pressed; input.left = goLeft; input.right = goRight;
        gameplay.step(downwell::packReplayInput(input));
        require(gameplay.player().grounded(), "the shop fixture stays grounded");
        const auto& a = nativeShop->feedback;
        require(!a.overflow, "merchant feedback does not overflow");
    };
    tickShop(false); tickShop(true);
    require(nativeShop->menu.active && gameplay.shops().noControl,
        "live controller opens and locks movement instead of jumping");
    tickShop(true);
    require(nativeShop->stock.items[0].remaining == 1, "held opening press does not buy");
    tickShop(false); tickShop(true);
    require(nativeShop->stock.items[0].remaining == 1,
        "unfunded purchase preserves stock");
    // Test-only free battery isolates queued grant timing from gem collection.
    nativeShop->stock.items[0] = {101, 1, 0};
    const int capacity = gameplay.player().ammoCapacity();
    tickShop(false); tickShop(true);
    require(gameplay.consumables().pending[1] == 1 && gameplay.player().ammoCapacity() == capacity,
        "purchase queues, rather than immediately applies, battery");
    tickShop(false, true);
    require(gameplay.player().ammoCapacity() == capacity + 1 && nativeShop->menu.cursor == 0,
        "next controller phase consumes grant while left selects Leave");
    tickShop(true);
    require(!gameplay.shops().noControl && !nativeShop->menu.active,
        "live Leave releases movement lock");
    for (int i = 0; i < 20; ++i) tickShop(false, false, true);
    require(240 + gameplay.player().offsetX() <= x - 12,
        "invisible counter wall blocks rightward walking");
    tickShop(false); tickShop(true);
    require(nativeShop->menu.active && nativeShop->stock.items[0].remaining == 0,
        "live reentry preserves sold stock");
    tickShop(false, true); tickShop(true);
    const int exitY = 176 + gameplay.player().offsetY();
    gameplay.registerLevelExit(exitY);
    gameplay.step(0);
    require(gameplay.goalStopped() && gameplay.levelExit().alarm0 == 5,
        "living exit collision stops the player and arms five full alarm phases");
    const auto nativeClock = gameplay.runTimeTicks();
    const int stoppedY = gameplay.player().offsetY();
    for (unsigned tick = 1; tick <= 100; ++tick) {
        downwell::Input locked; locked.fire = true; locked.right = true;
        gameplay.step(downwell::packReplayInput(locked));
        require(gameplay.player().offsetY() == stoppedY && gameplay.runTimeTicks() == nativeClock,
            "exit latch suppresses jump/fall and stops the run clock");
        require(gameplay.exitDitherRequested() == (tick >= 5) &&
            gameplay.levelResultRequested() == (tick >= 94),
            "the live world requests dither at five and results at ninety-five ticks");
        require(gameplay.exitDither().soundRequested == (tick >= 20),
            "exit dither sound follows fifteen alarm phases after tick-five creation");
    }
    std::cout << "Decoded scene fixtures: garden, style select, forecast terrain, entrance landing, shop and exit latch\n";
}
}

void testNumberedGeneration(const char* roomPath,const char* objectPath,const char* patternPath){
    const auto rb=readFile(roomPath),ob=readFile(objectPath),pb=readFile(patternPath);
    downwell::RoomPack rooms(rb.data(),rb.size());downwell::ObjectPack objects(ob.data(),ob.size());
    downwell::BuilderPatternPack patterns(pb.data(),pb.size());downwell::PackedRoom room;
    require(rooms.findRoom(11,room),"numbered generation room");
    std::vector<int> referenceBirths;std::uint64_t referenceDigest=0;
    for(unsigned mode=0;mode<3;++mode){
        auto world=std::make_unique<AmigaPortRuntime>(300,false,1201-176,true);
        auto scattered=std::make_unique<downwell::GameplayScattered>();
        require(world->bindScattered(*scattered),"unindexed generator fixture owns Scattered16 lifetimes");
        auto scene=std::make_unique<LiveSceneWorld>(patterns,objects);
        scene->bind(*world,rooms,room);
        scene->generation.bind(*world,mode!=0);
        if(mode==0)scene->builder.setBreakablePublisher(nullptr);
        auto random=world->randomState();
        // Stop before main-pattern generation creates the unregistered
        // spawner 78. The supplied cursor is a fixture checkpoint, not proof
        // of the complete original startup allocation stream.
        struct Cursor {unsigned next=900000;std::vector<int> births;} cursor;
        auto allocate=[&](int object,unsigned& id){
            cursor.births.push_back(object);id=cursor.next++;
            return mode!=2||cursor.births.size()!=3;
        };
        auto shop=[](const auto&,auto&){return false;};
        const bool ok=scene->generation.withSourceCreation(allocate,shop,[&]{
            require(!scene->generation.withSourceCreation(allocate,shop,[]{return true;}),"nested creation scope rejected");
            for(unsigned tick=0;!scene->builder.fragmentCount()&&tick<64;++tick)
                if(!scene->generation.step(random,100000))return false;
            return scene->builder.fragmentCount()==1;
        });
        if(mode==2){
            if(ok||cursor.births.size()!=3||world->effectsSucceeded())
                std::cerr<<"Numbered failure: ok="<<ok<<" allocations="<<cursor.births.size()
                    <<" effects="<<world->effectsSucceeded()<<"\n";
            require(!ok&&cursor.births.size()==3&&!world->effectsSucceeded(),"numbered generation retains failure prefix");
            require(!scene->generation.step(random,100000)&&cursor.births.size()==3,"failed generation cannot replay allocation");
            continue;
        }
        if(!ok)std::cerr<<"Numbered pattern failed after "<<cursor.births.size()<<" allocations\n";
        require(ok&&!cursor.births.empty(),"numbered generator routes live births");
        unsigned numberedTerrain=0;
        require(scene->terrainLifetimes->visit([&](const auto& id,bool,bool){
            if(id.source<900000)return true;
            ++numberedTerrain;
            return id.source<cursor.next&&cursor.births[id.source-900000]==id.object;
        })&&numberedTerrain,"native runs retain allocated source IDs");
        downwell::StateDigest digest;
        digest.addU64(random.drawCount());digest.addU32(random.stateIndex());
        for(unsigned i=0;i<16;++i)digest.addU32(random.stateWord(i));
        for(unsigned i=0;i<world->breakableSlots();++i){const auto& box=world->breakableSlot(i);
            digest.addU32(box.sourceId);digest.addI32(box.x);digest.addI32(box.y);
            digest.addU32(box.state.breakSound);digest.addU32(box.state.haveGem);
        }
        for(unsigned i=1;i<=scene->tiles.size();++i){const auto& tile=scene->tiles.at(i);
            digest.addI32(tile.x);digest.addI32(tile.objectId);digest.addU32(tile.frame);digest.addU32(tile.next);
        }
        if(!mode){referenceBirths=cursor.births;referenceDigest=digest.value();}
        else require(referenceBirths==cursor.births&&referenceDigest==digest.value(),
            "optimized publishers preserve scalar source-ID order, RNG, box state and tiles");
    }
}

void testBuilderCheckpoints(const char* roomPath, const char* objectPath, const char* patternPath) {
    auto rb = readFile(roomPath), ob = readFile(objectPath), pb = readFile(patternPath);
    downwell::RoomPack rooms(rb.data(), rb.size());
    downwell::ObjectPack objects(ob.data(), ob.size());
    downwell::BuilderPatternPack patterns(pb.data(), pb.size());
    downwell::PackedRoom room;
    require(rooms.findRoom(11, room), "natural route has decoded main room");
    downwell::PackedRoomInstance authoredBuilder;
    require(rooms.roomInstance(room, 0, authoredBuilder) &&
        authoredBuilder.objectId == 65 && authoredBuilder.instanceId == 100856 &&
        authoredBuilder.x == -16 && authoredBuilder.y == 704,
        "builder checkpoint is anchored to the serialized builder, not the player");
    for (unsigned seed : {2u, 4u, amigaOverflowSeed}) {
        downwell::GameMakerRandom nativeRandom;
        AmigaTerrainFragment fragments[19];
        AmigaAreaOneTerrainBuilder checkpoint(fragments, 19);
        if (seed == 2) checkpoint.resetInitialCheckpoint(nativeRandom);
        else if (seed == 4) AmigaNaturalRouteVerification::entry(checkpoint, nativeRandom);
        else {
            require(amigaOverflowProfileEntry(checkpoint, nativeRandom), "overflow checkpoint imports");
            nativeRandom.nextU32(); // This checkpoint precedes entrance-field Create.
        }
        using Commands = std::vector<downwell::DeferredCreateInstance>;
        Commands actual;
        const auto collect = [](void* context, const downwell::DeferredCreateInstance& command) {
            static_cast<Commands*>(context)->push_back(command);
            return true;
        };
        checkpoint.setCreateObserver(collect, &actual);
        bool sawSpawner = false;
        for (unsigned tick = 0; tick < 128 && !checkpoint.endReached(); ++tick) {
            actual.clear();
            downwell::AreaOneBuilderStep step;
            require(checkpoint.stepVisible(patterns, nativeRandom, 100000, step),
                "checkpoint builders generate the complete initial level");
            for (const auto& n : actual)
                if (n.objectId == 78) {
                    require(!sawSpawner && n.x == authoredBuilder.x - 100,
                        "scrBuilder creates its single spawner at self.x minus 100");
                    sawSpawner = true;
                }
        }
        require(sawSpawner && checkpoint.endReached(),
            "all initial checkpoints reach the end with the source-positioned spawner");
    }
}

// Input-only route: inspect terrain to choose buttons, never modify the world.
// Debugger hook: DOWNWELL_SLICE_BREAK_TICK=n calls this before tick n.
__attribute__((noinline)) void sliceBreak(void* world){__asm__ volatile(""::"r"(world):"memory");}

// This checks the actual room builder and collision adapters, not exit fixtures.
void testWorldOneSlice(const char* roomPath, const char* objectPath, const char* patternPath) {
    auto rb=readFile(roomPath),ob=readFile(objectPath),pb=readFile(patternPath);
    downwell::RoomPack rooms(rb.data(),rb.size());
    downwell::ObjectPack objects(ob.data(),ob.size());
    downwell::BuilderPatternPack patterns(pb.data(),pb.size());
    downwell::PackedRoom room;require(rooms.findRoom(11,room),"slice room");
    // The normal Amiga build's ownership: the resource-backed owner registers
    // builder instances at generation and re-registers on activation, which
    // sets same-object Step and alarm order. An unbound world would step
    // by activation slot and is not an oracle for the native route.
    auto sb=readFile("generated/downwell-sprites.dwsc");
    static std::unique_ptr<downwell::SpriteCollisionPack> sprites;
    sprites.reset(new downwell::SpriteCollisionPack(sb.data(),sb.size()));
    static auto owner=downwell::makeCollisionOwner(objects,*sprites,{},{},&rooms,
        downwell::GameplayCollisionOwner::Ownership::nativeScenery,true,true,false);
    // The shipping build's DOWNWELL_EXTERNAL_COLLISION_BACKEND fixes native
    // scenery layers and boxes; nativeScenery selects the same on the host.
    // Host spatial journals are inline (no Amiga leases to bind).
    require(owner->valid(),"slice native collision owner is valid");
    require(owner->declareExternalCollisionBackend(),"slice owner declares the external collision backend");
    static std::unique_ptr<AmigaPortRuntime> gamePointer(new AmigaPortRuntime(300,false,1201-176,true,
        owner->enemyBinding(),owner->breakableBinding(),owner->playerBinding(),nullptr,&rooms,
        GameplayWorld::PlayerBirthTiming::authoredRoom));
    auto& game=*gamePointer;
    require(game.effectsSucceeded()&&owner->attach(game),"slice owner attaches");
    game.configureCompactAreaTitles(downwell::area_titles::entries,downwell::area_titles::count,"english");
    require(game.configureCompactShopSpeech(downwell::shop_speech::entries,downwell::shop_speech::count,"english"),
        "slice merchant speech strings");
    game.initializeEntryInput(false); // normal room-entry scrPlayerInit alarm[2]
    downwell::GameplayEncounterSession session(game,*owner);
    require(session.start(),"slice uses the production encounter session and input edges");
    LiveSceneWorld live(patterns,objects);
    live.bind(game,rooms,room);
    // W2.3 hard-mode route: the same policy after style select's hard mode
    // (objPlayer_n Create's styleUpdate), as the Amiga build applies it.
    const bool hardRoute=std::getenv("DOWNWELL_SLICE_HARD")!=nullptr;
    // DOWNWELL_SLICE_CONTACT (with DOWNWELL_SLICE_HARD): a short death route
    // for the results screens. It never presses the button, so it neither
    // jumps nor shoots, and walks into the nearest enemy level with or above
    // the player while keeping out of stomping reach of one below. It meets
    // only the death route's checks.
    const bool contactDeath=hardRoute&&std::getenv("DOWNWELL_SLICE_CONTACT")!=nullptr;
    unsigned contactHold=0;
    if(hardRoute){
        require(game.beginRun(0,true),"hard-mode slice begins the run");
        live.builder.applyRunStyle(0,true);
    }
    bool died=false;
    // The route's fire cadence phase (variant%40) and W1.5 hover phase and
    // period (variant/40). Shots draw RNG, so every policy change reshuffles
    // the whole route; DOWNWELL_SLICE_VARIANT sweeps them (and
    // DOWNWELL_SLICE_OUTPUT redirects the tape) when re-searching.
    // Default autopilot variants: the plain world-one route and
    // hard-mode-death (both re-searched when the wall test started rounding,
    // W1.15, and again when the landing test did and the emptying shot's
    // smoke and the recharge's shake joined the RNG, W1.31/W1.36), and the
    // spray profile route.
    const unsigned defaultVariant=std::getenv("DOWNWELL_SLICE_SPRAY")?119u:hardRoute?334u:312u;
    const unsigned variant=std::getenv("DOWNWELL_SLICE_VARIANT")?unsigned(std::atoi(std::getenv("DOWNWELL_SLICE_VARIANT"))):defaultVariant;
    const bool hover=!std::getenv("DOWNWELL_SLICE_NO_HOVER");
    const bool shopTour=std::getenv("DOWNWELL_SLICE_SHOP_TOUR")!=nullptr;
    // W1.9 coverage (DOWNWELL_SLICE_MODULE_SHOT): with Reverse Engineering,
    // jump onto a resting GunModule and shoot it down before collecting it.
    const bool moduleShot=std::getenv("DOWNWELL_SLICE_MODULE_SHOT")!=nullptr;
    // W3.7 workload (DOWNWELL_SLICE_SPRAY): tap fire every other pair of
    // updates throughout, breaking every block below (a profiling route; it
    // is not expected to meet the coverage checks). It sees side-room
    // targets from further above, enters the first side room (opening a gem
    // chunk or collecting a module there) and ends back in the shaft once the
    // exit's room-speed ramp is over.
    const bool spray=std::getenv("DOWNWELL_SLICE_SPRAY")!=nullptr;
    std::vector<unsigned> slicePicks;
    if(const char* picks=std::getenv("DOWNWELL_SLICE_PICK"))
        for(const char* p=picks;*p;){char* end=nullptr;slicePicks.push_back(unsigned(std::strtoul(p,&end,10)));
            p=*end?end+1:end;}
    // An upgrade route checks the picked upgrades' witnesses instead of the
    // default route's content coverage (it must still exit every level alive).
    const bool upgradeRoute=!slicePicks.empty();
    std::map<std::string,unsigned> upgradeWitness;
    // W1.10 hard mode's spawner enemies: updates with one active, and deaths.
    std::map<std::string,unsigned> hardWitness;std::set<std::uint32_t> hardDead;
    std::set<std::uint32_t> seenBlasts;std::set<std::uint64_t> seenBlastHits;
    // The upgrades owned in play: the 1-3 clear's pick is never played.
    downwell::UpgradeInventory playedUpgrades{};
    const std::string output=std::getenv("DOWNWELL_SLICE_OUTPUT")?std::getenv("DOWNWELL_SLICE_OUTPUT"):"tmp/world-one-gameplay";
    std::ofstream tape(output+".inputs",std::ios::binary);
    std::ofstream states(output+".states");
    // W2.3: the route's sound requests, drained after every step.
    downwell_test::SoundRequestLog sounds(output+".sounds");
    require(sounds.good(),"open slice sound log");
    game.soundRequests().clear();
    // The bank set DownwellAmiga.cpp has loaded when it drains the step's
    // requests: run throughout; clear from the step that asks for the clear
    // screen until the one that asks for the next level; results from the
    // results' first frame (outside the exit dither) to the restart.
    bool resultsBank=false;
    auto drainSounds=[&]{
        resultsBank=resultsBank||(game.deathResults().active&&!game.exitDither().active);
        const bool clearBank=(game.levelResultRequested()||game.levelClearActive())&&!game.nextLevelRequested();
        sounds.banks(game.soundRequests().tick(),"run",clearBank?"clear":resultsBank?"results":"none");
        sounds.drain(game.soundRequests(),game.soundVoices());
    };
    unsigned routePickups=0,routeNewGunShots=0;
    downwell::Input lastTapeInput;
    require(bool(tape),"open slice input tape");
    unsigned total=0;
    unsigned routeRedBalls=0,routeEyes=0,routeChunks=0;
    // W1.5: side-room time-stops, shards, frozen enemies and doused fires.
    unsigned routeSideStops=0,routeFrozen=0,routeDoused=0,routeShards=0,routeFireViews=0;
    unsigned routeCorpses=0,routeWallHits=0,routeDust=0;
    unsigned routeTitles=0,routeRewards=0,routeGemHigh=0;
    // W1.11: Draws with the 1-HP red pair; updates with a laser's wall hit (96).
    unsigned routeLowHealthRed=0,routeLaserWall=0;
    // W1.8: a shop visit with a funded, a sold-out and an insufficient press,
    // then Leave with the farewell; merchant speech, prompt and reactions.
    unsigned routeShops=0,routeFunded=0,routeSoldOut=0,routePoor=0,routeFarewells=0;
    unsigned routeSpeechFrames=0,routePromptFrames=0,routeThankful=0,routeConfused=0,routeGoodbye=0;
    for(unsigned level=1;level<=3;++level){
        int target=240,deepest=176+game.player().offsetY();unsigned stuck=0,updates=0,shopTick=0;
        std::uint32_t lastSteering=0;unsigned jellies=0,redBalls=0,steeringKills=0,eyes=0;
        // W1.3: boxes, Scattered16, gem chunks and torches on the same route.
        std::set<std::pair<int,int>> brokenPlants,openedChunks,shotChunks,litTorches,doused,abandoned;
        int detourX=0,detourY=0;unsigned detourTicks=0,escape=0,jumpHold=0;bool lastFire=false;long lastPlayerX=0;
        unsigned peakNoLoop=0,peakMoving=0,peakDebris=0,peakGems=0,peakPlants=0,splashes=0,boxBursts=0;
        // W1.6: corpses, wall hits (101 bullet/casing, 96 laser), dust, empty charge.
        unsigned peakCorpses=0,wallHitFrames=0,dustFrames=0,emptyTextFrames=0,emptyShots=0;
        // W1.7: level title, combo counter and rewards, streak bar, gem high.
        unsigned titleFrames=0,comboFrames=0,rewardFrames=0,peakCombo=0,barFrames=0,gemHighFrames=0,afterImageFrames=0;
        // W1.8: the scripted visit (one press per action, then release).
        bool shopVisited=false;std::vector<downwell::Input> shopScript;unsigned shopStep=0;
        // W2.6 coverage (DOWNWELL_SLICE_SHOP_TOUR): after the visit, jump onto
        // the shop table behind the keeper (metal steps and landings, the
        // keeper's anger) and shoot down into it (metal bullet hits).
        unsigned tourPhase=0,tourTicks=0,tourLandings=0,tourHold=0;int tourX=0,tourY=0;bool tourAir=false;
        unsigned speechFrames=0,promptFrames=0;
        // W1.4: GunModule births/pickups, gun changes and the new shot owners.
        unsigned modules=0,pickups=0,gunChanges=0,rangedShots=0,laserShots=0,casings=0,trails=0,notices=0;
        unsigned peakBullets=0,peakCasings=0,peakTrails=0,lastModuleEnd=0,lastTextEnd=0;
        std::set<std::uint32_t> seenShots;
        unsigned resumedAt=0,stopBegan=0,sideStops=0,frozenFrames=0,fieldKills=0,peakShards=0,stoppedUpdates=0,fireViews=0;
        const unsigned blocksBefore=game.blocksDestroyed(),currencyBefore=game.currency();
        require(!game.stopBeforeNextArea(),"cannot finish before Result Alarm 1");
        for(;updates<8000&&!game.levelResultRequested()&&!game.dead();++updates){
            const int x=240+game.player().offsetX(),y=176+game.player().offsetY();
            // Past the exit's room-speed ramp (about a dozen updates).
            if(spray&&sideStops&&!game.timeStopped()&&x>=200&&x<=280&&updates>=resumedAt+24){
                tape.flush();states.flush();sounds.flush();
                std::cout<<"Spray slice ends in the shaft after its first side room: level "<<level
                    <<" tick "<<game.tick()<<" x="<<x<<" y="<<y<<'\n';
                return;
            }
            if(updates%16==0){
                int best=-1000000;
                for(int candidate=168;candidate<=312;candidate+=8){
                    int floor=amigaResolveTerrainLanding(&live.collision,candidate-240,y-176+8);
                    if(floor==downwell::gameplayNoLanding)floor=y+400-176;
                    const int score=std::min(floor+176-y,400)*4-std::abs(candidate-x);
                    if(score>best){best=score;target=candidate;}
                }
            }
            if(y>deepest+8){deepest=y;stuck=0;}else ++stuck;
            if(stuck>=120)target=(updates/120)%2?168:312;
            // Shoot enemies below (spawner children home in on the player)
            // and sidestep one level with the player.
            int threatX=0,threatY=0,threatObject=0;bool below=false,beside=false;
            for(unsigned i=0;stuck<60&&i<game.enemyCount();++i){
                const auto& e=game.enemyAt(i);
                if(!e.active||e.health<=0)continue;
                const int dx=240+e.x-x,dy=176+e.y-y;
                const int reach=e.objectId==118?140:96;
                if(dy>8&&dy<=reach&&std::abs(dx)<=40&&(!below||dy<threatY)){below=true;threatX=dx;threatY=dy;threatObject=e.objectId;}
                else if(!below&&dy>=-28&&dy<=8&&std::abs(dx)<=36){beside=true;threatX=dx;threatY=dy;}
            }
            // Red balls take no stomp: keep falling away from one above.
            int chaserX=0;bool chased=false;
            for(unsigned i=0;stuck<60&&i<game.enemyCount();++i){
                const auto& e=game.enemyAt(i);
                const int dx=240+e.x-x,dy=176+e.y-y;
                if(e.active&&e.health>0&&e.objectId==118&&dy<=8&&dy>=-80&&std::abs(dx)<=72){chased=true;chaserX=dx;}
            }
            const bool stompable=threatObject==111||threatObject==112||threatObject==113||
                threatObject==115||threatObject==116;
            int steer=target;
            // W1.4: the semi-automatic guns keep their distance from red balls.
            const bool chargeRedBall=threatObject==118&&threatY>28&&game.gunType()==0;
            if(below&&(stompable||chargeRedBall))steer=x+threatX;
            else if(below&&threatY<=40)steer=threatX>0?x-24:x+24;
            else if(beside)steer=threatX>0?x-24:x+24;
            else if(chased&&std::abs(target-x)<24)steer=chaserX>0?x-32:x+32;
            downwell::Input input;
            input.left=x>steer+2;input.right=x<steer-2;
            const unsigned cadence=(updates+variant)%40;
            input.fire=cadence==0||cadence==3;
            if(chased)input.fire=false;
            if(below&&std::abs(threatX)<=12)input.fire=updates%4<2;
            if(spray)input.fire=updates%4<2;
            // W1.3 detour: visit a gem chunk in a side room off the shaft, jump
            // onto it and shoot it open. Bounded per target.
            {
                const auto& sc=game.compactScenery();
                int sx=0,sy=0;bool scenery=false,module=false;
                // W1.8: walk to the counter of a shop on the route.
                for(const auto& shop:game.shops().instances)
                    if(!scenery&&!shopVisited&&shop.present&&!abandoned.count({shop.x,shop.y})&&
                       y>=shop.y-160&&y<=shop.y+12&&std::abs(shop.x-x)<=260)
                        {scenery=module=true;sx=shop.x-6;sy=shop.y;}
                // W1.4: collect a resting GunModule in the side rooms first.
                {const auto& g=game.compactGuns();
                for(unsigned i=0;!scenery&&i<g.moduleEnd;++i){const auto& m=g.modules[i];
                    if(m.live&&m.ysp==0&&!abandoned.count({m.x,m.y})&&m.y>=y-64&&m.y<=y+(spray?120:24)&&std::abs(m.x-x)<=220)
                        {scenery=module=true;sx=m.x;sy=m.y;
                         // Shoot it like a gem chunk until it has been rerolled.
                         if(moduleShot&&game.upgrades().levels[1]&&m.objHp>0&&m.objHp<9999)module=false;}}}
                for(unsigned i=0;!scenery&&i<sc.gemChunkEnd;++i){const auto& r=sc.gemChunks[i];
                    if(r.live&&!r.opened&&!abandoned.count({r.x,r.y})&&
                       (detourX==r.x&&detourY==r.y?std::abs(r.y-y)<=48:r.y>=y-16&&r.y<=y+120&&std::abs(r.x-x)<=200))
                        {scenery=true;sx=r.x;sy=r.y;}}
                // W1.5: douse a TorchFire on the route.
                for(unsigned i=0;!scenery&&i<sc.fireEnd;++i){const auto& f=sc.fires[i];
                    if(f.live&&f.active&&!abandoned.count({f.x,f.y})&&
                       (detourX==f.x&&detourY==f.y?std::abs(f.y-y)<=48:f.y>=y-16&&f.y<=y+120&&std::abs(f.x-x)<=200))
                        {scenery=true;sx=f.x;sy=f.y;}}
                if(scenery){
                    if(std::getenv("DOWNWELL_TRACE_SLICE_DETOUR")&&updates%20==0)std::cerr<<"DETOUR level="<<level<<" update="<<updates
                        <<" target="<<sx<<','<<sy<<" module="<<module<<" player="<<x<<','<<y<<" grounded="<<game.player().grounded()
                        <<" ticks="<<detourTicks<<" below="<<below<<" beside="<<beside<<" chased="<<chased<<'\n';
                    if(detourX!=sx||detourY!=sy){detourX=sx;detourY=sy;detourTicks=0;}
                    if(++detourTicks>600){abandoned.insert({sx,sy});escape=240;}
                    // Fight first: the normal threat rules own nearby enemies.
                    if(!below&&!beside&&!chased){
                        const bool grounded=game.player().grounded();
                        input={};input.left=x>sx+1;input.right=x<sx-1;
                        if(grounded){
                            // Release, then a held press for a full jump onto the chunk.
                            if(module){
                                // Hop the room lip or onto a higher floor.
                                if((sy<y-8||game.player().offsetXFixed()==lastPlayerX)&&!lastFire){input.fire=true;jumpHold=1;}
                            }else if(std::abs(x-sx)<=24&&!lastFire){input.fire=true;jumpHold=1;}
                        }else if(jumpHold&&jumpHold<16){input.fire=true;++jumpHold;}
                        else{
                            jumpHold=0;
                            // Above it: stomp-shoot downwards like the threat rule.
                            if(!module&&std::abs(x-sx)<=8&&y<sy)input.fire=updates%4<2;
                            // W1.5: hover across on gunboot shots towards a
                            // target in a side room before falling past it.
                            else if(hover&&std::abs(x-sx)>8&&y<sy+8&&game.player().ammo()>1)
                                input.fire=(updates+variant/40)%(6+variant/240)<2;
                        }
                    }
                }else if(detourX||detourY){detourX=detourY=0;escape=240;}
                if(!scenery&&escape){
                    // Walk back to the shaft, hopping over the room's lip.
                    --escape;input={};input.left=x>242;input.right=x<238;input.fire=(updates%24)==0;
                    if(x>=200&&x<=280)escape=0;
                }
            }
            // At the counter: Up (the fire button) opens the shop.
            if(!shopVisited&&!game.shops().noControl&&game.shops().interactable&&!lastFire){input={};input.fire=true;}
            if(game.shops().noControl){
                if(!shopTick){
                    // Plan on opening: buy the cheapest affordable item, press it
                    // again (sold out), press an item the rest cannot pay, Leave.
                    const downwell::ShopWorld::Instance* open=nullptr;
                    for(const auto& shop:game.shops().instances)if(shop.present&&shop.menu.active)open=&shop;
                    require(open!=nullptr,"slice shop owns the open menu");
                    int funded=-1,poor=-1;const unsigned money=game.currency();
                    for(int i=0;i<3;++i)if(open->stock.items[i].remaining&&open->stock.items[i].price<=money&&
                        (funded<0||open->stock.items[i].price<open->stock.items[funded].price))funded=i;
                    for(int i=0;i<3;++i)if(i!=funded&&open->stock.items[i].price>money-(funded>=0?open->stock.items[funded].price:0))poor=i;
                    shopScript.clear();shopStep=0;
                    auto wait=[&](unsigned n){for(unsigned k=0;k<n;++k)shopScript.push_back({});};
                    int cursor=1;
                    auto moveTo=[&](int to){
                        while(cursor!=to){downwell::Input m;if(to>cursor){m.right=true;++cursor;}else{m.left=true;--cursor;}
                            shopScript.push_back(m);wait(6);}
                    };
                    auto press=[&](unsigned after){downwell::Input m;m.fire=true;shopScript.push_back(m);wait(after);};
                    wait(45); // the greeting
                    if(funded>=0){moveTo(funded+1);press(45);press(45);}
                    if(poor>=0){moveTo(poor+1);press(45);}
                    moveTo(0);press(2);
                }
                input=shopStep<shopScript.size()?shopScript[shopStep++]:downwell::Input{};
                ++shopTick;
            }else{
                if(shopTick){shopVisited=true;++routeShops;escape=240;detourX=detourY=0;
                    if(shopTour)for(const auto& shop:game.shops().instances)
                        if(shop.present&&std::abs(shop.x-x)<=40&&std::abs(shop.y-y)<=24){tourPhase=1;tourX=shop.x;tourY=shop.y;escape=0;}}
                shopTick=0;
            }
            if(tourPhase&&!game.shops().noControl){
                // The glass cases (room y-18..-1 over x+36..x+91) cover the
                // table, so the walkable metal is the cases' top (y-26).
                const bool grounded=game.player().grounded();
                const bool onCases=grounded&&y<=tourY-20&&x>=tourX+30&&x<=tourX+97;
                input={};
                if(std::getenv("DOWNWELL_TRACE_SLICE_TOUR"))std::cerr<<"TOUR phase="<<tourPhase<<" x="<<x-tourX
                    <<" y="<<y-tourY<<" grounded="<<grounded<<" landings="<<tourLandings<<'\n';
                if(++tourTicks>900||(tourPhase==4&&tourLandings>=4)){tourPhase=0;escape=240;}
                else if(tourHold){input.fire=true;--tourHold;input.right=tourPhase==1;}
                else if(tourPhase==1){
                    // From the counter step: walk right past the keeper, then
                    // a full jump onto the cases.
                    if(onCases)tourPhase=2;
                    else if(grounded&&y<=tourY-6){input.right=true;if(x>=tourX+4&&!lastFire)tourHold=16;}
                    else if(grounded){input.left=true;} // fell behind the counter: back to the step
                    else input.right=x<tourX+60;
                }else if(tourPhase==2||tourPhase==3){
                    // Walk the cases' top to the right end and back.
                    const int goal=tourPhase==2?tourX+86:tourX+42;
                    input.right=x<goal-1;input.left=x>goal+1;
                    if(std::abs(x-goal)<=1)++tourPhase;
                }else{
                    // Hop in place and fire down through the cases into the table.
                    if(grounded){if(tourAir)++tourLandings;tourAir=false;if(!lastFire)tourHold=8;}
                    else{tourAir=true;input.fire=updates%4<2;input.left=x>tourX+66;input.right=x<tourX+62;}
                }
            }
            if(contactDeath){
                input={};
                int toward=0,away=0,best=1<<30;
                for(unsigned i=0;i<game.enemyCount();++i){
                    const auto& e=game.enemyAt(i);
                    if(!e.active||e.health<=0)continue;
                    const int dx=240+e.x-x,dy=176+e.y-y;
                    if(dy>8&&dy<=64&&std::abs(dx)<=20)away=dx>0?-1:1;
                    else if(dy<=8&&dy>=-120&&std::abs(dx)+std::abs(dy)<best){best=std::abs(dx)+std::abs(dy);toward=dx>2?1:dx<-2?-1:0;}
                }
                const int step=away?away:toward?toward:(target>x+2?1:target<x-2?-1:0);
                input.left=step<0;input.right=step>0;
                // Out of a pit or off a ledge: a grounded press jumps; it is
                // held through the jump. A press in the air shoots: only on a
                // floor it cannot leave otherwise (no deeper for 60 updates),
                // straight down through the blocks.
                if(game.player().grounded()){
                    contactHold=0;
                    if(stuck>=30&&!lastFire){input.fire=true;contactHold=1;}
                }else if(contactHold&&contactHold<16&&lastFire){input.fire=true;++contactHold;}
                else{contactHold=0;if(stuck>=60&&!away&&!toward){input={};input.fire=updates%4<2;}}
            }
            // Release the style-confirm button before the first gameplay press.
            if(level==1&&updates==0)input={};
            states<<game.tick()<<' '<<level<<' '<<game.player().offsetXFixed()<<' '<<game.player().offsetYFixed()
                <<' '<<game.health()<<' '<<game.randomDrawCount()<<' '<<game.currency()
                <<' '<<game.shops().noControl<<' '<<game.compactShopSpeechLive()<<'\n';
            lastFire=input.fire;lastPlayerX=game.player().offsetXFixed();
            const auto packed=downwell::packReplayInput(input);tape.put(char(packed));++total;lastTapeInput=input;
            downwell::GameplayEncounterSession::Frame frame(session);
            require(frame.valid()&&frame.sampleInput(input),"slice encounter frame samples input");
            const int healthBefore=game.health();
            const unsigned fieldsBefore=game.timeFields().size();
            std::vector<std::uint32_t> liveSteering;
            for(unsigned i=0;i<game.enemyCount();++i){const auto& e=game.enemyAt(i);
                if((e.objectId==115||e.objectId==118)&&e.active)liveSteering.push_back(e.lifetimeId);}
            if(const char* dump=std::getenv("DOWNWELL_TRACE_SLICE_ENEMIES")){
                // N: four ticks from N; -N: every N ticks (no rng column).
                const int arg=std::atoi(dump);const unsigned from=unsigned(arg<0?0:arg);
                if(arg<0?game.tick()%unsigned(-arg)==0&&updates>0:game.tick()>=from&&game.tick()<=from+3){
                    std::cerr<<"DENSE "<<game.tick();if(arg>=0)std::cerr<<" rng="<<game.randomDrawCount();std::cerr<<'\n';
                    for(unsigned i=0;i<game.enemyCount();++i){const auto& e=game.enemyAt(i);
                        std::cerr<<"E"<<i<<" obj="<<e.objectId<<" act="<<e.active<<" x="<<e.x<<" y="<<e.y<<" hp="<<e.health
                            <<" ms="<<e.motionState<<" a0="<<e.alarm0<<" a1="<<e.alarm1<<" fz="<<e.frozen<<" sid="<<e.sourceId<<" life="<<e.lifetimeId<<" slot="<<e.identitySlot<<'\n';}
                }
            }
            const bool stoppedBefore=game.timeStopped();
            std::vector<std::uint32_t> liveEnemies;
            for(unsigned i=0;i<game.enemyCount();++i){const auto& e=game.enemyAt(i);
                if(e.active&&e.health>0)liveEnemies.push_back(e.lifetimeId);}
            if(const char* at=std::getenv("DOWNWELL_SLICE_BREAK_TICK"))if(game.tick()==unsigned(std::atoi(at)))sliceBreak(&game);
            game.step(packed);
            drainSounds();
            if(!(frame.beginDraw(true)&&frame.finish())){
                std::cerr<<"slice frame failure level="<<level<<" update="<<updates<<" tick="<<game.tick()
                    <<" effects="<<game.effectsSucceeded()<<" generation="<<game.generationSucceeded()<<'\n';
                require(false,"slice encounter frame completes");
            }
            {
                const int px=240+game.player().offsetX();
                // A side-room stop begins after the start field's and
                // resumes before the exit (the goal field never resumes).
                if(game.timeStopped()&&!stoppedBefore)stopBegan=updates;
                if(!game.timeStopped()&&stoppedBefore&&stopBegan>0){++sideStops;resumedAt=updates;}
                (void)px;
                if(game.timeStopped())++stoppedUpdates;
                peakShards=std::max(peakShards,game.compactTimeShards().size());
                for(unsigned i=0;i<game.enemyCount();++i){const auto& e=game.enemyAt(i);
                    if(e.active&&e.frozen&&e.health>0)++frozenFrames;}
                // Enemies killed inside a time field (ordinary 82 rooms).
                if(game.timeStopped())for(unsigned i=0;i<game.enemyCount();++i){const auto& e=game.enemyAt(i);
                    if(e.health<=0&&std::find(liveEnemies.begin(),liveEnemies.end(),e.lifetimeId)!=liveEnemies.end()&&
                       (240+e.x<160||240+e.x>320))++fieldKills;}
                const auto& sc=game.compactScenery();
                const int vy=176+game.player().offsetY();
                for(unsigned i=0;i<sc.fireEnd;++i)if(sc.fires[i].live&&sc.fires[i].active&&
                    std::abs(sc.fires[i].y-vy)<100)++fireViews;
            }
            if(game.timeStopped()!=stoppedBefore&&std::getenv("DOWNWELL_TRACE_SLICE_TIME"))
                std::cerr<<"TIME level="<<level<<" update="<<updates<<" stopped="<<game.timeStopped()
                    <<" player="<<240+game.player().offsetX()<<','<<176+game.player().offsetY()
                    <<" shards="<<game.compactTimeShards().size()<<" speed="<<game.roomSpeed()<<'\n';
            {
                const auto& fx=game.compactEffects();const auto& sc=game.compactScenery();
                peakNoLoop=std::max(peakNoLoop,fx.noLoopCount());peakMoving=std::max(peakMoving,fx.movingCount());
                peakDebris=std::max(peakDebris,game.compactDebris().size());peakGems=std::max(peakGems,game.gemSlotEnd());
                peakPlants=std::max(peakPlants,sc.scatteredEnd);
                peakCorpses=std::max(peakCorpses,game.compactCorpses().size());
                {   // W1.10 enmEyefish 114 and neonRedBall 173.
                    bool eyefish=false,neon=false;
                    for(unsigned i=0;i<game.enemyCount();++i){const auto& e=game.enemyAt(i);
                        if(e.objectId!=114&&e.objectId!=173)continue;
                        if(e.active&&e.health>0)(e.objectId==114?eyefish:neon)=true;
                        if(e.health<=0&&hardDead.insert(e.lifetimeId).second)
                            ++hardWitness[e.objectId==114?"eyefishDead":"neonDead"];}
                    if(eyefish)++hardWitness["eyefish"];
                    if(neon)++hardWitness["neon"];
                }
                {   // W1.9: blasts (471 knees, 461 rocket, 463/470 explosions) and what they hit.
                    unsigned end=0;const auto* blasts=game.compactBlasts(end);
                    for(unsigned i=0;i<end;++i){const auto& b=blasts[i];if(!b.live)continue;
                        if(seenBlasts.insert(b.serial).second)
                            ++upgradeWitness[b.sprite==471?"knees":b.sprite==461?"rocket":"explosion"];
                        for(unsigned h=0;h<b.hitCount;++h)
                            if(seenBlastHits.insert(std::uint64_t(b.serial)<<32|b.hits[h]).second)
                                ++upgradeWitness[std::string(b.sprite==471?"knees":b.sprite==461?"rocket":"explosion")+
                                    ((b.hits[h]>>28)==1?"Enemy":"Object")];
                    }
                }
                {   // W1.9 Reverse Engineering: a rerolled module (objHp 9999) and its later pickup.
                    const auto& g=game.compactGuns();
                    for(unsigned i=0;i<g.moduleEnd;++i)if(g.modules[i].live&&g.modules[i].objHp==9999){
                        ++upgradeWitness["moduleReversed"];
                        if(g.modules[i].obtainable)++upgradeWitness["moduleReversedObtainable"];}
                }
                if(game.upgrades().levels[12]&&!game.goalStopped()){ // W1.9 Laser Sight's beam
                    ++upgradeWitness["laserBeam"];
                    // W3.14: the candidate-filtered ray equals the per-step scan.
                    for(bool aim:{true,false}){
                        const auto a=game.laserSightEndpoint(aim),b=game.laserSightEndpointReference(aim);
                        require(a.x.pixel==b.x.pixel&&a.x.fraction==b.x.fraction&&a.y.pixel==b.y.pixel&&
                            a.y.fraction==b.y.fraction,"Laser Sight's filtered ray equals the reference");
                    }
                    if(game.aimAngle()!=0){
                        const auto aimed=game.laserSightEndpoint(),straight=game.laserSightEndpoint(false);
                        ++upgradeWitness["laserAimed"];
                        if(aimed.x.pixel!=straight.x.pixel||aimed.x.fraction!=straight.x.fraction)++upgradeWitness["laserBent"];
                    }
                }
                if(game.player().jetpacking())++upgradeWitness["jetpacking"]; // W1.9 Safety Jetpack
                {   // W1.9 Heart Balloon: held frames, and a pop (live to gone) within a level.
                    static unsigned balloonLevel=0;static bool balloonWasLive=false;
                    const auto& b=game.compactBalloon();
                    if(b.live&&b.held)++upgradeWitness["balloonHeld"];
                    if(balloonWasLive&&!b.live&&balloonLevel==level)++upgradeWitness["balloonPop"];
                    balloonWasLive=b.live;balloonLevel=level;
                }
                {   // W1.9 Hot Casing: a hot casing overlapping a live enemy (the collision it damages through).
                    const auto& g=game.compactGuns();
                    for(unsigned i=0;i<g.casingEnd;++i){const auto& c=g.casings[i];if(!c.live||!c.hot)continue;
                        ++upgradeWitness["hotCasing"];
                        const auto casing=downwell::contactPixelBounds(int((c.x+(1L<<15))>>16),int((c.y+(1L<<15))>>16),1,1,467);
                        for(unsigned e=0;e<game.enemyCount();++e){const auto& enemy=game.enemyAt(e);
                            if(!enemy.active||enemy.health<=0)continue;
                            const auto target=downwell::contactWorldBounds({(enemy.x+240L)*256,(enemy.y+176L)*256,
                                enemy.objectId==117?enemy.motionState:enemy.facing,enemy.imageScaleY(),
                                downwell::enemyContactMask(enemy.objectId,enemy.spriteId,enemy.maskId)});
                            if(downwell::contactBoundsOverlap(casing,target))++upgradeWitness["hotCasingEnemy"];}}
                }
                bool wallHit=false,dust=false,emptyText=false,laserWall=false;
                for(unsigned i=0;i<fx.noLoopCount();++i){const int id=fx.noLoop(i).effect.spriteId;
                    wallHit|=id==101||id==96;laserWall|=id==96;dust|=id==94||id==95||id==62094;}
                routeLaserWall+=laserWall;routeLowHealthRed+=game.lowHealthRed();
                if(std::getenv("DOWNWELL_TRACE_SLICE_FLICKER")&&(laserWall||game.lowHealthRed()))
                    std::cerr<<"FLICKER tick="<<game.tick()<<" red="<<game.lowHealthRed()<<" laserWall="<<laserWall<<'\n';
                for(unsigned i=0;i<game.compactGuns().noticeEnd;++i)
                    emptyText|=game.compactGuns().notices[i].live&&game.compactGuns().notices[i].empty;
                wallHitFrames+=wallHit;dustFrames+=dust;emptyTextFrames+=emptyText;
                titleFrames+=game.compactLevelTitle().live;
                if(game.compactShopSpeechLive())++speechFrames;
                for(const auto& shop:game.shops().instances)if(shop.present){
                    if(shop.prompt.frame()>=2&&!shop.menu.active)++promptFrames;
                    routeThankful+=shop.feedback.thankful!=0;routeConfused+=shop.feedback.confused!=0;routeGoodbye+=shop.feedback.goodbye!=0;
                    using M=downwell::ShopFeedback::Message;
                    switch(shop.feedback.message){
                    case M::maido:++routeFunded;break;
                    case M::question:case M::what:case M::huh:++routeSoldOut;break;
                    case M::poor:++routePoor;break;
                    case M::thank:++routeFarewells;break;
                    default:break;
                    }
                }
                comboFrames+=game.comboCount()>=5;peakCombo=std::max(peakCombo,game.comboCount());
                for(unsigned i=0;i<GameplayWorld::compactComboRewardCapacity;++i)
                    if(game.compactComboRewards()[i].live){++rewardFrames;break;}
                if(game.drawGemStreakHud()&&game.gemStreakHud().show){
                    ++barFrames;gemHighFrames+=game.gemStreak()>=100;
                }
                afterImageFrames+=game.afterImagesDrawn()!=0;
                if(std::getenv("DOWNWELL_TRACE_SLICE_HUD"))
                    std::cerr<<"HUD tick="<<game.tick()<<" level="<<level<<" title="<<game.compactLevelTitle().live
                        <<" combo="<<game.comboCount()<<" reward="<<(rewardFrames!=0)<<" streak="<<game.gemStreak()
                        <<" after="<<game.afterImagesDrawn()<<'\n';
                emptyShots=std::max(emptyShots,game.player().emptyShots());
                if(std::getenv("DOWNWELL_TRACE_SLICE_SCENERY"))for(unsigned i=0;i<sc.gemChunkEnd;++i)
                    if(sc.gemChunks[i].birth==game.tick()){std::cerr<<"CHUNK level="<<level<<" update="<<updates
                        <<" at="<<sc.gemChunks[i].x<<','<<sc.gemChunks[i].y<<'\n';
                        for(int ry=sc.gemChunks[i].y-112;ry<=sc.gemChunks[i].y+48;ry+=16){
                            std::cerr<<ry<<' ';
                            for(int rx=-16;rx<=496;rx+=16)std::cerr<<(rx==sc.gemChunks[i].x&&ry==sc.gemChunks[i].y?'@':
                                amigaResolveTerrainSolid(&live.collision,rx-240,ry-176)?'#':'.');
                            std::cerr<<'\n';
                        }}
                if(std::getenv("DOWNWELL_TRACE_SLICE_SCENERY"))for(unsigned i=0;i<sc.fireEnd;++i)
                    if(sc.fires[i].birth==game.tick()){std::cerr<<"FIRE level="<<level<<" update="<<updates
                        <<" at="<<sc.fires[i].x<<','<<sc.fires[i].y<<" player="<<x<<','<<y<<'\n';
                        for(int ry=sc.fires[i].y-104;ry<=sc.fires[i].y+56;ry+=16){
                            std::cerr<<ry<<' ';
                            for(int rx=-16;rx<=496;rx+=16)std::cerr<<(rx==sc.fires[i].x&&ry==sc.fires[i].y+8?'T':
                                amigaResolveTerrainSolid(&live.collision,rx-240,ry-176)?'#':'.');
                            std::cerr<<'\n';
                        }}
                {
                    const auto& g=game.compactGuns();
                    for(unsigned i=0;i<g.moduleEnd;++i)if(g.modules[i].birth==game.tick()-1||(i>=lastModuleEnd&&g.modules[i].live)){
                        if(i>=lastModuleEnd){++modules;if(std::getenv("DOWNWELL_TRACE_SLICE_GUNS"))std::cerr<<"MODULE level="<<level
                            <<" update="<<updates<<" type="<<g.modules[i].type<<" gun="<<g.modules[i].gun<<" at="<<g.modules[i].x<<','<<g.modules[i].y
                            <<" player="<<x<<','<<y<<'\n';}}
                    lastModuleEnd=g.moduleEnd;
                    if(g.textEnd>lastTextEnd){pickups+=g.textEnd-lastTextEnd;
                        if(std::getenv("DOWNWELL_TRACE_SLICE_GUNS"))std::cerr<<"PICKUP level="<<level<<" tick="<<game.tick()<<" gun="<<game.gunType()<<'\n';}
                    lastTextEnd=g.textEnd;
                    unsigned live=0;
                    for(unsigned i=0;i<game.bulletSlotEnd();++i){const auto& b=game.bulletAt(i);
                        if(!b.active)continue;++live;
                        if(seenShots.insert(b.lifetimeId).second){
                            if(game.gunType()!=0)++routeNewGunShots;
                            if(b.kind==GameplayWorld::BulletState::ranged)++rangedShots;
                            else if(b.kind==GameplayWorld::BulletState::laser){++laserShots;
                                if(std::getenv("DOWNWELL_TRACE_SLICE_GUNS")&&laserShots<=3)std::cerr<<"LASER level="<<level<<" tick="<<game.tick()<<'\n';}}}
                    unsigned liveCasings=0,liveTrails=0;
                    for(unsigned i=0;i<g.casingEnd;++i)if(g.casings[i].live){++liveCasings;if(g.casings[i].birth==game.tick()-1)++casings;}
                    for(unsigned i=0;i<g.trailEnd;++i)if(g.trails[i].live){++liveTrails;if(g.trails[i].birth==game.tick()-1)++trails;}
                    for(unsigned i=0;i<g.noticeEnd;++i)if(g.notices[i].birth==game.tick())++notices;
                    peakBullets=std::max(peakBullets,live);peakCasings=std::max(peakCasings,liveCasings);peakTrails=std::max(peakTrails,liveTrails);
                }
                for(unsigned i=0;i<fx.movingCount();++i)
                    if(fx.moving(i).effect.spriteId==704&&fx.moving(i).effect.frame27==0)++splashes;
                // W1.4: 603 is also the usual gun's muzzle, which faces 270
                // (+/- aim); box bursts are unrotated.
                // W1.4: the box burst's 603 (0.5, 270, -60000) is also the usual
                // gun's muzzle, so count it with the box: one per destruction.
                for(unsigned i=0;i<sc.scatteredEnd;++i)if(sc.scattered[i].live&&sc.scattered[i].spriteId==551)
                    brokenPlants.insert({sc.scattered[i].x,sc.scattered[i].y});
                const bool traceEvents=std::getenv("DOWNWELL_TRACE_SLICE_EVENTS")!=nullptr;
                for(unsigned i=0;i<sc.gemChunkEnd;++i){const auto& r=sc.gemChunks[i];
                    if(r.live&&r.wallHp<30)shotChunks.insert({r.x,r.y});
                    if(r.live&&r.opened&&openedChunks.insert({r.x,r.y}).second&&traceEvents)
                        std::cerr<<"EVENT chunkOpened tick="<<game.tick()<<'\n';}
                if(traceEvents)for(unsigned i=0;i<sc.fireEnd;++i)if(sc.fires[i].live&&sc.fires[i].y>y-100&&sc.fires[i].y<y+100)
                    std::cerr<<"EVENT fireNear tick="<<game.tick()<<" fire="<<sc.fires[i].x<<','<<sc.fires[i].y<<" player="<<x<<','<<y<<'\n';
                if(traceEvents&&fx.noLoopCount()&&fx.noLoop(fx.noLoopCount()-1).effect.frame27==0)
                    std::cerr<<"EVENT noLoop tick="<<game.tick()<<" sprite="<<fx.noLoop(fx.noLoopCount()-1).effect.spriteId<<'\n';
                if(traceEvents)for(unsigned i=0;i<fx.movingCount();++i)if(fx.moving(i).effect.spriteId==118&&fx.moving(i).effect.frame27==0)
                    std::cerr<<"EVENT superFlash tick="<<game.tick()<<'\n';
                for(unsigned i=0;i<sc.torchEnd;++i)if(sc.torches[i].live&&sc.torches[i].allSet&&sc.torches[i].placement>=0)
                    litTorches.insert({sc.torches[i].x,sc.torches[i].y});
                for(unsigned i=0;i<sc.fireEnd;++i)if(sc.fires[i].live&&!sc.fires[i].active&&
                    doused.insert({sc.fires[i].x,sc.fires[i].y}).second&&traceEvents)
                    std::cerr<<"EVENT fireDoused tick="<<game.tick()<<" level="<<level<<" fire="<<sc.fires[i].x<<','<<sc.fires[i].y
                        <<" stopped="<<game.timeStopped()<<" player="<<240+game.player().offsetX()<<','<<176+game.player().offsetY()<<'\n';
            }
            for(unsigned i=0;i<game.enemyCount();++i){
                const auto& e=game.enemyAt(i);
                if(e.objectId!=115&&e.objectId!=118)continue;
                if(e.lifetimeId>lastSteering){lastSteering=e.lifetimeId;++(e.objectId==115?jellies:redBalls);}
                int eye,mirror;if(e.active&&game.redBallEye(e,eye,mirror))++eyes;
                if(!e.active&&e.health<=0&&std::find(liveSteering.begin(),liveSteering.end(),e.lifetimeId)!=liveSteering.end())
                    ++steeringKills;
            }
            if(const char* window=std::getenv("DOWNWELL_TRACE_SLICE_TICKS")){
                const unsigned from=unsigned(std::atoi(window)),to=from+16;
                if(game.tick()>=from&&game.tick()<=to){
                    std::cerr<<"TICK "<<game.tick()<<" rng="<<game.randomDrawCount()<<" blocks="<<game.blocksDestroyed()
                        <<" gems="<<game.gemSlotEnd()<<" player="<<x<<','<<y<<" fire="<<input.fire
                        <<" noLoop="<<game.compactEffects().noLoopCount()<<" stopped="<<game.timeStopped()<<" shards="<<game.compactTimeShards().size()<<" speed="<<game.roomSpeed();
                    for(unsigned i=0;i<game.compactEffects().noLoopCount();++i){const auto& e=game.compactEffects().noLoop(i).effect;
                        std::cerr<<" fx"<<e.spriteId<<'#'<<std::hex<<e.frame27<<std::dec;}
                    for(unsigned i=0;i<game.bulletSlotEnd();++i){const auto& b=game.bulletAt(i);
                        if(b.active)std::cerr<<" shot"<<int(b.kind)<<'@'<<b.x+240<<','<<b.y+176;}
                    for(unsigned i=0;i<game.enemyCount();++i){const auto& e=game.enemyAt(i);
                        if(e.active&&std::abs(240+e.x-x)<80&&std::abs(176+e.y-y)<200)
                            std::cerr<<" obj"<<e.objectId<<'@'<<240+e.x<<','<<176+e.y<<"hp"<<e.health;}
                    std::cerr<<'\n';
                }
            }
            // W1.9 Timeout: damage leaves a new time field at the player.
            if(game.health()<healthBefore&&game.timeFields().size()>fieldsBefore)++upgradeWitness["timeoutField"];
            if(std::getenv("DOWNWELL_TRACE_SLICE_DAMAGE")&&game.health()<healthBefore){
                std::cerr<<"DAMAGE level="<<level<<" update="<<updates<<" hp="<<game.health()<<" player="<<x<<','<<y
                    <<" stuck="<<stuck<<" ammo="<<game.player().ammo()<<" below="<<below<<" steer="<<steer;
                for(unsigned i=0;i<game.enemyCount();++i){const auto& e=game.enemyAt(i);
                    if(e.active&&std::abs(240+e.x-x)<40&&std::abs(176+e.y-y)<40)
                        std::cerr<<" obj"<<e.objectId<<'@'<<240+e.x<<','<<176+e.y;}
                std::cerr<<'\n';
            }
            if(!game.effectsSucceeded()||!game.generationSucceeded()){
                std::cerr<<"slice failure level="<<level<<" update="<<updates<<" effects="<<game.effectsSucceeded()
                    <<" generation="<<game.generationSucceeded()<<" fx="<<game.compactEffects().valid()
                    <<'/'<<game.compactEffects().noLoopCount()<<'/'<<game.compactEffects().movingCount()
                    <<" debris="<<game.compactDebris().valid()<<'/'<<game.compactDebris().size()
                    <<" gems="<<game.gemCount()<<'/'<<game.gemSlotEnd()
                    <<" scenery="<<game.compactScenery().scatteredEnd<<'/'<<game.compactScenery().gemChunkEnd
                    <<'/'<<game.compactScenery().torchEnd<<'/'<<game.compactScenery().fireEnd<<'\n';
                require(false,"slice update succeeds");
            }
        }
        (void)boxBursts;
        std::cout<<"Slice level="<<level<<" boxes="<<game.blocksDestroyed()-blocksBefore
            <<" plants="<<brokenPlants.size()<<" chunksShot="<<shotChunks.size()<<" chunksOpened="<<openedChunks.size()
            <<" torches="<<litTorches.size()<<" doused="<<doused.size()<<" splashes="<<splashes
            <<" currency="<<game.currency()-currencyBefore<<" peak noLoop="<<peakNoLoop<<" moving="<<peakMoving
            <<" debris="<<peakDebris<<" gems="<<peakGems<<" plants="<<peakPlants<<std::endl;
        std::cout<<"Slice level="<<level<<" modules="<<modules<<" pickups="<<pickups<<" gun="<<game.gunType()
            <<" ranged="<<rangedShots<<" laser="<<laserShots<<" casings="<<casings<<" trails="<<trails<<" notices="<<notices
            <<" peak bullets="<<peakBullets<<" casings="<<peakCasings<<" trails="<<peakTrails<<std::endl;
        std::cout<<"Slice level="<<level<<" sideStops="<<sideStops<<" stoppedUpdates="<<stoppedUpdates
            <<" peak shards="<<peakShards<<" frozenFrames="<<frozenFrames<<" fieldKills="<<fieldKills
            <<" fireViews="<<fireViews<<std::endl;
        std::cout<<"Slice level="<<level<<" peak corpses="<<peakCorpses<<" wallHitFrames="<<wallHitFrames
            <<" dustFrames="<<dustFrames<<" emptyShots="<<emptyShots<<" emptyTextFrames="<<emptyTextFrames<<std::endl;
        std::cout<<"Slice level="<<level<<" titleFrames="<<titleFrames<<" comboFrames="<<comboFrames
            <<" peak combo="<<peakCombo<<" rewardFrames="<<rewardFrames<<" barFrames="<<barFrames
            <<" gemHighFrames="<<gemHighFrames<<" afterImageFrames="<<afterImageFrames<<std::endl;
        routeTitles+=titleFrames!=0;routeRewards+=rewardFrames;routeGemHigh+=afterImageFrames;
        if(level==3&&!upgradeRoute)require(routeTitles==3&&routeRewards,"every level shows its title and the route earns a combo reward");
        routeCorpses=std::max(routeCorpses,peakCorpses);routeWallHits+=wallHitFrames;routeDust+=dustFrames;
        if(level==3&&!upgradeRoute)require(routeCorpses&&routeWallHits&&routeDust,"the route leaves corpses, wall hits and dust");
        std::cout<<"Slice level="<<level<<" jellies="<<jellies<<" redBalls="<<redBalls
            <<" steeringKills="<<steeringKills<<" eyeFrames="<<eyes<<std::endl;
        std::cout<<"Slice level="<<level<<" updates="<<updates<<" hp="<<game.health()
            <<" exit="<<game.levelResultRequested()<<" x="<<game.player().offsetX()<<" y="<<game.player().offsetY()
            <<" shop="<<game.shops().noControl<<std::endl;
        if(game.dead()&&hardRoute){
            // The death route: the depleted run's sequence through
            // DeathMenu's results (fill, goals) with no further input.
            died=true;
            unsigned tail=0;
            for(;tail<900;++tail){
                downwell::Input input;const auto packed=downwell::packReplayInput(input);tape.put(char(packed));++total;
                downwell::GameplayEncounterSession::Frame frame(session);
                require(frame.valid()&&frame.sampleInput(input),"death frame samples input");
                game.step(packed);
                drainSounds();
                require(frame.beginDraw(true)&&frame.finish(),"death frame completes");
                if(sounds.plays(330))break; // DeathMenu Draw: the bar completed
            }
            std::cout<<"Slice death level="<<level<<" tail="<<tail<<" results="<<game.deathResults().active<<std::endl;
            require(game.deathSequence().menuReady&&game.deathResults().active,"the death route reaches the results");
            break;
        }
        routeSpeechFrames+=speechFrames;routePromptFrames+=promptFrames;
        std::cout<<"Slice level="<<level<<" shopVisited="<<shopVisited<<" speechFrames="<<speechFrames<<" promptFrames="<<promptFrames
            <<" funded="<<routeFunded<<" soldOut="<<routeSoldOut<<" poor="<<routePoor<<" farewells="<<routeFarewells
            <<" thankful="<<routeThankful<<" confused="<<routeConfused<<" goodbye="<<routeGoodbye<<" currency="<<game.currency()<<std::endl;
        if(level==3&&!upgradeRoute)require(routeShops&&routeFunded&&routeSoldOut&&routePoor&&routeFarewells,
            "the route visits a shop: a purchase, a sold-out and a too-poor reply, and the farewell");
        if(level==3&&!upgradeRoute)require(routeSpeechFrames&&routePromptFrames&&routeThankful&&routeConfused&&routeGoodbye,
            "the merchant speaks, the prompt shows and the keeper reacts");
        for(const auto& shop:game.shops().instances)if(shop.allocated)
            std::cout<<"Slice level="<<level<<" shopAt="<<shop.x<<','<<shop.y<<" stock="<<shop.stock.items[0].upgrade<<'/'<<shop.stock.items[0].price
                <<' '<<shop.stock.items[1].upgrade<<'/'<<shop.stock.items[1].price<<' '<<shop.stock.items[2].upgrade<<'/'<<shop.stock.items[2].price<<std::endl;
        if(level==1&&!upgradeRoute)require(jellies&&steeringKills,"1-1 spawns white jellies and the route defeats one");
        if(level>=2){routeRedBalls+=redBalls;routeEyes+=eyes;}
        if(level==3&&!upgradeRoute)require(routeRedBalls&&routeEyes,"1-2/1-3 spawn red balls with drawn eyes");
        routeChunks+=openedChunks.size();routePickups+=pickups;
        if(level==3&&!upgradeRoute)require(routeChunks,"the route opens a gem chunk");
        if(level==3&&!upgradeRoute)require(routePickups&&routeNewGunShots,"the route collects a GunModule and fires its gun");
        routeSideStops+=sideStops;routeFrozen+=frozenFrames+fieldKills;routeDoused+=doused.size();
        routeShards=std::max(routeShards,peakShards);routeFireViews+=fireViews;
        if(level==3&&!upgradeRoute)require(routeSideStops&&routeShards,"the route stops time in a side room with shards");
        if(level==3&&!upgradeRoute)require(routeFrozen,"the route freezes or field-kills an enemy");
        if(level==3&&!upgradeRoute)require(routeFireViews&&routeDoused,"the route shows and douses a TorchFire");
        // The spray workload may die: keep its complete tape and states.
        tape.flush();states.flush();
        require(!game.dead()&&game.levelResultRequested(),"input-only slice reaches exit alive");
        playedUpgrades=game.upgrades();
        bool heart=false;require(game.enterLevelClear(0,heart),"slice Result Create");
        unsigned clear=0;bool moved=false,offersLogged=false;
        // AmigaUpgradeScene passes left/right press edges against the
        // previous frame's input, the last gameplay frame's included.
        downwell::Input previousClear=lastTapeInput;
        for(;clear<600&&!game.nextLevelRequested();++clear){
            states<<game.tick()<<' '<<level<<' '<<game.player().offsetXFixed()<<' '<<game.player().offsetYFixed()
                <<' '<<game.health()<<' '<<game.randomDrawCount()<<' '<<game.currency()
                <<' '<<game.shops().noControl<<' '<<game.compactShopSpeechLive()<<'\n';
            bool fire=clear%4==2;downwell::Input input;
            // W1.9 (DOWNWELL_SLICE_PICK=id,id,...): move the cursor to the
            // first offered upgrade in the list, one press per tick, and
            // confirm only once it is there. Without the list the route
            // keeps the default middle choice.
            const auto& sel=game.levelClear().selection;
            if(sel.visible){
                const auto& offers=game.levelClear().offers.ids;
                if(!offersLogged){offersLogged=true;std::cout<<"Slice offers level="<<level;
                    for(unsigned i=0;i<=sel.lastIndex;++i)std::cout<<' '<<offers[i];std::cout<<std::endl;}
                int want=-1;
                for(unsigned id:slicePicks){for(unsigned i=0;i<=sel.lastIndex;++i)if(offers[i]==id){want=int(i);break;}
                    if(want>=0)break;}
                if(want>=0&&unsigned(want)!=sel.cursor){
                    fire=false;
                    if(!moved){input.right=unsigned(want)>sel.cursor;input.left=unsigned(want)<sel.cursor;}
                    moved=!moved;
                }else moved=false;
                if(fire)std::cout<<"Slice pick level="<<level<<" upgrade="<<offers[sel.cursor]<<std::endl;
            }
            input.fire=fire;tape.put(char(downwell::packReplayInput(input)));++total;
            const bool leftEdge=input.left&&!previousClear.left,rightEdge=input.right&&!previousClear.right;
            previousClear=input;lastTapeInput=input;
            downwell::GameplayEncounterSession::Frame frame(session);
            require(frame.valid()&&frame.sampleInput(input),"slice Result frame samples input");
            require(game.stepLevelClear(fire,leftEdge,rightEdge,heart,[](auto,unsigned){}),"slice Result Step");
            drainSounds();
            require(frame.beginDraw(true)&&frame.finish(),"slice Result frame completes");
        }
        require(game.nextLevelRequested(),"slice Result Alarm 1");
        std::cout<<"Slice clear="<<clear<<" rng="<<game.randomDrawCount()<<std::endl;
        if(level<3){
            downwell::Input input;input.fire=true;
            require(game.prepareNextLevel(input,300),"slice next cavern");
            live.bind(game,rooms,room,true);
        }else{
            const int priorMusic=game.backgroundMusicId();
            const auto priorRandom=game.randomDrawCount();
            require(game.stopBeforeNextArea(),"slice scrNextLevel boundary");
            require(game.runStage().area==2&&game.runStage().level==1&&
                !game.nextLevelRequested()&&!game.levelClearActive(),"slice destination is 2-1");
            int destinationMusic=-1;
            require(downwell::RunSession::areaMusic(game.runStage().area,destinationMusic)&&destinationMusic==195,
                "destination levelBeginCue selects bgmArea2");
            require(game.backgroundMusicId()==priorMusic&&game.randomDrawCount()==priorRandom,
                "scrNextLevel neither starts destination music nor consumes RNG before the new room");
            require(!game.stopBeforeNextArea(),"slice transition is consumed once");
        }
    }
    // W2.6 coverage routes: another variant is its own route (world-one-v335).
    std::string routeName=hardRoute?(died?"hard-mode-death":"hard-mode"):"world-one";
    if(upgradeRoute){
        routeName=hardRoute?"hard-upgrade":"upgrade";
        for(unsigned id:slicePicks)routeName+="-"+std::to_string(id);
    }
    if(variant!=defaultVariant||shopTour||moduleShot||upgradeRoute)routeName+="-v"+std::to_string(variant);
    if(shopTour)routeName+="-tour";
    if(moduleShot)routeName+="-shot";
    if(contactDeath)routeName+="-contact";
    sounds.flush(); // complete even when a check below fails (route sweeps)
    std::cout<<"World one slice sounds: "<<sounds.requests()<<" requests, "<<sounds.kinds(downwell::SoundRequest::play)
        <<" plays, peak "<<sounds.peakVoices()<<" voices, dropped "<<sounds.dropped()<<'\n';
    require(sounds.dropped()==0,"the slice never overflows the sound request ring");
    // Group 1: jumps, landings, footsteps, the recharge, wall hits.
    if(!contactDeath){
        require(sounds.plays(86)&&sounds.plays(27)&&sounds.plays(29),"the route jumps, recharges and hits walls");
        bool landed=false,stepped=false;
        for(int id=66;id<=82;++id)landed|=sounds.plays(id)!=0;
        for(int id=48;id<=65;++id)stepped|=sounds.plays(id)!=0;
        require(landed&&stepped,"the route lands and runs on terrain");
    }else require(died,"the contact route dies");
    std::string reason;
    if(died)require(sounds.plays(89)&&sounds.plays(5)&&sounds.plays(319)&&sounds.plays(328),
        "the death route hurts, dies, opens the results and fills the bar");
    std::cout<<"Slice lowHealthRed="<<routeLowHealthRed<<" laserWall="<<routeLaserWall<<std::endl;
    if(hardRoute&&!contactDeath){
        std::cout<<"Slice hard enemies";
        for(const char* k:{"eyefish","eyefishDead","neon","neonDead"})std::cout<<' '<<k<<'='<<hardWitness[k];
        std::cout<<std::endl;
        require(hardWitness["eyefish"]&&hardWitness["neon"],"hardSet1 spawns an eyefish and a neon red ball");
    }
    if(upgradeRoute){
        std::cout<<"Slice upgrades";
        for(const auto& w:upgradeWitness)std::cout<<' '<<w.first<<'='<<w.second;
        std::cout<<std::endl;
        const auto& owned=playedUpgrades;
        const auto need=[&](unsigned id,bool seen,const char* what){
            if(owned.levels[id])require(seen,what);
        };
        need(0,upgradeWitness["knees"]&&upgradeWitness["kneesEnemy"]+upgradeWitness["kneesObject"],
            "Exploding Knees blasts at a stomp and the blast hits something");
        need(18,upgradeWitness["rocket"]!=0,"Rocket Jump's blast appears at a jump");
        need(9,sounds.plays(47)!=0,"the Drone follows the player and fires (sound 47)");
        need(5,sounds.plays(342)!=0,"a Gunpowder Block fires its shot (sound 342)");
        need(11,sounds.plays(83)!=0,"Knife and Fork eats a dead body (sound 83)");
        need(8,upgradeWitness["hotCasing"]&&upgradeWitness["hotCasingEnemy"],"a Hot Casing touches an enemy");
        need(17,upgradeWitness["timeoutField"]!=0,"Timeout leaves a time field where the player is hurt");
        need(22,upgradeWitness["jetpacking"]&&sounds.plays(343)!=0,"the Safety Jetpack thrusts out of charge (loop 343)");
        need(12,upgradeWitness["laserBeam"]!=0,"Laser Sight draws its beam");
        need(12,upgradeWitness["laserAimed"]==0||upgradeWitness["laserBent"]!=0,
            "an aiming gun (NOPPY's aimAngle) bends the Laser Sight beam");
        need(1,upgradeWitness["moduleReversed"]&&upgradeWitness["moduleReversedObtainable"],
            "Reverse Engineering rerolls a shot-down gun module");
        need(15,upgradeWitness["balloonHeld"]&&upgradeWitness["balloonPop"]&&sounds.plays(91)+sounds.plays(92)+sounds.plays(93)!=0,
            "an enemy pops the held Heart Balloon (sfxEnmExplode)");
        need(3,upgradeWitness["explosion"]!=0&&sounds.plays(91)+sounds.plays(92)+sounds.plays(93)!=0,
            "a shot-down Rest in Pieces corpse explodes (bulletExplosion1, sounds 91-93)");
    }
    require(sounds.matchesExpectation(routeName,reason),reason.c_str());
    std::cout<<"World one slice route passed: "<<routeName<<' '<<total<<" inputs\n";
}

void testNaturalExit(const char* roomPath, const char* objectPath, const char* patternPath) {
    auto rb = readFile(roomPath), ob = readFile(objectPath), pb = readFile(patternPath);
    downwell::RoomPack rooms(rb.data(), rb.size());
    downwell::ObjectPack objects(ob.data(), ob.size());
    downwell::BuilderPatternPack patterns(pb.data(), pb.size());
    downwell::PackedRoom room;
    require(rooms.findRoom(11, room), "natural route has decoded main room");
    const bool sweep = std::getenv("DOWNWELL_VERIFY_ROUTE_SWEEP") != nullptr;
    // Only seeds with a native room-entry checkpoint can be swept.
    const std::vector<unsigned> seeds = sweep ? std::vector<unsigned>{2, 4}
                                             : std::vector<unsigned>{4};
    for (unsigned seed : seeds) {
        std::cout << "Natural route seed=" << seed << std::endl;
        AmigaNaturalRouteVerification nativeRoute;
        std::vector<unsigned> profileInputs[2];
        downwell::OwnedTerrainFixture terrainInstances;
        AmigaPortRuntime game(300, false, 1201 - 176, true,{},{},{},&terrainInstances);
        game.initializeEntryInput(false);
        LiveSceneWorld live(patterns, objects);
        live.bind(game, rooms, room, false, nativeEntryCheckpoint(seed));
        int target = 240;
        int deepestY = 176 + game.player().offsetY();
        unsigned noDescent = 0;
        unsigned updates = 0;
        for (; updates < 2500 && !game.levelResultRequested() && !game.dead(); ++updates) {
            const int x = 240 + game.player().offsetX(), y = 176 + game.player().offsetY();
            if (updates % 16 == 0) {
                int best = -1000000;
                for (int candidate = 180; candidate <= 300; candidate += 8) {
                    int floor = amigaResolveTerrainLanding(&live.collision, candidate - 240, y - 176 + 8);
                    if (floor == downwell::gameplayNoLanding) floor = y + 400 - 176;
                    const int score = std::min(floor + 176 - y, 400) * 4 - std::abs(candidate - x);
                    if (score > best) { best = score; target = candidate; }
                }
            }
            // Escape local ledges using ordinary inputs, including when
            // corrected source RNG changes later generated geometry.
            {
                if (y > deepestY + 8) { deepestY = y; noDescent = 0; }
                else ++noDescent;
                if (noDescent >= 120) target = (updates / 120) % 2 ? 180 : 300;
            }
            downwell::Input input;
            input.left = x > target + 2; input.right = x < target - 2;
            input.fire = updates % 40 == 0 || updates % 40 == 3;
            if (noDescent >= 120) input.fire = updates % 12 == 0;
            if (seed == 4 && !sweep)
                require(downwell::packReplayInput(input) == downwell::packReplayInput(nativeRoute.input(game, live.collision)),
                    "native input controller reproduces the test natural route");
            if(seed==4)profileInputs[0].push_back(downwell::packReplayInput(input));
            game.step(downwell::packReplayInput(input));
            parityFrame = updates;
            require(game.generationSucceeded(), "natural route live generation succeeds");
        }
        if (sweep) {
            require(!game.dead() && game.levelResultRequested(),
                "every pinned sweep route reaches its generated exit alive within budget");
            std::cout << "Route sweep seed=" << seed << " updates=" << updates
                << " outcome=" << (game.dead() ? "death" : game.levelResultRequested() ? "exit" : "budget")
                << " health=" << game.health() << " gems=" << game.currency()
                << " depth=" << deepestY << " enemies=" << game.enemyCount() << std::endl;
            continue;
        }
        if(game.dead() || !game.levelResultRequested())
            std::cerr << "Natural route incomplete seed=" << seed << " updates=" << updates
                << " position=" << 240+game.player().offsetX() << ',' << 176+game.player().offsetY()
                << " target=" << target << " health=" << game.health()
                << " fields=" << game.timeFields().size() << " rng=" << game.randomDrawCount()
                << " dead=" << game.dead() << std::endl;
        require(!game.dead() && game.levelResultRequested(),
            "input-only route reaches a naturally generated exit alive");
        require(terrainInstances.valid()&&terrainInstances.size()>0,
            "natural generation publishes individual terrain lifetimes");
        const auto oldTerrain=terrainInstances.handle(0);
        require(game.enterLevelClear(0, false),
            "natural exit transfers to upgrade scene");
        require(terrainInstances.size()==0&&!terrainInstances.find(oldTerrain),
            "natural Result entry retires generated terrain before the upgrade screen");
        bool heartA = false;
        unsigned clearUpdates = 0;
        for (; clearUpdates < 400 && !game.nextLevelRequested(); ++clearUpdates) {
            bool fireA = true;
            require(game.stepLevelClear(fireA, false, false, heartA,
                [](downwell::LevelClearSelection::Effect, unsigned) {}),
                "natural upgrade sequence advances");
        }
        require(game.nextLevelRequested(), "natural upgrade sequence finishes within budget");
        const auto carriedKills = game.enemiesDefeated();
        std::cout << "Natural carried kills=" << carriedKills << std::endl;
        downwell::Input held; held.fire = true;
        require(game.prepareNextLevel(held, 319),
            "natural route enters second cavern");
        require(terrainInstances.size()==0&&!terrainInstances.find(oldTerrain),
            "natural level advance retires generated terrain before regeneration");
        require(game.runStage().level == 2,
            "natural route advances exactly one level");
        require(game.enemiesDefeated() == carriedKills,
            "the room loader preserves the run kill total used by results");
        live.bind(game, rooms, room, true);
        for (unsigned tick = 0; tick < 120; ++tick) {
            downwell::Input input;
            input.fire = tick < 4;
            if (seed == 4) require(downwell::packReplayInput(input) ==
                downwell::packReplayInput(nativeRoute.input(game, live.collision, tick)), "native reentry inputs match");
            if(seed==4)profileInputs[1].push_back(downwell::packReplayInput(input));
            game.step(downwell::packReplayInput(input));
            parityFrame = tick;
            require(game.generationSucceeded(), "second-cavern live generation succeeds");
        }
        require(terrainInstances.size()>0&&terrainInstances.handle(0).generation>oldTerrain.generation,
            "natural second-cavern generation cannot revive a first-cavern key");
        std::cout << "Natural exit seed=" << seed << " gameplay=" << updates
                  << " upgrade=" << clearUpdates << " reentry=120 passed\n";
        if (seed == 4) {
            bool reached = false;
            unsigned shopUpdates = 0;
            deepestY = 176 + game.player().offsetY();
            noDescent = 0;
            for (; shopUpdates < 1500 && !game.dead() && !game.levelResultRequested(); ++shopUpdates) {
                const unsigned tick = shopUpdates;
                const int x = 240 + game.player().offsetX(), y = 176 + game.player().offsetY();
                if (tick % 16 == 0) {
                    int best = -1000000;
                    for (int candidate = 180; candidate <= 300; candidate += 8) {
                        int floor = amigaResolveTerrainLanding(&live.collision, candidate - 240, y - 176 + 8);
                        if (floor == downwell::gameplayNoLanding) floor = y + 400 - 176;
                        const int score = std::min(floor + 176 - y, 400) * 4 - std::abs(candidate - x);
                        if (score > best) { best = score; target = candidate; }
                    }
                }
                if (y > deepestY + 8) { deepestY = y; noDescent = 0; }
                else ++noDescent;
                if (noDescent >= 120) target = (tick / 120) % 2 ? 180 : 300;
                for (const auto& shop : game.shops().instances)
                    if (shop.present && y < shop.y + 12 && y > shop.y - 200) target = shop.x - 6;
                downwell::Input input;
                input.left = x > target + 2; input.right = x < target - 2;
                input.fire = tick % 40 == 0 || tick % 40 == 3;
                if (noDescent >= 120) input.fire = tick % 12 == 0;
                require(downwell::packReplayInput(input) == downwell::packReplayInput(nativeRoute.input(game, live.collision, tick + 120)),
                    "native natural shop approach inputs match");
                profileInputs[1].push_back(downwell::packReplayInput(input));
                game.step(downwell::packReplayInput(input));
                parityFrame = tick;
                require(game.generationSucceeded(), "shop approach live generation succeeds");
                if (game.shops().interactable) { reached = true; ++shopUpdates; break; }
                if (std::getenv("DOWNWELL_TRACE_SHOP_ROUTE") && tick % 200 == 0) {
                    std::cout << "Shop approach tick=" << tick << " xy=" << x << ',' << y
                        << " target=" << target << " health=" << game.health() << std::endl;
                    for (const auto& shop : game.shops().instances) if (shop.present)
                        std::cout << "  shop=" << shop.x << ',' << shop.y << std::endl;
                }
            }
            require(reached, "ordinary input reaches the generated second-level shop");
            unsigned secondUpdates = 120 + shopUpdates;
            auto shopTick = [&](bool fire, bool left = false) {
                downwell::Input input; input.fire = fire; input.left = left;
                require(downwell::packReplayInput(input) == downwell::packReplayInput(nativeRoute.input(game, live.collision, secondUpdates++)),
                    "native natural shop and return inputs match");
                profileInputs[1].push_back(downwell::packReplayInput(input));
                game.step(downwell::packReplayInput(input));
                nativeRoute.check(game);
                require(nativeRoute.failures == 0, "native natural shop assertions pass on host");
                require(game.generationSucceeded(), "natural shop live generation succeeds");
            };
            shopTick(false); shopTick(true);
            require(game.shops().noControl, "natural counter opens shop instead of jumping");
            const downwell::ShopWorld::Instance* activeShop = nullptr;
            for (const auto& shop : game.shops().instances) if (shop.menu.active) activeShop = &shop;
            require(activeShop != nullptr, "generated shop owns active menu");
            const auto originalStock = activeShop->stock.items[0];
            const unsigned money = game.currency();
            shopTick(true); // Held opening input must remain filtered.
            require(activeShop->stock.items[0].remaining == originalStock.remaining && game.currency() == money,
                "held opening input neither purchases nor spends naturally collected gems");
            shopTick(false); shopTick(true);
            const bool affordable = money >= originalStock.price;
            require(activeShop->stock.items[0].remaining == originalStock.remaining - unsigned(affordable) &&
                game.currency() == money - (affordable ? originalStock.price : 0),
                "natural purchase response preserves or deducts actual price and stock");
            shopTick(false, true); // Cursor 1 -> Leave.
            shopTick(true);
            require(!game.shops().noControl, "natural shop Leave returns movement ownership");
            const int sideCamera = game.cameraOffsetX();
            unsigned returnUpdates = 0;
            for (; returnUpdates < 240; ++returnUpdates) {
                const int x = 240 + game.player().offsetX();
                shopTick(returnUpdates % 40 == 0, x > 240);
                if (240 + game.player().offsetX() < 280 && game.cameraOffsetX() == 0) break;
            }
            std::cout << "Natural shop seed=4 approach=" << shopUpdates << " affordable=" << affordable
                      << " gems=" << money << " price=" << originalStock.price << " return=" << nativeRoute.returnFrames
                      << " camera=" << sideCamera << "->" << game.cameraOffsetX() << std::endl;
            require(sideCamera != 0 && returnUpdates < 240 && !game.dead(),
                "natural shop return releases side camera and reaches main shaft alive");
            std::cout << "Natural route second-level updates=" << secondUpdates << '\n';
            require(nativeRoute.done && nativeRoute.returnFrames == returnUpdates+1,
                "native natural route completion matches the test route timing");
            if(std::getenv("DOWNWELL_EXPORT_SHOP_PROFILE")) {
                for(unsigned level=0;level<2;++level){
                    std::cout<<"SHOP_TAPE "<<level+1;
                    for(auto input:profileInputs[level])std::cout<<' '<<input;
                    std::cout<<'\n';
                }
                std::cout<<"SHOP_FINAL "<<game.health()<<' '<<game.currency()<<' '
                    <<game.player().offsetX()<<' '<<game.player().offsetY()<<' '
                    <<game.randomDrawCount()<<' '<<game.randomState().stateIndex();
                for(unsigned i=0;i<16;++i)std::cout<<' '<<game.randomState().stateWord(i);
                std::cout<<'\n';
            }
        }
    }
}

int main(int argc, char** argv) {
    if(argc>=4&&std::getenv("DOWNWELL_VERIFY_WORLD_ONE_SLICE")){
        testWorldOneSlice(argv[1],argv[2],argv[3]);return 0;
    }
    {
        downwell::EncounterInput input;
        downwell::Input held;held.fire=true;
        input.sample(held);
        AmigaSceneRuntime beforeReset;
        beforeReset.step(held,input.publication());
        require(beforeReset.splashStage()==2,"shared fresh Confirm advances native splash");
        input.resetPublication();
        AmigaSceneRuntime afterReset;
        input.sample(held);
        afterReset.step(held,input.publication());
        require(afterReset.splashStage()==1,"held Confirm across scene reset is not a fresh press");
        input.sample({});afterReset.step({},input.publication());
        input.sample(held);afterReset.step(held,input.publication());
        require(afterReset.splashStage()==2,"release then press advances native splash");
    }
    {
        static GameplayWorld shaken(0,true,0,true),plain(0,true,0,true);
        auto oracle=shaken.randomState();const auto before=shaken.randomDrawCount();
        const int dx=int(oracle.irandom(2))-1,dy=int(oracle.irandom(4))-2;
        unsigned transitions=0;
        require(shaken.withPlayerTimeTransition([&](const auto& player,const auto& motion,int x,int y){
            ++transitions;
            require(player.x==x&&player.y==y&&
                x==240+downwell::roundGameMakerQ8(motion.offsetXFixed())&&
                y==176+downwell::roundGameMakerQ8(motion.offsetYFixed())&&shaken.randomDrawCount()==before,
                "native transition sees new published player coordinates before camera RNG");
            return shaken.requestTimeStopCameraShake();
        },[&]{shaken.step(0);return shaken.effectsSucceeded();}),"native transition requests shake inside player Begin Step");
        plain.step(0);
        require(shaken.effectsSucceeded()&&plain.effectsSucceeded()&&
            shaken.randomDrawCount()==before+4&&plain.randomDrawCount()==before&&
            shaken.cameraOffsetX()==plain.cameraOffsetX()+dx&&
            shaken.cameraOffsetY()==plain.cameraOffsetY()+dy,
            "native camera samples source-ordered shake after alarm countdown without altering easing");
        for(unsigned word=0;word<16;++word)
            require(shaken.randomState().stateWord(word)==oracle.stateWord(word),"native shake preserves exact WELL state");
        shaken.step(0);plain.step(0);
        require(transitions==1&&shaken.randomDrawCount()==before+4&&
            shaken.cameraOffsetX()==plain.cameraOffsetX()&&shaken.cameraOffsetY()==plain.cameraOffsetY(),
            "native second-tick alarm removes shake without additional RNG");
        shaken.step(0);plain.step(0);
        require(shaken.checkpoint()==plain.checkpoint(),"expired shake leaves no permanent scrolling offset");
    }
    for(bool nested:{false,true}){
        auto world=std::make_unique<GameplayWorld>(0,true,0,true);
        unsigned transitions=0,alarms=0;
        world->configureRoomAlarms([](void* p){++*static_cast<unsigned*>(p);return true;},&alarms);
        const auto draws=world->randomDrawCount();const auto clock=world->runTimeTicks();
        auto unused=[](const auto&,const auto&,int,int){return true;};
        require(!world->withPlayerTimeTransition([&](const auto&,const auto&,int,int){
            ++transitions;
            if(nested){
                require(!world->withPlayerTimeTransition(unused,[]{return true;}),"nested native transition scopes are rejected");
                return true; // A caller cannot hide the world's failed state.
            }
            return false;
        },[&]{world->step(0);return world->effectsSucceeded();}),"failed native transition stops the tick");
        require(transitions==1&&!alarms&&world->randomDrawCount()==draws&&world->runTimeTicks()==clock+1,
            "transition failure retains earlier clock work and prevents later alarms and camera RNG");
        world->step(0);
        require(transitions==1&&!alarms&&world->randomDrawCount()==draws,"failed native world does not retry transition");
    }
    {
        struct Capture {unsigned calls=0;std::uint32_t revision=1;bool okay=true;} capture;
        static GameplayWorld world(0);
        const auto read=[](void* p){return static_cast<Capture*>(p)->revision;};
        const auto collect=[](void* p,GameplayWorld::EnemyStepOrder&){
            auto& c=*static_cast<Capture*>(p);++c.calls;return c.okay;
        };
        world.configureEnemyStepOrder(collect,&capture,read);
        world.step(0);const auto first=capture.calls;
        require(first==1,"enemy order captured once across unchanged phase boundaries");
        world.step(0);require(capture.calls==first,"unchanged enemy order retained across frames");
        ++capture.revision;world.step(0);
        require(capture.calls==first+1,"revision mutation rebuilds enemy order");
        world.configureEnemyStepOrder(collect,&capture,read);world.step(0);
        require(capture.calls==first+2,"rebinding invalidates retained enemy order");
        capture.revision=0xffffffffu;world.step(0);const auto saturated=capture.calls;
        world.step(0);require(capture.calls>saturated,"saturated revision never reuses capture");
        world.configureEnemyStepOrder(collect,&capture);world.step(0);const auto uncached=capture.calls;
        world.step(0);require(capture.calls>uncached,"legacy callback always captures");
    }
    if(argc>=4&&std::getenv("DOWNWELL_VERIFY_CONTACT_PROFILE")){
        const auto roomBytes=readFile(argv[1]),objectBytes=readFile(argv[2]),patternBytes=readFile(argv[3]);
        downwell::RoomPack rooms(roomBytes.data(),roomBytes.size());
        downwell::ObjectPack objects(objectBytes.data(),objectBytes.size());
        downwell::BuilderPatternPack patterns(patternBytes.data(),patternBytes.size());
        downwell::PackedRoom room;
        require(rooms.valid()&&objects.valid()&&patterns.valid()&&rooms.findRoom(11,room),"contact profile resources");
        const bool encounterSearch=std::getenv("DOWNWELL_ENCOUNTER_PROFILE_SEARCH")!=nullptr;
        const bool search=encounterSearch||std::getenv("DOWNWELL_CONTACT_PROFILE_SEARCH")!=nullptr;
        unsigned seedCount=1,seedFirst=2,routeFirst=0,routeEnd=64;
        if(const char* count=std::getenv("DOWNWELL_ENCOUNTER_SEEDS")){
            char* end=nullptr;const auto parsed=std::strtoul(count,&end,10);
            require(encounterSearch&&end!=count&&!*end&&parsed>=1&&parsed<=64,
                "encounter seed count must be 1..64 in encounter-search mode");
            seedCount=static_cast<unsigned>(parsed);
        }
        if(const char* selected=std::getenv("DOWNWELL_ENCOUNTER_CASE")){
            char trailing=0;
            require(encounterSearch&&seedCount==1&&
                std::sscanf(selected,"%u:%u%c",&seedFirst,&routeFirst,&trailing)==2&&
                seedFirst>=1&&seedFirst<=65535&&routeFirst<64*32,
                "encounter case must be seed:route (seed 1..65535, route 0..2047), without a seed sweep");
            routeEnd=routeFirst+1;
        }
        struct TerrainBirthAudit {
            unsigned walls=0,platforms=0,other=0;
            bool birth(downwell::InstanceHandle,const downwell::GameplayTerrainInstances::Record& r){
                if(r.objectId==60)++walls;else if(r.objectId==93)++platforms;else ++other;
                return true;
            }
            bool retire(downwell::InstanceHandle,const downwell::GameplayTerrainInstances::Record&){return true;}
            bool activation(downwell::InstanceHandle,const downwell::GameplayTerrainInstances::Record&,bool){return true;}
            bool membership(downwell::InstanceHandle,const downwell::GameplayTerrainInstances::Record&,bool){return true;}
            unsigned total()const{return walls+platforms+other;}
        };
        for(unsigned seed=seedFirst;seed<seedFirst+seedCount;++seed)
        for(unsigned phase=encounterSearch?routeFirst:search?0:downwell::gameplayContactProfilePhase;
            phase<(encounterSearch?routeEnd:search?10u:downwell::gameplayContactProfilePhase+1);++phase){
            if(encounterSearch)std::cout<<"Encounter case seed="<<seed<<" route="<<phase<<std::endl;
            TerrainBirthAudit births,worstBirths;unsigned worstBirthTick=0;
            downwell::OwnedTerrainFixture terrain(downwell::GameplayTerrainInstances::Binding::bind(births));
            AmigaPortRuntime game(300,false,1201-176,true,{},{},{},&terrain);game.initializeEntryInput(false);
            LiveSceneWorld live(patterns,objects);live.bind(game,rooms,room,false,nativeEntryCheckpoint(seed));
            unsigned firstDamage=0,damageFrames=0,currencyBirths=0,currencyAdvances=0;
            GameplayEncounterCoverage coverage;
            for(unsigned tick=0;tick<downwell::gameplayContactProfileFrames;++tick){
                births={};
                auto input=downwell::gameplayContactProfileInput(game.tick(),240+game.player().offsetX(),
                    176+game.player().offsetY(),phase);
                if(encounterSearch){
                    // Search input routes only. Neither owner nor gameplay RNG
                    // is altered. Keep the source entry checkpoint unchanged.
                    require(downwell::gameplayEncounterProfileInput(tick,240+game.player().offsetX(),
                        176+game.player().offsetY(),phase,input),"bounded encounter route");
                }
                game.step(downwell::packReplayInput(input));
                require(terrain.valid(),"contact tape terrain identity store remains valid");
                if(births.total()>worstBirths.total()){worstBirths=births;worstBirthTick=tick+1;}
                require(game.effectsSucceeded()&&game.generationSucceeded(),"contact tape runtime remains valid");
                require(coverage.sample(game,tick+1),"contact encounter census remains valid");
                if(game.damageNumbers().size()){if(!firstDamage)firstDamage=tick+1;++damageFrames;}
                if(!search||encounterSearch){
                    parityFrame=tick;
                    // This tape creates currency through combat after the
                    // engine animation boundary, not as room-start instances.
                    for(unsigned i=0;i<game.gemCapacity;++i){
                        const auto& gem=game.gemAt(i);if(!gem.active)continue;
                        // The runner's phase creation cutoff excludes rewards
                        // born in bullet Step / Collision. Create is age zero;
                        // first animation and first Step both occur next tick.
                        if(gem.age==0){
                            ++currencyBirths;
                            require(gem.motion.animation.phaseBits()==0,
                                "combat-born currency retains Create frame in its birth tick");
                        }else if(gem.age==1){
                            ++currencyAdvances;
                            downwell::RunnerImageValue expected{};bool crossed=false;
                            require(downwell::SequenceTimeline::advance(expected,
                                {gem.motion.animation.speedBits()},4,crossed),"first gem animation");
                            require(gem.motion.animation.phaseBits()==expected.bits,
                                "combat-born currency advances once on the next tick");
                        }
                    }
                }
            }
            if(!search)require(currencyBirths&&currencyAdvances,"contact tape exercises currency birth and next animation");
            std::cout<<"Contact profile phase="<<phase<<" first_damage="<<firstDamage
                <<" damage_frames="<<damageFrames<<" health="<<game.health()<<" y="<<176+game.player().offsetY()
                <<" seed="<<seed<<std::endl;
            coverage.report();
            std::cout<<"Contact terrain burst frame="<<worstBirthTick<<" walls="<<worstBirths.walls
                <<" platforms="<<worstBirths.platforms<<" other="<<worstBirths.other<<std::endl;
            // Source-ordered enemy/currency/bullet updates change the combat
            // trajectory and subsequent pattern draws. This pins the corrected
            // workload; the historical frame-701 timings are not its baseline.
            if(!search)require(worstBirthTick==1689&&worstBirths.walls==127&&
                worstBirths.platforms==5&&worstBirths.other==0,
                "source-ordered contact benchmark retains its 132-terrain-birth burst");
            if(!search)require(firstDamage&&damageFrames,"profile input must reach real damage");
        }
#ifdef DOWNWELL_AUDIT_RANDOM
        require(downwell::GameMakerRandom::auditedDraws > 1000,
                "contact replay exercised the per-draw ring state oracle");
        std::cout << "RNG replay: " << downwell::GameMakerRandom::auditedDraws
                  << " consumed draws checked against all 16 oracle words\n";
#endif
        return 0;
    }
    if(argc>=4 && std::getenv("DOWNWELL_VERIFY_GENERATED_HANDOFF")){
        const auto bytes=readFile(argv[2]);
        const downwell::ObjectPack objects(bytes.data(),bytes.size());
        testGeneratedWorldHandoff(objects);
        testNumberedGeneration(argv[1],argv[2],argv[3]);
        std::cout << "Generated world handoff passed\n";
        return 0;
    }
    if (argc >= 4) testBuilderCheckpoints(argv[1], argv[2], argv[3]);
    if (argc >= 4 && (std::getenv("DOWNWELL_VERIFY_NATURAL_EXIT") || std::getenv("DOWNWELL_VERIFY_ROUTE_SWEEP"))) {
        testNaturalExit(argv[1], argv[2], argv[3]);
        return 0;
    }
    {
        AmigaSceneRuntime revisited;
        configureGarden(revisited);
        require(!revisited.enterResultsDestination(downwell::ResultsDestination::none),
                "no results destination leaves scene unchanged");
        for (int visit = 0; visit < 3; ++visit) {
            require(revisited.enterResultsDestination(downwell::ResultsDestination::styleSelect),
                    "results can reenter style selection");
            require(revisited.styleYOffset() == -128 && revisited.styleDitherY() == 80 &&
                    revisited.styleTileY() == 0 && revisited.styleCursor() == 0 &&
                    revisited.styleSmoothX() == 0 && !revisited.styleSelected() &&
                    revisited.stylePlayerDescent() == 0 && revisited.styleVerticalDitherY() == -320,
                    "style reentry resets all presentation and confirmation state");
            for (int frame = 0; frame < 150; ++frame) revisited.step({});
            downwell::Input confirm;
            confirm.fire = true;
            revisited.step(confirm);
            require(revisited.styleSelected(), "reentered default style accepts confirmation");
            for (int frame = 0; frame < 150; ++frame) revisited.step(confirm);
            require(revisited.scene() == AmigaScene::gameplay, "reentered style reaches gameplay");
            revisited.enterResultsDestination(downwell::ResultsDestination::styleSelect);
            for (int frame = 0; frame < 150; ++frame) revisited.step(confirm);
            require(!revisited.styleSelected(), "held confirmation is not a new press after room change");
            revisited.enterResultsDestination(downwell::ResultsDestination::surface);
            require(revisited.scene() == AmigaScene::menu && revisited.menuPlayerNapping() &&
                    revisited.menuPlayerVisible() && revisited.menuPlayerX() == 112 &&
                    revisited.menuPlayerY() == 512 && revisited.menuCameraX() == 112 &&
                    revisited.menuCameraY() == 512 && !revisited.menuEnterSequenceActive() &&
                    !revisited.menuTeleportActive() && revisited.menuTitleFrame() == 0,
                    "surface reentry resets garden state");
            downwell::Input walk;
            walk.right = true;
            for (int frame = 0; frame < 100; ++frame) revisited.step(walk);
            require(!revisited.menuPlayerNapping(), "reentered garden wakes and moves");
            require(revisited.enterResultsDestination(downwell::ResultsDestination::gameplay) &&
                    revisited.scene() == AmigaScene::gameplay && revisited.splashStage() == 0,
                    "retry bypasses publishers and style selection");
        }
    }
    {
        AmigaSceneRuntime fade;
        for (int stage = 2; stage <= 5; ++stage)
            pressFire(fade);
        for (int tick = 0; tick < 59; ++tick)
            fade.step(downwell::Input{});
        require(fade.splashStage() == 6 && fade.splashDitherFrame() == 0,
                "native splash reaches the opaque dither endpoint");
        fade.step(downwell::Input{});
        require(fade.splashDitherFrame() == 1,
                "native splash reverses the recovered dither sequence");
    }
    AmigaSceneRuntime runtime;
    configureGarden(runtime);
    require(runtime.scene() == AmigaScene::splash &&
            runtime.splashStage() == 1, "startup begins at splash stage one");
    for (int stage = 2; stage <= 6; ++stage) {
        require(!runtime.gardenWorld(), "no garden world before splash stage 6");
        pressFire(runtime);
        require(runtime.splashStage() == stage,
                "fire edge advances one splash stage");
    }
    // W1.33: stage 6 uncovers the HUD, so the garden's world exists then
    // and the menu keeps it, unstepped.
    const GameplayWorld* splashGarden = runtime.gardenWorld();
    require(splashGarden && splashGarden->health() == 4, "splash stage 6 makes the garden world for the HUD");
    pressFire(runtime);
    require(runtime.scene() == AmigaScene::menu && runtime.menuPlayerNapping(),
            "sixth advance enters the sleeping menu scene");
    require(runtime.gardenWorld() == splashGarden, "the menu keeps the splash's garden world");

    // W1.34: global.noControl holds until ditherFade's Animation End,
    // 30 Steps of alarm[0] and 12 frames at 0.2.
    downwell::Input right;
    right.right = true;
    for (int tick = 0; tick < 29; ++tick)
        runtime.step(downwell::Input{});
    runtime.step(right);
    require(runtime.menuPlayerNapping() && runtime.menuDitherFrame() == 0,
            "the garden ignores input while its dither fade runs");
    int fadeTicks = 30;
    while (runtime.menuDitherFrame() >= 0 && fadeTicks < 200) {
        runtime.step(downwell::Input{});
        ++fadeTicks;
    }
    require(fadeTicks >= 89 && fadeTicks <= 91,
            "the dither fade ends after its alarm and twelve frames");
    runtime.step(right);
    require(!runtime.menuPlayerNapping(),
            "the first enabled direction input wakes the player");
    for (int tick = 0; tick < 10; ++tick)
        runtime.step(right);
    require(runtime.menuPlayerX() == 123,
            "menu acceleration reaches the recovered ten-tick position");
    for (int tick = 0; tick < 150; ++tick)
        runtime.step(right);
    require(runtime.menuPlayerX() == 260 && runtime.menuPlayerY() == 512,
            "the well's rim stops a walking player");
    // W1.35: the title's rise puffs, then Alarm 0's burst of 20.
    unsigned titlePuffsPeak = 0, titlePuffSteps = 0;
    for (int tick = 0; tick < 600 && runtime.scene() == AmigaScene::menu; ++tick) {
        runtime.step(gardenRoute(runtime));
        if (const GameplayWorld* garden = runtime.gardenWorld()) {
            unsigned puffs = 0;
            const auto& fx = garden->compactEffects();
            for (unsigned i = 0; i < fx.movingCount(); ++i)
                puffs += fx.moving(i).effect.spriteId == 655 || fx.moving(i).effect.spriteId == 656;
            if (puffs) ++titlePuffSteps;
            if (puffs > titlePuffsPeak) titlePuffsPeak = puffs;
        }
    }
    require(titlePuffSteps > 30 && titlePuffsPeak >= 20,
            "the garden title emits its rise puffs and its burst");
    require(runtime.scene() == AmigaScene::styleSelect,
            "jumping into the well reaches style select");
    require(runtime.menuTeleportActive() && !runtime.menuPlayerVisible() &&
            runtime.menuTitleFrame() == 9,
            "well transition hides the player and completes the title");

    downwell::Input released;
    for (int tick = 0; tick < 120 && runtime.styleYOffset() != 0; ++tick)
        runtime.step(released);
    require(runtime.styleYOffset() == 0, "style-select entrance settles");
    pressFire(runtime);
    require(runtime.styleSelected(), "default style can be selected");
    for (int tick = 0; tick < 100 && runtime.scene() != AmigaScene::gameplay; ++tick)
        runtime.step(released);
    require(runtime.scene() == AmigaScene::gameplay,
            "style descent enters gameplay");
    if (argc >= 4) {
        testDecodedScene(argv[1], argv[2], argv[3]);
    }
    std::cout << "Native terrain identity peak="<<nativeTerrainPeak<<" digest="<<nativeTerrainDigest.value()<<'\n';
    std::cout << "Amiga scene runtime tests passed\n";
    return 0;
}

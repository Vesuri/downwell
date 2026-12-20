#include "HostGameplay.h"
#include "core/BuilderPatternPack.h"
#include "core/DamageNumberText.h"
#include "core/ObjectPack.h"
#include "core/PreparedRoomTerrain.h"
#include "core/Replay.h"
#include "core/RoomPack.h"
#include "platform/amiga/AmigaActorFrames.h"
#include "platform/amiga/AmigaGameplayDrawList.h"
#include "platform/amiga/AmigaGameplayGeneration.h"
#include "platform/amiga/AmigaPortRuntime.h"
#include "platform/amiga/AmigaRenderer.h"
#include "platform/amiga/AmigaTerrain.h"
#include "platform/amiga/AmigaTerrainPainter.h"
#include "../../../generated/downwell-area-titles.h"
#include "../../../generated/downwell-shop-speech.h"
#include <cstdio>
#include <fstream>
#include <iterator>

// The renderer's blitter paths stay disabled on the host.
int amigaBlitterDrawPlanarMasked(const UBYTE*,const UBYTE*,UWORD,UWORD,UWORD,UBYTE*,UWORD,
    UWORD,UWORD,UWORD,UWORD,UWORD,UWORD,int,UWORD){return 0;}
int amigaBlitterClearPlanar(UBYTE*,UWORD,UWORD){return 0;}
int amigaBlitterSolidRect(UBYTE*,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD){return 0;}

namespace {
constexpr int viewXBase = 160, viewYBase = 34; // DownwellAmiga.cpp: mainViewX, mainInitialViewY
bool readFile(const char* path, std::vector<std::uint8_t>& bytes) {
    std::ifstream in(path, std::ios::binary);
    bytes.assign(std::istreambuf_iterator<char>(in), {});
    if (bytes.empty()) std::fprintf(stderr, "missing %s (run make run)\n", path);
    return !bytes.empty();
}
}

// One run's world and its generation backend, as DownwellAmiga.cpp builds the
// world-one configuration. Rebuilt for every new run.
struct HostGameplay::Run {
    downwell::RoomPack rooms;
    downwell::ObjectPack objects;
    downwell::BuilderPatternPack patterns;
    downwell::PackedRoom room{};
    AmigaTerrainFragment fragments[amigaAreaOneTerrainFragmentCapacity];
    AmigaTerrainIndex index;
    AmigaAreaOneTerrainBuilder builder{fragments, amigaAreaOneTerrainFragmentCapacity};
    AmigaTerrainCollisionContext collision;
    AmigaTerrainTiles tiles;
    AmigaGameplayGeneration::TerrainLifetimes lifetimes;
    AmigaGameplayGeneration generation;
    GameplayWorld world;
    AmigaActorFrames frames;
    AmigaGameplayDrawList list;
    std::vector<UBYTE> game = std::vector<UBYTE>(downwellGameRingBytes);
    std::vector<UBYTE> hud = std::vector<UBYTE>(downwellLayerBytes);
    const std::vector<std::uint8_t>& art;
    unsigned level = 1;
    bool heart = false, clearing = false;

    Run(const std::vector<std::uint8_t>& roomBytes, const std::vector<std::uint8_t>& objectBytes,
        const std::vector<std::uint8_t>& patternBytes, const std::vector<std::uint8_t>& artBytes)
        : rooms(roomBytes.data(), roomBytes.size()), objects(objectBytes.data(), objectBytes.size()),
          patterns(patternBytes.data(), patternBytes.size()),
          collision{nullptr, nullptr, &patterns, nullptr, 0, nullptr},
          generation(builder, patterns, objects, index, tiles, &lifetimes),
          world(300, false, 1201 - 176, true, {}, {}, {}, nullptr, &rooms,
                GameplayWorld::PlayerBirthTiming::authoredRoom),
          art(artBytes) {}

    static bool generate(void* opaque, AmigaPortRuntime&, downwell::GameMakerRandom& random, int bottom) {
        return static_cast<Run*>(opaque)->generation.step(random, bottom);
    }
    // LiveSceneWorld::bind in AmigaSceneRuntimeTest, without its checks.
    bool bindRoom(bool continuing) {
        tiles.clear();
        collision.index = nullptr; collision.runtime = nullptr; collision.fragmentCount = 0;
        if (!amigaBuildTerrainIndex(collision, index)) return false;
        downwell::PreparedRoomTerrain prepared;
        if (!prepared.prepare(rooms, room)) return false;
        collision.index = &index;
        collision.runtime = &world;
        const int emptyBlock = 0;
        world.configureBreakables(&emptyBlock, &emptyBlock, 0);
        const bool loaded = continuing
            ? generation.loadRoomWithStartField(world, rooms, room, &prepared, nullptr,
                [](AmigaPortRuntime& w, AmigaAreaOneTerrainBuilder& b, const downwell::PackedRoomInstance& i, void*) {
                    return w.resetAreaOneBuilder(b, i.x, i.y);
                })
            : generation.loadRoomWithStartField(world, rooms, room, &prepared, nullptr,
                [](AmigaPortRuntime& w, AmigaAreaOneTerrainBuilder& b, const downwell::PackedRoomInstance&, void*) {
                    downwell::GameMakerRandom random;
                    b.resetInitialCheckpointBeforeEntrance(random);
                    w.configureEnemyRandom(random);
                    return true;
                });
        if (!loaded) return false;
        generation.dirtyFirst = 0; generation.dirtyEnd = AmigaGameplayGeneration::worldRows;
        generation.bind(world, true);
        world.configureGenerationStep(generate, this);
        world.configureLandingResolver(amigaResolveTerrainLanding, &collision);
        world.configureSolidResolver(amigaResolveTerrainSolid, &collision, amigaResolveTerrainSegment,
            amigaResolveTerrainPlayerMask, amigaResolveTerrainWallContacts, amigaResolveTerrainPlatformContact,
            amigaResolveTerrainCorners, amigaResolveTerrainSolidContact);
        world.configureSolidCells(amigaTerrainSolidCells(collision));
        return true;
    }
    bool start() {
        if (!rooms.valid() || !objects.valid() || !patterns.valid() || !rooms.findRoom(11, room)) return false;
        if (!world.effectsSucceeded() || !world.bindOwnedDitherAbove()) return false;
        world.configureCompactAreaTitles(downwell::area_titles::entries, downwell::area_titles::count, "english");
        if (!world.configureCompactShopSpeech(downwell::shop_speech::entries, downwell::shop_speech::count, "english"))
            return false;
        world.initializeEntryInput(false);
        if (!frames.prepare(art.data(), art.data() + art.size())) return false;
        return bindRoom(false);
    }
};

HostGameplay::HostGameplay() = default;
HostGameplay::~HostGameplay() = default;

bool HostGameplay::load() {
    return readFile("generated/downwell-rooms.dwrm", rooms_) &&
           readFile("generated/downwell-objects.dwob", objects_) &&
           readFile("generated/downwell-builder-patterns.dwbp", patterns_) &&
           readFile("generated/amiga-cavern.dwap", art_) && startRun();
}

bool HostGameplay::startRun() {
    run_.reset();
    std::unique_ptr<Run> run(new Run(rooms_, objects_, patterns_, art_));
    if (!run->start()) { std::fprintf(stderr, "the world did not start\n"); return false; }
    run_ = std::move(run);
    deadFrames_ = 0;
    return true;
}

bool HostGameplay::step(const downwell::Input& input) {
    auto& run = *run_;
    auto& world = run.world;
    const bool fireEdge = input.fire && !previous_.fire;
    const bool left = input.left && !previous_.left, right = input.right && !previous_.right;
    previous_ = input;
    if (run.clearing) {
        // The level-clear scene, without its pictures: fire confirms the
        // highlighted upgrade, left and right move the highlight.
        bool confirm = input.fire;
        if (!world.stepLevelClear(confirm, left, right, run.heart, [](auto, unsigned) {})) return false;
        if (!world.nextLevelRequested()) return true;
        if (run.level == 3) return startRun(); // World two is not in the world-one build.
        downwell::Input next; next.fire = true;
        if (!world.prepareNextLevel(next, 300) || !run.bindRoom(true)) return false;
        ++run.level; run.clearing = false;
        return true;
    }
    if (world.dead()) {
        // No results scene: after a second, fire starts a new run.
        if (++deadFrames_ > 60 && fireEdge) return startRun();
    }
    world.step(downwell::packReplayInput(input));
    world.soundRequests().clear();
    if (!world.effectsSucceeded()) return false;
    if (world.levelResultRequested() && !world.dead()) {
        if (!world.enterLevelClear(0, run.heart)) return false;
        run.clearing = true;
    }
    return true;
}

bool HostGameplay::render(std::uint32_t* pixels) {
    auto& run = *run_;
    auto& world = run.world;
    const UBYTE* pack = run.art.data();
    const UBYTE* end = pack + run.art.size();
    AmigaRenderer renderer;
    amigaRendererInit(&renderer, run.game.data(), run.hud.data());
    renderer.target = renderer.game;
    amigaRendererSetGameOrigin(&renderer, 0);
    amigaRendererClearGameRows(&renderer, 0, downwellDisplayHeight, 0);
    if (!run.clearing) {
        const int viewX = viewXBase + world.cameraOffsetX(), viewY = viewYBase + world.cameraOffsetY();
        if (!AmigaTerrainPainter::paint(&renderer, run.rooms, run.room, &run.index, run.tiles, nullptr, 0,
                &world, pack, end, viewX, viewY, downwellTerrainX, 0, downwellTerrainWidth, downwellDisplayHeight))
            return false;
        amigaRendererClearClipRect(&renderer);
        if (!run.list.collect(world, pack, end, viewX, viewY, !world.dead(), &run.frames)) return false;
        amigaRendererSetClipRect(&renderer, downwellPlayfieldX, 0, downwellPlayfieldWidth, downwellDisplayHeight);
        static const int dx[] = {1, -1, 0, 0, 0}, dy[] = {0, 0, 1, -1, 0};
        for (unsigned i = 0; i < run.list.count; ++i) {
            const GameplayBob& bob = run.list.actors[i];
            if (bob.sprite == gameplayRayMarker) continue;
            if (bob.sprite == gameplayBlackRectMarker || bob.sprite == gameplayWhiteRectMarker) {
                amigaRendererFillRect(&renderer, bob.x, bob.y, bob.frame, bob.flip,
                                      bob.sprite == gameplayBlackRectMarker ? 3 : 1);
            } else if (bob.sprite == gameplayGlyphMarker) {
                for (unsigned pass = 0; pass < 5; ++pass)
                    amigaRendererDrawAssetPen(&renderer, pack, end, bob.frame, 0, bob.x + dx[pass], bob.y + dy[pass], 0,
                                              pass == 4 ? unsigned(bob.flip) : 0u);
            } else if (bob.sprite == gameplayDamageTextMarker) {
                downwell::DamageNumberText label;
                label.formatInteger(bob.flip);
                label.draw(bob.x, bob.y, [&](unsigned glyph, int x, int y, unsigned pen) {
                    amigaRendererDrawAssetPen(&renderer, pack, end, glyph, 0, x, y, 0, pen);
                });
            } else {
                amigaRendererDrawAsset(&renderer, pack, end, bob.sprite, bob.frame, bob.x, bob.y, bob.flip);
            }
        }
        amigaRendererClearClipRect(&renderer);
        renderer.target = renderer.game; // The viewer shows one layer.
        // A plain HUD beside the well: health to the left, gems to the right.
        for (int h = 0; h < world.healthMaximum() && h < 16; ++h)
            amigaRendererFillRect(&renderer, 24 + h * 8, 16, 6, 10, h < world.health() ? 2 : 1);
        downwell::DamageNumberText gems;
        gems.formatInteger(std::int32_t(world.currency()));
        // formatInteger writes a leading minus (a damage number); skip it.
        for (unsigned i = 1; i < gems.length; ++i)
            amigaRendererDrawAssetPen(&renderer, pack, end, downwell::DamageNumberText::glyph(gems.text[i]), 0,
                                      300 + int(i) * 8, 20, 0, 1);
    }
    // Palette (DownwellAmiga.cpp): pen 0 and 3 black, 1 white, 2 red.
    static const std::uint32_t colours[4] = {0xff000000u, 0xffffffffu, 0xffff0000u, 0xff000000u};
    for (int y = 0; y < height; ++y) {
        const UBYTE* low = run.game.data() + y * downwellBytesPerPlaneLine;
        const UBYTE* high = low + downwellGameRingPlaneBytes;
        for (int x = 0; x < width; ++x) {
            const unsigned bit = 0x80u >> (x & 7);
            const unsigned pen = ((low[x >> 3] & bit) ? 1u : 0u) | ((high[x >> 3] & bit) ? 2u : 0u);
            pixels[y * width + x] = colours[pen];
        }
    }
    return true;
}

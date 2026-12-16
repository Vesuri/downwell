// C1.1: area two's live builder (scrLevelPat2 with the catacomb patterns)
// generates whole levels 2-1 to 2-3 from the installed DWBP v5 pack.
#include "core/AreaOneBuilder.h"
#include "core/CompactScenery.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <vector>

namespace {
using namespace downwell;
using Commands = std::vector<DeferredCreateInstance>;

void require(bool condition, const char* message) {
    if (!condition) { std::cerr << "FAILED: " << message << '\n'; std::exit(1); }
}
bool collect(void* context, const DeferredCreateInstance& command) {
    static_cast<Commands*>(context)->push_back(command);
    return true;
}
struct Level {
    Commands commands;
    unsigned patterns = 0, sideRooms = 0, shops = 0, shopPatterns = 0, steps = 0;
    unsigned rightPatterns = 0;
    std::uint32_t deferred = 0;
    std::uint64_t draws = 0;
    int lastY = 0;
};
Level generate(const BuilderPatternPack& pack, unsigned level, unsigned seed, bool member) {
    GameMakerRandom random(seed);
    AreaOneBuilder builder;
    AreaOneBuilder::Setup setup;
    setup.level = level; setup.member = member; setup.firstBoot = false; setup.area = 2;
    setup.style = seed % 4 == 2 ? 4 : 0;
    setup.hard = seed % 8 >= 4;
    builder.reset(240, 704, random, setup);
    require(builder.area() == 2, "builder keeps area two");
    Level out;
    while (!builder.endReached()) {
        require(++out.steps < 400, "level ends within 400 builder steps");
        AreaOneBuilderStep result;
        const auto first = out.commands.size();
        if (!builder.step(pack, random, collect, &out.commands, result)) {
            std::cerr << "level " << level << " seed " << seed << " step " << out.steps << '\n';
            require(false, "area-two builder step");
        }
        if (result.patternGenerated) {
            const auto family = unsigned(result.family);
            require(family >= unsigned(BuilderPatternFamily::areaTwoStart) &&
                    family <= unsigned(BuilderPatternFamily::areaTwoShop), "catacomb families only");
            ++out.patterns;
            if (result.sideRoom) {
                ++out.sideRooms;
                const auto begin = out.commands.begin() + first;
                const auto end = out.commands.end();
                const auto boundaryX = result.reversed ? -16 : 336;
                for (const int mask : {594, 595})
                    require(std::count_if(begin, end, [&](const auto& c) {
                        return c.sideRoomWallMask() == mask && c.x == boundaryX &&
                            c.integerImageIndex == 15;
                    }) == 1, "side room publishes one source wall at each end");
                require(std::count_if(begin, end, [](const auto& c) { return c.objectId == 62; }) == 1,
                        "side room publishes its camera locker");
                if (result.family == BuilderPatternFamily::areaTwoShop) {
                    const int signX[] = {288, 304, 304}, signY[] = {48, 80, 64};
                    const int counterY[] = {112, 112, 144};
                    const unsigned id = result.patternIndex;
                    require(!result.reversed && id < 3, "shop pattern faces right");
                    require(std::count_if(begin, end, [&](const auto& c) {
                        return c.objectId == 277 && c.x == 368 && c.y == result.patternY + counterY[id];
                    }) == 1, "shop pattern publishes its source counter");
                    require(std::count_if(begin, end, [&](const auto& c) {
                        return c.objectId == 285 && c.x == signX[id] && c.y == result.patternY + signY[id];
                    }) == 1, "shop pattern publishes its source sign");
                    require(!member || out.sideRooms == 1, "membership takes the first side room");
                    ++out.shops;
                    out.shopPatterns |= 1u << id;
                } else {
                    require(result.family == BuilderPatternFamily::areaTwoRight && result.patternIndex < 7,
                            "nonshop room uses partRight");
                    out.rightPatterns |= 1u << (result.patternIndex + (result.reversed ? 7 : 0));
                }
            }
        }
    }
    require(out.shops <= 1, "at most one shop per level");
    if (member || setup.style == 4) require(out.shops == 1, "guaranteed shop is generated");
    out.deferred = builder.deferredCreates();
    out.draws = random.drawCount();
    for (const auto& c : out.commands) if (c.y > out.lastY) out.lastY = c.y;
    return out;
}
}

int main(int argc, char** argv) {
    require(argc == 2, "usage: area-two-builder-test area-two-patterns.dwbp");
    std::ifstream file(argv[1], std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    const BuilderPatternPack pack(bytes.data(), bytes.size());
    require(pack.valid(), "area-two pack");
    // Create families the area-two builder publishes: terrain, boxes,
    // rewards and shared objects, torches (296) and bats (116, 111) since
    // C1.1; spike traps (102), catacombThings (297), cobwebs (299) and
    // chains (300) since C1.2; jumpy skulls (126) since C1.3; skeletons
    // (120) since C1.4. The rest are counted as deferred until their own items.
    const std::set<int> allowed{60, 62, 78, 82, 92, 93, 99, 102, 106, 109, 111, 116, 120, 126, 277, 285, 289, 293,
                                296, 297, 299, 300, 306, 376};
    std::set<int> seen;
    unsigned maxTraps = 0, maxDecor = 0, maxEnemies = 0, skulls = 0, sharedCells = 0, skeletons = 0;
    unsigned shopPatterns = 0, rightPatterns = 0;
    for (unsigned level = 1; level <= 3; ++level) {
        for (unsigned seed = 1; seed <= 40; ++seed) {
            const Level a = generate(pack, level, seed, seed & 1);
            const Level b = generate(pack, level, seed, seed & 1);
            shopPatterns |= a.shopPatterns;
            rightPatterns |= a.rightPatterns;
            require(a.commands.size() == b.commands.size() && a.draws == b.draws &&
                    a.deferred == b.deferred, "deterministic generation");
            // levelLength 13+level main patterns, a start and an end.
            require(a.patterns >= 13 + level + 2, "at least levelLength patterns");
            require(a.lastY > 704 + 16 * 10 * int(13 + level), "level reaches below its patterns");
            unsigned spawners=0;
            for (const auto& c : a.commands) {
                seen.insert(c.objectId);
                if(c.objectId==78){++spawners;require(c.x==140,"spawner is 100 pixels left of the builder");}
                if (!allowed.count(c.objectId)) {
                    std::cerr << "object " << c.objectId << " at " << c.x << ',' << c.y << '\n';
                    require(false, "only C1.1 families are created");
                }
                require(c.x >= (c.sideRoomWallMask() ? -16 : 0) && c.x <= 480,
                        "x inside the shaft and its side rooms");
                // catacombThings Create: irandom(4), one of five frames.
                if (c.objectId == 297) require(c.integerImageIndex <= 4, "catacombThings frame");
                // enmJumpySkull Create: move_snap(16, 16), choose(137..141),
                // xsp 0.5, alarm[1] = leapTimer 30.
                if (c.objectId == 126) {
                    ++skulls;
                    require(c.x % 16 == 0 && c.y % 16 == 0, "jumpy skull snapped to the grid");
                    require(c.motionState >= 137 && c.motionState <= 141, "jumpy skull sound");
                    require(c.integerVelocityX == 128 && c.alarms.get(1) == 30 && c.alarms.get(0) < 0,
                            "jumpy skull Create fields");
                }
                // enmSkeleton Create: move_snap(16, 16), grounded, no alarms.
                if (c.objectId == 120) {
                    ++skeletons;
                    require(c.x % 16 == 0 && c.y % 16 == 0, "skeleton snapped to the grid");
                    require(c.grounded && c.alarms.get(0) < 0 && c.alarms.get(1) < 0, "skeleton Create fields");
                }
            }
            require(spawners==1&&a.deferred==0,"each catacomb level creates one spawner and has no deferred cells");
            // 'd' births at x+8 then x-8: a pair whose snapped columns meet.
            for (std::size_t i = 1; i < a.commands.size(); ++i) {
                const auto& p = a.commands[i - 1];
                const auto& c = a.commands[i];
                if (p.objectId == 126 && c.objectId == 126 && p.x == c.x && p.y == c.y) ++sharedCells;
            }
            // Live records (CompactScenery capacities): traps from 160 above
            // the view to the builder's frontier, at most a 318-pixel view
            // bottom plus one whole pattern (under 336 pixels) below its top;
            // decor from 320 above. Count every 848- and 1008-pixel window.
            std::vector<int> trapY, decorY;
            for (const auto& c : a.commands) {
                if (c.objectId == 102) trapY.push_back(c.y);
                if (c.objectId == 297 || c.objectId == 299 || c.objectId == 300) decorY.push_back(c.y);
            }
            std::vector<int> enemyY;
            for (const auto& c : a.commands)
                if (c.objectId == 111 || c.objectId == 116 || c.objectId == 120 || c.objectId == 126) enemyY.push_back(c.y);
            const auto window = [](const std::vector<int>& ys, int span) {
                unsigned most = 0;
                for (std::size_t i = 0; i < ys.size(); ++i) {
                    unsigned n = 0;
                    for (int y : ys) n += y >= ys[i] && y < ys[i] + span;
                    if (n > most) most = n;
                }
                return most;
            };
            const unsigned traps = window(trapY, 160 + 318 + 336 + 34), decor = window(decorY, 320 + 318 + 336 + 34);
            if (traps > maxTraps) maxTraps = traps;
            if (decor > maxDecor) maxDecor = decor;
            // Enemies retire by scrOutofview like the traps: the same window.
            const unsigned enemies = window(enemyY, 160 + 318 + 336 + 34);
            if (enemies > maxEnemies) maxEnemies = enemies;
            if (seed == 1)
                std::cout << "2-" << level << " seed 1: " << a.patterns << " patterns, "
                          << a.sideRooms << " side rooms, " << a.commands.size() << " creates, "
                          << a.deferred << " deferred, " << a.draws << " draws, bottom " << a.lastY << '\n';
        }
    }
    require(seen.count(60) && seen.count(92) && seen.count(296), "walls, boxes and torches appear");
    require(seen.count(102) && seen.count(297) && seen.count(299) && seen.count(300),
            "spike traps, catacombThings, cobwebs and chains appear");
    require(seen.count(126) && sharedCells, "jumpy skulls appear, including a pair sharing its cell");
    require(seen.count(120), "skeletons appear");
    require(shopPatterns == 7, "all three catacomb shops are exercised");
    require(rightPatterns == 0x3fff, "each of the seven nonshop patterns is exercised in both facings");
    std::cout << "most live at once: " << maxTraps << " spike traps, " << maxDecor << " decor, "
              << maxEnemies << " enemies (" << skulls << " skulls, " << sharedCells << " paired in one cell, "
              << skeletons << " skeletons)\n";
    require(maxEnemies <= 64, "live area-two enemies fit GameplayWorld's 64 records");
    require(maxTraps <= CompactScenery::trapCapacity && maxDecor <= CompactScenery::decorCapacity,
            "live catacomb scenery fits CompactScenery");
    std::cout << "objects:";
    for (int id : seen) std::cout << ' ' << id;
    std::cout << '\n';
    std::cout << "area two builder: 120 levels generated\n";
}

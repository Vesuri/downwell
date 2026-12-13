// C1.1: area two's live builder (scrLevelPat2 with the catacomb patterns)
// generates whole levels 2-1 to 2-3 from the installed DWBP v5 pack.
#include "core/AreaOneBuilder.h"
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
    unsigned patterns = 0, sideRooms = 0, steps = 0;
    std::uint32_t deferred = 0;
    std::uint64_t draws = 0;
    int lastY = 0;
};
Level generate(const BuilderPatternPack& pack, unsigned level, unsigned seed, bool member) {
    GameMakerRandom random(seed);
    AreaOneBuilder builder;
    AreaOneBuilder::Setup setup;
    setup.level = level; setup.member = member; setup.firstBoot = false; setup.area = 2;
    builder.reset(240, 704, random, setup);
    require(builder.area() == 2, "builder keeps area two");
    Level out;
    while (!builder.endReached()) {
        require(++out.steps < 400, "level ends within 400 builder steps");
        AreaOneBuilderStep result;
        if (!builder.step(pack, random, collect, &out.commands, result)) {
            std::cerr << "level " << level << " seed " << seed << " step " << out.steps << '\n';
            require(false, "area-two builder step");
        }
        if (result.patternGenerated) {
            const auto family = unsigned(result.family);
            require(family >= unsigned(BuilderPatternFamily::areaTwoStart) &&
                    family <= unsigned(BuilderPatternFamily::areaTwoShop), "catacomb families only");
            ++out.patterns;
            if (result.sideRoom) ++out.sideRooms;
        }
    }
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
    // Create families the area-two builder publishes in C1.1: terrain, boxes,
    // rewards and shared objects, torches (296) and bats (116, 111). The
    // rest are counted as deferred until their own items.
    const std::set<int> allowed{60, 62, 82, 92, 93, 99, 106, 109, 111, 116, 277, 285, 289, 293, 296, 306, 376};
    std::set<int> seen;
    for (unsigned level = 1; level <= 3; ++level) {
        for (unsigned seed = 1; seed <= 40; ++seed) {
            const Level a = generate(pack, level, seed, seed & 1);
            const Level b = generate(pack, level, seed, seed & 1);
            require(a.commands.size() == b.commands.size() && a.draws == b.draws &&
                    a.deferred == b.deferred, "deterministic generation");
            // levelLength 13+level main patterns, a start and an end.
            require(a.patterns >= 13 + level + 2, "at least levelLength patterns");
            require(a.lastY > 704 + 16 * 10 * int(13 + level), "level reaches below its patterns");
            for (const auto& c : a.commands) {
                seen.insert(c.objectId);
                if (!allowed.count(c.objectId)) {
                    std::cerr << "object " << c.objectId << " at " << c.x << ',' << c.y << '\n';
                    require(false, "only C1.1 families are created");
                }
                require(c.x >= 0 && c.x <= 480, "x inside the shaft and its side rooms");
            }
            if (seed == 1)
                std::cout << "2-" << level << " seed 1: " << a.patterns << " patterns, "
                          << a.sideRooms << " side rooms, " << a.commands.size() << " creates, "
                          << a.deferred << " deferred, " << a.draws << " draws, bottom " << a.lastY << '\n';
        }
    }
    require(seen.count(60) && seen.count(92) && seen.count(296), "walls, boxes and torches appear");
    std::cout << "objects:";
    for (int id : seen) std::cout << ' ' << id;
    std::cout << '\n';
    std::cout << "area two builder: 120 levels generated\n";
}

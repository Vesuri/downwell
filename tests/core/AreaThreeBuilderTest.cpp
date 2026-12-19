#include "core/AreaOneBuilder.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

namespace {
using namespace downwell;
using Family = BuilderPatternFamily;

void require(bool condition, const char* message) {
    if (!condition) { std::cerr << message << '\n'; std::exit(1); }
}

struct Births {
    unsigned walls = 0, boxes = 0, exits = 0, rooms = 0, shops = 0, surfaces = 0;
    unsigned corals = 0, clams = 0, bubbles = 0, spawners = 0;
    int firstMainY = 0;
    std::vector<DeferredCreateInstance> roomObjects;
    static bool record(void* context, const DeferredCreateInstance& command) {
        auto& self = *static_cast<Births*>(context);
        switch (command.objectId) {
        case 60:
            if(command.sideRoomWallMask())self.roomObjects.push_back(command);
            break;
        case 62: case 82: case 109: case 277: case 285: case 293: case 376:
            self.roomObjects.push_back(command); break;
        }
        switch (command.objectId) {
        case 60: ++self.walls; break;
        case 78:
            require(++self.spawners == 1 && command.x == 140 && command.y == self.firstMainY,
                    "Aquifer spawner begins with the first ordinary pattern");
            break;
        case 62: ++self.rooms; break;
        case 92:
            require(command.integerImageIndex == 16 || command.integerImageIndex == 17,
                    "Aquifer box gem chance was overridden");
            ++self.boxes;
            break;
        case 95:
            require(command.x==160,"WaterLine is centred at the source's fixed x");
            ++self.surfaces;
            break;
        case 277: ++self.shops; break;
        case 306: ++self.exits; break;
        case 288:
            require(command.auxiliaryState>=0&&command.auxiliaryState<4,"clam's Create tank type");
            ++self.clams; break;
        case 298:
            require(command.integerImageIndex>=0&&command.integerImageIndex<5,"coral's Create frame");
            ++self.corals; break;
        case 381: ++self.bubbles; break;
        case 82: case 93: case 109: case 285: case 293: case 376: break;
        default: require(false, "unexpected Aquifer birth"); break;
        }
        return true;
    }
};

void sameWell(const GameMakerRandom& a, const GameMakerRandom& b) {
    require(a.drawCount() == b.drawCount() && a.stateIndex() == b.stateIndex(), "WELL cursor");
    for (unsigned i = 0; i < 16; ++i)
        require(a.stateWord(i) == b.stateWord(i), "WELL state word");
}

// For the opening and first main selection there are no side-room
// decisions (the caller excludes Pug membership). Replay these VM draws
// without using the production string dispatcher or Create helpers.
void checkOpeningDraws(GameMakerRandom reference, const GameMakerRandom& actual,
                      const BuilderPatternPack& pack, const AreaOneBuilderStep& step, bool hard) {
    const unsigned maximum = step.family == Family::areaThreeSplash ? 0 :
                             step.family == Family::areaThreeStart ? 3 : 14;
    require(reference.irandom(maximum) == step.patternIndex, "opening pattern RNG");
    require(bool(reference.nextU32() & 1u) == step.reversed, "opening mirror RNG");
    PackedBuilderPattern pattern;
    require(pack.findPattern(step.family, step.patternIndex, pattern), "opening pattern lookup");
    for (unsigned y = 0; y < pattern.rowCount; ++y) {
        const std::uint8_t* row = nullptr;
        std::uint32_t width = 0;
        require(pack.rowData(pattern, y, row, width), "opening pattern row");
        for (unsigned x = 0; x < width; ++x) {
            const char symbol = char(row[x]);
            if (symbol == '3' && (reference.nextU32() & 1u) == 0) continue;
            switch (symbol) {
            case 'B': case '3':
                reference.nextU32(); // Break sound.
                reference.nextU32(); // Frame.
                reference.irandom(50); // Gem chance is drawn and overwritten.
                break;
            case 'A': reference.irandom(4); break;
            case 'T':
                if (!hard) {
                    reference.nextU32(); // choose(Clam).
                    reference.irandom(3); // Child's tank type.
                }
                break;
            case '`':
                for (unsigned bubble = 0; bubble < 4; ++bubble)
                    for (unsigned draw = 0; draw < 7; ++draw) reference.nextU32();
                break;
            default: break; // G has no effect.
            }
        }
    }
    sameWell(reference, actual);
}

void checkSideRoom(const BuilderPatternPack& pack, const PackedBuilderPattern& pattern,
                   const AreaOneBuilderStep& step, const Births& births) {
    unsigned next = 0;
    for (unsigned row = 0; row < pattern.rowCount; ++row) {
        const std::uint8_t* cells;
        std::uint32_t width;
        require(pack.rowData(pattern, row, cells, width), "Aquifer side-room row");
        for (unsigned column = 0; column < width; ++column) {
            const bool reward = cells[column] == '@';
            int x = step.reversed ? 320 - 16 * int(column + 1)
                                  : 160 + 16 * int(column + 1);
            int wallMask = 0;
            int object;
            switch (cells[column]) {
            case '{': case '}':
                object = 60;
                wallMask = cells[column] == '{' ? 594 : 595;
                x = step.reversed ? -16 : 336;
                break;
            case '_': object = 62; break;
            case 'O': object = 82; break;
            case '$': object = 277; break;
            case '\\': object = 285; break;
            case 'v': object = 376; break;
            case '@': object = 293; break;
            default: continue;
            }
            require(next < births.roomObjects.size(), "Aquifer side-room placement missing");
            const auto& actual = births.roomObjects[next++];
            require((actual.objectId == object || (reward && actual.objectId == 109)) &&
                    actual.x == x && actual.y == step.patternY + 16 * int(row) &&
                    actual.sideRoomWallMask() == wallMask,
                    "Aquifer side-room object ID or mirrored coordinate");
        }
    }
    require(next == births.roomObjects.size(), "Unexpected Aquifer side-room object");
}

void level(const BuilderPatternPack& pack, unsigned number, bool hard, unsigned seed,
           unsigned& shopLayouts, unsigned (&rightLayouts)[2]) {
    GameMakerRandom random(seed), setupReference(seed);
    AreaOneBuilder builder;
    AreaOneBuilder::Setup setup;
    setup.area = 3; setup.level = number; setup.hard = hard;
    setup.member = seed % 3 == 0; setup.style = seed % 5;
    builder.reset(240, 704, random, setup);
    const int last = (hard ? 4 : 5) + int(number);
    require(builder.area() == 3, "Aquifer builder area");
    require(builder.generationCount() == (number == 1 ? -10 : -1), "Aquifer generation start");
    require(builder.rightRoomCount() == (setup.member ? 3 : 2), "Aquifer room count");

    // scrLevelPat4 chooses the right-room singleton and the overwritten
    // left-room count before scrBuilderCreation places any rooms.
    setupReference.nextU32();
    setupReference.nextU32();
    for (unsigned i = 0; i < builder.rightRoomCount(); ++i) {
        unsigned rejected = 0;
        while (true) {
            int placement = 3 + int(setupReference.irandom(unsigned(last - 4)));
            if (i == 0 && setup.member) placement = 0;
            bool free = true;
            for (unsigned j = 0; j < i; ++j)
                free &= std::abs(placement - builder.rightRoom(j)) > 2;
            if (free || ++rejected == 101) {
                require(builder.rightRoom(i) == (free ? placement : 9999), "Aquifer side-room placement");
                break;
            }
        }
    }
    sameWell(random, setupReference);

    Births births;
    unsigned steps = 0, starts = 0, fillers = 0, expectedFillers = 0;
    int previousMain = -1;
    while (!builder.endReached()) {
        require(++steps <= 40, "bounded Aquifer generation");
        const int count = builder.generationCount();
        const unsigned rows = builder.rowsGenerated();
        const GameMakerRandom previousRandom(random);
        if(count==0&&!births.spawners)births.firstMainY=704+int(rows)*16;
        AreaOneBuilderStep step;
        births.roomObjects.clear();
        require(builder.step(pack, random, Births::record, &births, step), "Aquifer builder step");
        require(builder.rowsGenerated() == rows + step.advancedRows, "Aquifer row publication");
        if (!step.patternGenerated) {
            require(number == 1 && count < -1 && step.advancedRows == 1, "Aquifer opening filler");
            continue;
        }
        require(step.patternY == 704 + int(rows) * 16, "Aquifer pattern height");
        PackedBuilderPattern pattern;
        require(pack.findPattern(step.family, step.patternIndex, pattern), "Aquifer pattern ID");
        // Start scripts include a final CR/LF/tab after the last row.
        // Main, filler, side and end scripts end on a cell.
        const bool start = step.family == Family::areaThreeStart || step.family == Family::areaThreeSplash;
        require(step.advancedRows == pattern.rowCount - unsigned(!start) + (step.appendPillars ? 5u : 0u),
                "Aquifer literal extent and pillars");

        if (start || (count == 0 && !setup.member))
            checkOpeningDraws(previousRandom, random, pack, step, hard);
        if (start) {
            require(++starts == 1 && count == -1 && !step.appendPillars, "Aquifer opening pattern");
            require((step.family == Family::areaThreeSplash) == (number == 1), "3-1 uses splash start");
            if (number == 1) require(step.patternIndex == 0, "splash is a singleton");
        } else if (step.family == Family::areaThreeMain) {
            require(expectedFillers == 0 && previousMain != step.patternIndex, "Aquifer main cadence and repeat");
            require(builder.generationCount() == count + 1, "main advances generation count");
            previousMain = step.patternIndex;
            expectedFillers = hard ? 2 : 1;
        } else if (step.family == Family::areaThreeFiller) {
            require(expectedFillers > 0 && builder.generationCount() == count, "Aquifer filler cadence");
            --expectedFillers; ++fillers;
        } else if (step.family == Family::areaThreeShop) {
            require(step.sideRoom && !step.reversed, "Aquifer shop orientation");
            shopLayouts |= 1u << step.patternIndex;
        } else if (step.family == Family::areaThreeRight) {
            require(step.sideRoom, "Aquifer right-room placement");
            rightLayouts[step.reversed] |= 1u << step.patternIndex;
        } else {
            require(step.family == Family::areaThreeEnd && count == last + 1, "Aquifer end pattern");
        }
        if (step.sideRoom) checkSideRoom(pack, pattern, step, births);
    }
    require(starts == 1 && births.walls && births.boxes && births.exits == 1 && fillers,
            "complete Aquifer layout");
    require(births.rooms == builder.rightRoomsMade() && births.shops <= 1, "Aquifer side-room births");
    require(births.surfaces == unsigned(number==1),"only the splash pattern contains a WaterLine birth");
    require(births.spawners == 1 && builder.spawnerMade(), "one Aquifer spawner");
    require(births.corals && births.bubbles && births.bubbles % 4 == 0,"coral and groups of four microbubbles");
    require(hard?births.clams==0:births.clams>0,"hard T consumes no Clam birth");
}
}

int main(int argc, char** argv) {
    require(argc == 2, "usage: area-three-builder-test aquifer-patterns.dwbp");
    std::ifstream stream(argv[1], std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(stream), {}};
    const downwell::BuilderPatternPack pack(bytes.data(), bytes.size());
    require(pack.valid(), "Aquifer pattern pack");
    unsigned shops = 0, right[2]{};
    for (bool hard : {false, true})
        for (unsigned n = 1; n <= 3; ++n)
            for (unsigned seed = 1; seed <= 40; ++seed) level(pack, n, hard, seed, shops, right);
    require(shops == 3 && right[0] == 127 && right[1] == 127,
            "Aquifer fixtures cover both shops and every reward layout in both orientations");
    std::cout << "Aquifer builder: 240 normal and hard levels generated\n";
}

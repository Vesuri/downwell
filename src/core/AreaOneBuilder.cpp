#include "AreaOneBuilder.h"
#include "AquiferScenery.h"
#include "core/GunTable.h"
#include "BuilderRewardChoice.h"
#include "CavernEnemyChoice.h"
#include "EnemyCreateProfile.h"
#include "Profile.h"
#include "BuilderStringTraversal.h"
#include "CatacombBuilderDispatch.h"

namespace downwell {

void AreaOneBuilder::reset(int x, int y, GameMakerRandom& random) {
    reset(x, y, random, Setup{});
}

void AreaOneBuilder::reset(int x, int y, GameMakerRandom& random, const Setup& setup) {
    *this = AreaOneBuilder{};
    area_ = setup.area >= 1 && setup.area <= 3 ? setup.area : 1;
    x_ = x;
    y_ = y;
    generationCount_ = area_ == 1 && setup.level == 1 && setup.firstBoot ? -30 : -10;
    rowsGenerated_ = 0;
    rightRooms_[0] = rightRooms_[1] = -1;
    startPattern_ = -1;
    startReversed_ = false;
    startRowsGenerated_ = 0;
    lastMainPattern_ = -1;
    lastPatternReversed_ = false;
    mainPatternsGenerated_ = 0;
    spawnerMade_ = false;
    lastRightPattern_ = -1;
    sideRoomsGenerated_ = 0;
    lastShopPattern_ = -1;
    shopsGenerated_ = 0;
    rightRoomsMade_ = 0;
    shopMade_ = area_ == 1 && setup.level == 1 && setup.style != 4;
    // scrLevelPat1, scrLevelPat2 and scrLevelPat4.
    if (area_ == 3) {
        aquiferSplash_ = setup.level == 1;
        generationCount_ = aquiferSplash_ ? -10 : -1;
        levelLength_ = (setup.hard ? 4 : 5) + setup.level;
    } else {
        levelLength_ = (area_ == 1 ? 15 : 13) + setup.level;
    }
    style_ = setup.style;
    member_ = setup.member;
    hard_ = setup.hard;
    endReached_ = false;
    endPattern_ = -1;
    chunkOrCrate_ = 0;
    specialObjectsGenerated_ = 0;

    if (area_ == 1) {
        rightRoomCount_ = random.chooseIndexSmall(3) == 2 ? 3 : 2;
        if (shopMade_) rightRoomCount_ = 2;
    } else if (area_ == 3) {
        // Both choices consume a WELL word, including choose(2). Common
        // builder setup overwrites leftRoomAmt with zero.
        random.chooseIndexSmall(1);
        rightRoomCount_ = 2;
        random.chooseIndexSmall(4);
    } else {
        // scrLevelPat2's choose(2, 2) still draws; level 3 overrides it.
        random.chooseIndexSmall(2);
        rightRoomCount_ = setup.level == 3 ? 3 : 2;
    }
    if (member_) ++rightRoomCount_;
    for (unsigned i = 0; i < rightRoomCount_; ++i) {
        unsigned rejected = 0;
        for (;;) {
            rightRooms_[i] = 3 + static_cast<int>(random.irandomSmall(levelLength_ - 4));
            if (!i) { if (member_) rightRooms_[i] = 0; break; }
            bool conflict = false;
            for (unsigned j = 0; j < i; ++j)
                if (rightRooms_[i] - rightRooms_[j] <= 2 && rightRooms_[j] - rightRooms_[i] <= 2)
                    conflict = true;
            if (!conflict) break;
            if (++rejected > 100) { rightRooms_[i] = 9999; break; }
        }
    }
}

void AreaOneBuilder::restoreInitialCheckpoint(
    int x, int y, int generationCount,
    int firstRightRoom, int secondRightRoom) {
    *this = AreaOneBuilder{};
    x_ = x;
    y_ = y;
    generationCount_ = generationCount;
    rightRooms_[0] = firstRightRoom;
    rightRooms_[1] = secondRightRoom;
}

namespace {
// subparentEnemy Create's move_snap(16, 16): the nearest multiple of 16,
// halves to even (the runner's fistp).
int snapToCell(int value) {
    int grid = value >= 0 ? value / 16 : -((-value + 15) / 16);
    const int rest = value - grid * 16;
    if (rest > 8 || (rest == 8 && (grid & 1))) ++grid;
    return grid * 16;
}
}

bool AreaOneBuilder::emitObject(std::int32_t objectId, int x, int y,
                                GameMakerRandom& random,
                                EmitFunction emit, void* context) {
    DW_GENERATION_SCOPE(profileBuilderCommand);
    if(objectId==92&&breakableEmitter_){
        auto created=GeneratedBreakableCreate::evaluate(random, area_ != 3);
        // objBox_n Create: choose(171..174) in area 1, choose(175..178) in area 2.
        if(area_==2)created.sound+=4;
        return breakableEmitter_(breakableContext_,x,y,created);
    }
    DW_GENERATION_PHASE(profileBuilderInitialize);
    DeferredCreateInstance command{objectId, x, y};
    DW_GENERATION_PHASE(profileBuilderCommand);
    switch (objectId) {
    case 92: {
        const unsigned breakSound=(area_==2?175:171)+random.chooseIndexSmall(4);
        unsigned haveGem=0;
        command.imageSpeed = 0.0F;
        command.integerImageIndex = 16 + random.chooseIndexSmall(2);
#ifndef DOWNWELL_FREESTANDING
        command.imageIndex = static_cast<float>(command.integerImageIndex);
#endif
        if (random.irandomSmall(50) < 1 && area_ != 3) {
            random.chooseIndexSmall(2);
            haveGem=2;
            command.integerImageIndex = 22;
            command.imageIndex = 22.0F;
        }
        command.setBoxCreate(breakSound,haveGem);
    }
    break;
    case 111: {
        command.imageSpeed = enemyCreateProfile(111).animationRate / 20.0F;
        command.velocityX = 0.5F;
        command.integerVelocityX = 128;
        command.motionInitialized = true;
        command.grounded = true;
    }
    break;
    case 112: {
        command.imageSpeed = enemyCreateProfile(112).animationRate / 20.0F;
        command.velocityX = 0.25F;
        command.integerVelocityX = 64;
        command.auxiliaryState = random.chooseIndexSmall(2) == 0 ? 1 : -1;
        command.motionInitialized = true;
        command.grounded = true;
        command.alarms.set(1, 60 + static_cast<int>(random.irandomSmall(60)));
    }
    break;
    case 113: {
        command.imageSpeed = enemyCreateProfile(113).animationRate / 20.0F;
        command.motionInitialized = true;
        command.alarms.set(1,
            60 + static_cast<int>(random.randomIntegerSmall(60)));
    }
    break;
    case 116: {
        command.imageSpeed = enemyCreateProfile(116).animationRate / 20.0F;
        random.nextU32();
        command.integerDirection = random.irandomSmall(359);
#ifndef DOWNWELL_FREESTANDING
        command.direction = static_cast<float>(command.integerDirection);
#endif
        command.moveSpeed = 1.25F;
        command.integerMoveSpeed = 320;
        command.motionInitialized = true;
        command.active = false;
    }
    break;
    case 117: {
        command.imageSpeed = enemyCreateProfile(117).animationRate / 20.0F;
        command.integerVelocityY = random.chooseIndexSmall(2) == 0 ? 26 : -26;
        command.velocityY = command.integerVelocityY > 0 ? 0.1F : -0.1F;
        command.motionInitialized = true;
        command.alarms.set(1, 60);
    }
    break;
    case 119: {
        command.imageSpeed = enemyCreateProfile(119).animationRate / 20.0F;
        command.motionState = random.chooseIndexSmall(2) == 0 ? 1 : -1;
        command.moveSpeed = 1.0F;
        command.integerMoveSpeed = 256;
        command.motionInitialized = true;
        command.alarms.set(0, 2);
    }
    break;
    case 120: {
        // enmSkeleton (C1.4): move_snap(16, 16) as below; its Create draws
        // nothing. active = 1 and grounded = 1; imgSp 0 until its first Step.
        command.x = snapToCell(command.x);
        command.y = snapToCell(command.y);
        command.imageSpeed = 0.0F;
        command.motionInitialized = true;
        command.grounded = true;
    }
    break;
    case 126: {
        // enmJumpySkull (C1.3). subparentEnemy Create's move_snap(16, 16)
        // rounds halves to even: 'd' births at x+8 and x-8 land on the
        // even 16-pixel column of each pair, so both can share a cell.
        command.x = snapToCell(command.x);
        command.y = snapToCell(command.y);
        command.imageSpeed = 0.175F;
        command.motionState = 137 + static_cast<int>(random.chooseIndexSmall(5)); // jumpySound
        command.integerVelocityX = 128; // xsp 0.5
        command.velocityX = 0.5F;
        command.motionInitialized = true;
        command.alarms.set(1, 30); // leapTimer
    }
    break;
    case 289: {
        command.imageSpeed = 0.0F;
        command.integerScaleX = random.chooseIndexSmall(2) == 0 ? 1 : -1;
        command.scaleX = command.integerScaleX < 0 ? -1.0F : 1.0F;
        command.integerImageIndex = random.irandomSmall(15);
#ifndef DOWNWELL_FREESTANDING
        command.imageIndex = static_cast<float>(command.integerImageIndex);
#endif
        if (random.randomIntegerSmall(300) == 0) {
            command.integerImageIndex = 16;
            command.imageIndex = 16.0F;
        }
    }
    break;
    case 82:
        command.setTimeFieldRadiusWord(random.nextU32());
        break;
    case 297: case 298:
        // catacombThings and coralSpike each choose one of five frames.
        command.imageSpeed = 0.0F;
        command.integerImageIndex = random.irandomSmall(4);
#ifndef DOWNWELL_FREESTANDING
        command.imageIndex = static_cast<float>(command.integerImageIndex);
#endif
        break;
    case 288:
        command.auxiliaryState=random.irandomSmall(3); // Clam's tankType.
        break;
    case 293: {
        command.imageSpeed = 0.0F;
        command.alarms.set(1, 30 + static_cast<int>(random.irandomSmall(30)));
        command.alarms.set(2, 180 + static_cast<int>(random.irandomSmall(180)));
    }
    break;
    case 109: {
        command.imageSpeed = 0.0F;
        command.alarms.set(0, 10);
        command.alarms.set(3, 10);
        // GunModule Create: moduleType = choose(0,1), overwritten at low
        // health by choose(0,1,1,1,1,1,1). moduleNum = irandom(bulletMaxNum)
        // until it differs from the player's current gun (global.pGunType).
        std::uint32_t type = random.chooseIndexSmall(2);
        if (playerHealth_ <= 2) type = random.chooseIndexSmall(7) ? 1u : 0u;
        std::uint32_t module;
        do module = random.irandomSmall(gunMaximumNumber);
        while (static_cast<int>(module) == playerGun_);
        command.setGunModule(type, module);
    }
    break;
    default: break;
    }
    return emit != nullptr && emit(context, command);
}

bool AreaOneBuilder::emitPattern(
    const BuilderPatternPack& patterns, const PackedBuilderPattern& pattern,
    bool reversed, bool appendPillars, GameMakerRandom& random,
    EmitFunction emit, void* context, std::uint32_t& advancedRows) {
    if(preparedTerrainEmitter_ && area_==1 && levelLength_>=16 && levelLength_<=18)
        return emitPreparedPattern(patterns,pattern,reversed,appendPillars,random,emit,context,advancedRows);
    return terrainRunsEnabled_?
        emitPatternMode<true>(patterns,pattern,reversed,appendPillars,random,emit,context,advancedRows):
        emitPatternMode<false>(patterns,pattern,reversed,appendPillars,random,emit,context,advancedRows);
}

bool AreaOneBuilder::emitPreparedPattern(const BuilderPatternPack& patterns,
    const PackedBuilderPattern& pattern,bool reversed,bool appendPillars,
    GameMakerRandom& random,EmitFunction emit,void* context,std::uint32_t& advancedRows){
    DeferredCreateInstance terrainCommand{60,0,0};
    auto row=[&](const std::uint8_t* p,int rowY){
        if(!p)return false;
        while(*p!=255){
            if(*p){
                if(!emitEventCell(char(p[0]),(int(p[1])-32)*16,rowY,reversed,
                                  random,emit,context,terrainCommand))return false;
                p+=2;
            }else{
                const PreparedTerrain batch(p,rowY,random,specialObjectsGenerated_);
                if(!preparedTerrainEmitter_(preparedTerrainContext_?preparedTerrainContext_:context,batch,emit)||!batch.completed())return false;
                p=batch.end();
            }
        }
        return true;
    };
    for(unsigned i=0;i<pattern.rowCount;++i){
        if(!row(patterns.preparedRow(pattern,i,reversed),y_))return false;
        if(i+1<pattern.rowCount&&!advanceRow())return false;
    }
    advancedRows=pattern.rowCount-1;
    if(appendPillars)for(unsigned i=0;i<3;++i){
        if(!row(patterns.preparedPillars(reversed),y_))return false;
        if(!advanceRow())return false;
        ++advancedRows;
    }
    return true;
}

bool AreaOneBuilder::emitEventCell(char symbol,int buildX,int rowY,bool reversed,
    GameMakerRandom& random,EmitFunction emit,void* context,DeferredCreateInstance& terrainCommand){
    auto emitCell=[&](int object,int x){
        if(object!=60 && object!=93)return emitObject(object,x,rowY,random,emit,context);
        terrainCommand.objectId=object;terrainCommand.x=x;terrainCommand.y=rowY;
        return emit && emit(context,terrainCommand);
    };
    if((symbol=='I'||symbol=='J')&&!emitObject(296,buildX,rowY,random,emit,context))return false;
    if(symbol=='^'&&random.chooseIndexSmall(5)!=0&&
       !emitObject(289,buildX,rowY,random,emit,context))return false;
    const int enemyId=cavernEnemyChoice(symbol,levelLength_-15,random,hard_);
    if(enemyId>=0&&!emitObject(enemyId,buildX,rowY,random,emit,context))return false;
    int objectId=-1;
    switch(symbol){
    case '1':case '|':objectId=60;break;
    case '2':if(random.chooseIndexSmall(2)!=0)objectId=60;break;
    case '-':objectId=93;break;
    case 'B':objectId=92;break;
    case '3':if(random.chooseIndexSmall(2)!=0)objectId=92;break;
    case 'v':objectId=376;break;
    case 'O':objectId=82;break;
    case '_':objectId=62;break;
    case '$':objectId=277;break;
    case '\\':objectId=285;break;
    case '=':objectId=306;break;
    case '@':chunkOrCrate_=builderRewardChoice(chunkOrCrate_,playerHealth_,style_,random);objectId=chunkOrCrate_;break;
    case '{':case '}':
        if(!emitCell(60,reversed?16:464))return false;
        ++specialObjectsGenerated_;break;
    default:break;
    }
    if(objectId>=0&&!emitCell(objectId,buildX))return false;
    if(symbol=='I'||symbol=='J'||symbol=='v'||symbol=='O'||symbol=='_'||symbol=='$'||symbol=='\\'||symbol=='@')
        ++specialObjectsGenerated_;
    return true;
}

namespace {
// A cell whose only effect is builderCavern's enemy-cutoff draw: no enemy,
// random choice, object or terrain symbol.
bool plainCavernCell(char symbol) {
    switch (symbol) {
    case 'a': case 'b': case 'c': case 'd': case 'e': case 't': case '%':
    case 'I': case 'J': case '^': case '1': case '|': case '2': case '-':
    case 'B': case '3': case 'v': case 'O': case '_': case '$': case '\\':
    case '=': case '@': case '{': case '}':
        return false;
    default:
        return true;
    }
}
}

template<bool Runs> bool AreaOneBuilder::emitPatternMode(
    const BuilderPatternPack& patterns, const PackedBuilderPattern& pattern,
    bool reversed, bool appendPillars, GameMakerRandom& random,
    EmitFunction emit, void* context, std::uint32_t& advancedRows) {
    // Plain wall/platform Create commands have identical defaults and no
    // local RNG effects. Initialize their actor-sized payload once per pattern,
    // retaining synchronous callbacks and the exact emitted field values.
    // Local storage also keeps nested builder calls independent.
    DeferredCreateInstance terrainCommand{60, 0, 0};
    auto emitCell = [&](std::int32_t object, int x, int y) {
        if (object != 60 && object != 93)
            return emitObject(object, x, y, random, emit, context);
        terrainCommand.objectId = object;
        terrainCommand.x = x;
        terrainCommand.y = y;
        return emit != nullptr && emit(context, terrainCommand);
    };
    for (std::uint16_t row = 0; row < pattern.rowCount; ++row) {
        const int rowY = y_;
        std::uint32_t width = 0;
        const std::uint8_t* cells = nullptr;
        if (!patterns.rowData(pattern, row, cells, width))
            return false;
        for (std::uint16_t column = 0; column < width; ++column) {
            const char symbol = static_cast<char>(cells[column]);
            if constexpr(Runs)if(levelLength_>=16&&levelLength_<=18&&
                (symbol=='1'||symbol=='|'||symbol=='-')){
                const int object=symbol=='-'?93:60;
                unsigned end=column+1;
                while(end<width&&(object==93?cells[end]=='-':(cells[end]=='1'||cells[end]=='|')))++end;
                if(end-column>1){
                    terrainCommand.objectId=object;
                    const TerrainRun run(random,terrainCommand,
                        reversed?320-int(column+1)*16:160+int(column+1)*16,
                        rowY,reversed?-16:16,end-column);
                    if(!(terrainRunEmitter_?terrainRunEmitter_(context,run,emit):run.execute(emit,context))||
                        !run.completed())return false;
                    column=std::uint16_t(end-1);continue;
                }
            }
            if constexpr(Runs)if(levelLength_>=16&&levelLength_<=18&&plainCavernCell(symbol)){
                unsigned end=column+1;
                while(end<width&&plainCavernCell(static_cast<char>(cells[end])))++end;
                random.advance(end-column);
                column=std::uint16_t(end-1);continue;
            }
            const int ordinal = column + 1;
            const int buildX = reversed ? 320 - ordinal * 16
                                        : 160 + ordinal * 16;
            if ((symbol == 'I' || symbol == 'J') &&
                !emitObject(296, buildX, rowY, random, emit, context))
                return false;
            if (symbol == '^' && random.chooseIndexSmall(5) != 0 &&
                !emitObject(289, buildX, rowY, random, emit, context))
                return false;
            {
                const int enemyId = cavernEnemyChoice(symbol, levelLength_ - 15, random, hard_);
                if (enemyId >= 0 &&
                    !emitObject(enemyId, buildX, rowY, random, emit, context))
                    return false;
            }
            std::int32_t objectId = -1;
            switch (symbol) {
            case '1': case '|': objectId = 60; break;
            case '2': if (random.chooseIndexSmall(2) != 0) objectId = 60; break;
            case '-': objectId = 93; break;
            case 'B': objectId = 92; break;
            case '3': if (random.chooseIndexSmall(2) != 0) objectId = 92; break;
            case 'v': objectId = 376; break;
            case 'O': objectId = 82; break;
            case '_': objectId = 62; break;
            case '$': objectId = 277; break;
            case '\\': objectId = 285; break;
            case '=': objectId = 306; break;
            case '@': {
                chunkOrCrate_ = builderRewardChoice(chunkOrCrate_, playerHealth_, style_, random);
                objectId = chunkOrCrate_;
                break;
            }
            case '{': case '}': {
                if (!emitCell(60, reversed ? 16 : 464, rowY))
                    return false;
                ++specialObjectsGenerated_;
                break;
            }
            default: break;
            }
            if (objectId >= 0 &&
                !emitCell(objectId, buildX, rowY))
                return false;
            if (symbol == 'I' || symbol == 'J' || symbol == 'v' ||
                symbol == 'O' || symbol == '_' || symbol == '$' ||
                symbol == '\\' || symbol == '@')
                ++specialObjectsGenerated_;
        }
        if (row + 1 < pattern.rowCount) {
            random.nextU32();
            const bool sideRoom =
                pattern.family == BuilderPatternFamily::areaOneRight ||
                pattern.family == BuilderPatternFamily::areaOneShop;
            const int firstX = sideRoom ? (reversed ? 0 : 480)
                                        : (reversed ? 160 : 320);
            const int secondX = reversed ? 320 : 160;
            if (!emitCell(60, firstX, rowY) || !emitCell(60, secondX, rowY))
                return false;
            if (!advanceRow()) return false;
        }
    }
    advancedRows = pattern.rowCount - 1U;
    if (appendPillars) {
        const int firstX = reversed ? 160 : 320;
        const int secondX = reversed ? 320 : 160;
        for (int padding = 0; padding < 3; ++padding) {
            if (!emitCell(60, firstX, y_) || !emitCell(60, secondX, y_))
                return false;
            if (!advanceRow()) return false;
            ++advancedRows;
        }
    }
    return true;
}

// scrBuilder runs the area dispatch before the common symbol switch.
bool AreaOneBuilder::emitLiteralText(const std::uint8_t* text, std::uint32_t length,
    bool reversed, unsigned extraRows, GameMakerRandom& random,
    EmitFunction emit, void* context, std::uint32_t& advancedRows) {
    DeferredCreateInstance terrainCommand{60, 0, 0};
    BuilderStringTraversal traversal;
    traversal.y = y_;
    traversal.reversed = reversed;
    CatacombBuilderDispatch area;
    area.spawnChance = catacombSpawnChance_;
    const unsigned level = levelLength_ - 13;
    std::uint32_t rows = 0;
    const bool ok = traversal.run(text, length, extraRows,
        [&](char symbol, int x, int y) {
            if (area_ == 3) {
                switch (symbol) {
                case 'A': return emitObject(298,x,y,random,emit,context);
                case 'T':
                    if(hard_)return true;
                    random.chooseIndexSmall(1); // choose(Clam)
                    return emitObject(288,x,y,random,emit,context);
                case '`':
                    for (unsigned i = 0; i < 4; ++i) {
                        AquiferBubble bubble;
                        // VM evaluates y before x, then executes the child's Create.
                        bubble.yy=y*65536+aquiferRandom(random,-16*65536,32*65536);
                        bubble.xx=x*65536+aquiferRandom(random,-32*65536,64*65536);
                        bubble.publish();
                        bubble.drawMotion(random,false);
                        bubble.drawAnimation(random);
                        if(!emit||!emit(context,bubble.builderCommand()))return false;
                    }
                    return true;
                case '~': return emitObject(95,160,y,random,emit,context);
                default: break;
                }
                return true;
            }
            return area.cell(symbol, x, y, level, hard_, random, [&](int object, int cx, int cy) {
                switch (object) {
                // C1.2: spike traps, catacombThings, cobwebs and chains;
                // C1.3: jumpy skulls; C1.4: skeletons.
                case 102: case 111: case 116: case 120: case 126: case 296: case 297: case 299: case 300:
                    return emitObject(object, cx, cy, random, emit, context);
                default:
                    ++deferredCreates_;
                    return true;
                }
            });
        },
        [&](char symbol, int x, int y) {
            return emitCommonSymbol(symbol, x, y, random, emit, context, terrainCommand);
        },
        [&](int x, int y) {
            terrainCommand.objectId = 60; terrainCommand.x = x; terrainCommand.y = y;
            return emit != nullptr && emit(context, terrainCommand);
        },
        [&](int next) {
            if (positionPublisher_ && !positionPublisher_(positionContext_, x_, next)) return false;
            y_ = next; ++rows;
            return true;
        });
    catacombSpawnChance_ = area.spawnChance;
    advancedRows = rows;
    return ok && area.succeeded;
}

// The common scrBuilder switch also used by the cavern builder.
bool AreaOneBuilder::emitCommonSymbol(char symbol, int x, int y,
    GameMakerRandom& random, EmitFunction emit, void* context,
    DeferredCreateInstance& terrainCommand) {
    auto terrain = [&](int object, int cx) {
        terrainCommand.objectId = object; terrainCommand.x = cx; terrainCommand.y = y;
        return emit != nullptr && emit(context, terrainCommand);
    };
    int objectId = -1;
    switch (symbol) {
    case '1': case '|': return terrain(60, x);
    case '2': return random.chooseIndexSmall(2) == 0 || terrain(60, x);
    case '-': return terrain(93, x);
    case 'B': objectId = 92; break;
    case '3': if (random.chooseIndexSmall(2) != 0) objectId = 92; break;
    case 'v': objectId = 376; break;
    case 'O': objectId = 82; break;
    case '_': objectId = 62; break;
    case '$': objectId = 277; break;
    case '\\': objectId = 285; break;
    case '=': objectId = 306; break;
    case '+': objectId = 109; break;
    case '@':
        chunkOrCrate_ = builderRewardChoice(chunkOrCrate_, playerHealth_, style_, random);
        objectId = chunkOrCrate_;
        break;
    case '?':
        // choose(0,0,0,1), then the singleton choose(Crate): no Crate family yet.
        if (random.chooseIndexSmall(4) == 3) { random.chooseIndexSmall(1); ++deferredCreates_; }
        return true;
    case '{': case '}': {
        DeferredCreateInstance boundary{60, x < 240 ? -16 : 336, y};
        boundary.setSideRoomWall(symbol == '{' ? 594 : 595);
        ++specialObjectsGenerated_;
        return emit != nullptr && emit(context, boundary);
    }
    case 'W': case 'N':
        ++deferredCreates_; // objWaterTop_n, npcTest: not in the catacombs.
        return true;
    default: return true;
    }
    if (objectId < 0) return true;
    if (symbol == 'v' || symbol == 'O' || symbol == '_' || symbol == '$' || symbol == '\\' || symbol == '@')
        ++specialObjectsGenerated_;
    return emitObject(objectId, x, y, random, emit, context);
}

// scrBuilder's Step for the two literal packs.
bool AreaOneBuilder::stepLiteral(const BuilderPatternPack& patterns,
    GameMakerRandom& random, EmitFunction emit, void* context, AreaOneBuilderStep& result) {
    static const std::uint8_t filler[] = "\r\n.........\r\n.........";
    // partX[100]: each table's maximum index.
    const bool aquifer = area_ == 3;
    const unsigned mainMax = aquifer ? 14 : 28, endMax = aquifer ? 3 : 4;
    const unsigned shopMax = aquifer ? 1 : 2, extraRows = aquifer ? 5 : 4;
    constexpr unsigned rightMax = 6;
    const auto main = aquifer ? BuilderPatternFamily::areaThreeMain : BuilderPatternFamily::areaTwoMain;
    const int patternY = y_;
    if (generationCount_ < -1) {
        const bool reversed = random.chooseIndexSmall(2) != 0;
        std::uint32_t rows = 0;
        if (!emitLiteralText(filler, sizeof filler - 1, reversed, 0, random, emit, context, rows))
            return false;
        ++generationCount_;
        rowsGenerated_ += rows;
        result.advancedRows = rows;
        return true;
    }
    if (!patterns.valid() || patterns.patternCount() == 0)
        return false;
    std::uint16_t selected = 0;
    bool sideRoom = false, makeShop = false;
    BuilderPatternFamily family = main;
    if (generationCount_ == -1) {
        selected = static_cast<std::uint16_t>(random.irandomSmall(aquiferSplash_ ? 0 : 3));
        family = aquiferSplash_ ? BuilderPatternFamily::areaThreeSplash :
                 aquifer ? BuilderPatternFamily::areaThreeStart : BuilderPatternFamily::areaTwoStart;
        ++generationCount_;
    } else if (generationCount_ > static_cast<int>(levelLength_)) {
        selected = static_cast<std::uint16_t>(random.irandomSmall(endMax));
        family = aquifer ? BuilderPatternFamily::areaThreeEnd : BuilderPatternFamily::areaTwoEnd;
    } else {
        if (!spawnerMade_) {
            if (aquifer) ++deferredCreates_; // A1.5. Spawner Create sets up its channels.
            else if (!emitObject(78, x_ - 100, y_, random, emit, context)) return false;
            spawnerMade_ = true;
        }
        unsigned sideIndex = 0;
        for (unsigned i = 0; i < rightRoomCount_; ++i)
            if (generationCount_ == rightRooms_[i]) { sideRoom = true; sideIndex = i; }
        if (sideRoom) {
            ++rightRoomsMade_;
            if (!shopMade_) {
                if (style_ == 1) makeShop = random.chooseIndexSmall(7) == 6;
                else if (style_ == 4) makeShop = rightRoomsMade_ >= rightRoomCount_;
                else makeShop = random.chooseIndexSmall(2) != 0;
                if (member_) makeShop = true;
            }
            if (makeShop) {
                family = aquifer ? BuilderPatternFamily::areaThreeShop : BuilderPatternFamily::areaTwoShop;
                selected = static_cast<std::uint16_t>(random.irandomSmall(shopMax));
            } else {
                family = aquifer ? BuilderPatternFamily::areaThreeRight : BuilderPatternFamily::areaTwoRight;
                unsigned attempts = 0;
                bool repeat;
                do {
                    ++attempts;
                    selected = static_cast<std::uint16_t>(random.irandomSmall(rightMax));
                    repeat = false;
                    for (unsigned i = 0; i < rightRoomCount_; ++i)
                        if (sideRoomLog_[i] == selected) repeat = true;
                } while (repeat && attempts <= 60);
                sideRoomLog_[sideIndex] = selected;
            }
        } else if (aquifer && buildFiller_ > 0) {
            // In this runner -1 is false (conv.v.b); filler does not
            // advance genCount or replace prvstr, even across a side room.
            family = BuilderPatternFamily::areaThreeFiller;
            selected = static_cast<std::uint16_t>(random.irandomSmall(11));
            buildFiller_ = hard_ && buildFiller_ == 1 ? 2 : -1;
        } else {
            do selected = static_cast<std::uint16_t>(random.irandomSmall(mainMax));
            while (selected == lastMainPattern_);
            if (aquifer) buildFiller_ = 1;
        }
        if (family != BuilderPatternFamily::areaThreeFiller) ++generationCount_;
    }
    const bool reversed = makeShop ? false : random.chooseIndexSmall(2) != 0;
    PackedBuilderPattern pattern;
    std::uint32_t id = 0;
    for (; id < patterns.patternCount(); ++id)
        if (patterns.pattern(id, pattern) && pattern.family == family && pattern.sourceIndex == selected) break;
    const std::uint8_t* text = nullptr;
    std::uint32_t length = 0;
    if (id == patterns.patternCount() || !patterns.literalData(id, text, length)) return false;
    std::uint32_t advancedRows = 0;
    if (!emitLiteralText(text, length, reversed, generationCount_ > 0 ? extraRows : 0,
                          random, emit, context, advancedRows))
        return false;
    lastPatternReversed_ = reversed;
    switch (family) {
    case BuilderPatternFamily::areaThreeSplash:
    case BuilderPatternFamily::areaThreeStart:
    case BuilderPatternFamily::areaTwoStart:
        startPattern_ = selected; startReversed_ = reversed; startRowsGenerated_ = advancedRows; break;
    case BuilderPatternFamily::areaThreeEnd:
    case BuilderPatternFamily::areaTwoEnd:
        endPattern_ = selected; endReached_ = true; break;
    case BuilderPatternFamily::areaThreeShop:
    case BuilderPatternFamily::areaTwoShop:
        lastShopPattern_ = selected; ++shopsGenerated_; shopMade_ = true; break;
    case BuilderPatternFamily::areaThreeRight:
    case BuilderPatternFamily::areaTwoRight:
        lastRightPattern_ = selected; ++sideRoomsGenerated_; break;
    case BuilderPatternFamily::areaThreeFiller: break;
    default:
        lastMainPattern_ = selected; ++mainPatternsGenerated_; break;
    }
    rowsGenerated_ += advancedRows;
    result.patternGenerated = true;
    result.family = family;
    result.patternIndex = selected;
    result.patternY = patternY;
    result.reversed = reversed;
    result.sideRoom = sideRoom;
    result.appendPillars = generationCount_ > 0;
    result.advancedRows = advancedRows;
    return true;
}

bool AreaOneBuilder::stepVisible(const BuilderPatternPack& patterns,
                                 GameMakerRandom& random, int viewBottomCeiling,
                                 EmitFunction emit, void* context,
                                 AreaOneBuilderStep& result) {
    result = AreaOneBuilderStep{};
    if (endReached_ || viewBottomCeiling <= y_ - 128)
        return true;
    return step(patterns, random, emit, context, result);
}

bool AreaOneBuilder::step(const BuilderPatternPack& patterns,
                          GameMakerRandom& random, EmitFunction emit,
                          void* context, AreaOneBuilderStep& result) {
    result = AreaOneBuilderStep{};
    if (endReached_)
        return true;
    if (area_ >= 2)
        return stepLiteral(patterns, random, emit, context, result);
    if (generationCount_ < -1) {
        // choose(2) and the 19 cell draws: no caller reads their values.
        random.advance(20);
        if(preparedTerrainEmitter_){
            // The source has already consumed this row's RNG. Both wall
            // Creates precede advanceRow and have no intervening event.
            // Static storage is required: native ownership borrows creates.
            static constexpr std::uint8_t borders[]={
                0,0,0,2,2,0, 42,0,52,0,
                42,1,83,0, 52,1,83,0
            };
            const PreparedTerrain batch(borders,y_,random,specialObjectsGenerated_);
            if(!preparedTerrainEmitter_(preparedTerrainContext_?preparedTerrainContext_:context,batch,emit)||
               !batch.completed())return false;
        }else if (!emitObject(60, 160, y_, random, emit, context) ||
                  !emitObject(60, 320, y_, random, emit, context))
            return false;
        if (!advanceRow()) return false;
        ++generationCount_;
        ++rowsGenerated_;
        result.advancedRows = 1;
        return true;
    }
    if (!patterns.valid() || patterns.patternCount() == 0)
        return false;

    PackedBuilderPattern pattern;
    std::uint16_t selected = 0;
    bool reversed = false;
    bool appendPillars = false;
    bool sideRoom = false;
    BuilderPatternFamily family = BuilderPatternFamily::areaOneMain;
    const int patternY = y_;
    if (generationCount_ == -1) {
        selected = static_cast<std::uint16_t>(random.irandomSmall(4));
        family = BuilderPatternFamily::areaOneStart;
        reversed = random.chooseIndexSmall(2) != 0;
        startPattern_ = selected;
        startReversed_ = reversed;
    } else if (generationCount_ > static_cast<int>(levelLength_)) {
        selected = static_cast<std::uint16_t>(random.irandomSmall(3));
        family = BuilderPatternFamily::areaOneEnd;
        reversed = random.chooseIndexSmall(2) != 0;
        appendPillars = true;
    } else {
        if (!spawnerMade_) {
            if (!emitObject(78, x_ - 100, y_, random, emit, context))
                return false;
            spawnerMade_ = true;
        }
        unsigned sideIndex = 0;
        for (unsigned i = 0; i < rightRoomCount_; ++i)
            if (generationCount_ == rightRooms_[i]) { sideRoom = true; sideIndex = i; }
        bool makeShop = false;
        if (sideRoom) {
            ++rightRoomsMade_;
            if (!shopMade_) {
                if (style_ == 1) makeShop = random.chooseIndexSmall(7) == 6;
                else if (style_ == 4) makeShop = rightRoomsMade_ >= rightRoomCount_;
                else makeShop = random.chooseIndexSmall(2) != 0;
                if (member_) makeShop = true;
            }
            if (makeShop) {
                family = BuilderPatternFamily::areaOneShop;
                selected = static_cast<std::uint16_t>(random.irandomSmall(1));
            } else {
                family = BuilderPatternFamily::areaOneRight;
                unsigned attempts = 0;
                bool repeat;
                do {
                    ++attempts;
                    selected = static_cast<std::uint16_t>(random.irandomSmall(9));
                    repeat = false;
                    for (unsigned i = 0; i < rightRoomCount_; ++i)
                        if (sideRoomLog_[i] == selected) repeat = true;
                } while (repeat && attempts <= 60);
                sideRoomLog_[sideIndex] = selected;
            }
        } else {
            family = BuilderPatternFamily::areaOneMain;
            do {
                selected = static_cast<std::uint16_t>(random.irandomSmall(40));
            } while (selected == lastMainPattern_);
        }
        reversed = makeShop ? false : random.chooseIndexSmall(2) != 0;
        appendPillars = true;
    }
    if (!patterns.findPattern(family, selected, pattern))
        return false;
    std::uint32_t advancedRows = 0;
    if (!emitPattern(patterns, pattern, reversed, appendPillars, random,
                     emit, context, advancedRows))
        return false;
    lastPatternReversed_ = reversed;
    if (generationCount_ == -1) {
        generationCount_ = 0;
        startRowsGenerated_ = advancedRows;
    } else if (family == BuilderPatternFamily::areaOneEnd) {
        endPattern_ = selected;
        endReached_ = true;
    } else {
        if (family == BuilderPatternFamily::areaOneShop) {
            lastShopPattern_ = selected;
            ++shopsGenerated_;
            shopMade_ = true;
        } else if (family == BuilderPatternFamily::areaOneRight) {
            lastRightPattern_ = selected;
            ++sideRoomsGenerated_;
        } else {
            lastMainPattern_ = selected;
            ++mainPatternsGenerated_;
        }
        ++generationCount_;
    }
    rowsGenerated_ += advancedRows;
    result.patternGenerated = true;
    result.family = family;
    result.patternIndex = selected;
    result.patternY = patternY;
    result.reversed = reversed;
    result.sideRoom = sideRoom;
    result.appendPillars = appendPillars;
    result.advancedRows = advancedRows;
    return true;
}

} // namespace downwell

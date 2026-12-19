#include "core/GameplayPlayerStep.h"
#include "core/AquiferWater.h"
#include "core/AquiferOxygen.h"
#include "core/AquiferScenery.h"
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <iterator>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) { std::cerr << "FAILED: " << message << '\n'; std::exit(1); }
}
struct Fixture {
    PlayerMotion player{true};
    downwell::PlayerDeathSequence death;
    downwell::RunSession run;
    downwell::CurrencyAccount currency;
    downwell::GameMakerRandom random{42};
    int health = 4;
    Fixture() { run.reset(); run.stage.advance(1); }
    void step(const downwell::Input& input = {}, bool locked = false) {
        downwell::stepGameplayPlayer(player, death, run, currency, health,
            random, input, 240, 176, 160, 34, locked);
    }
};
}

int main() {
    {
        using Q=downwell::Fixed16;
        downwell::AquiferWater water;
        water.create(176);
        downwell::GameMakerRandom random{13};
        downwell::AquiferBubble bubble;
        bubble.xx=Q::fromInteger(240).v;
        bubble.yy=Q::fromInteger(190).v+32768;
        bubble.publish();
        bubble.drawMotion(random,false);
        bubble.drawAnimation(random);
        const auto decoded=downwell::AquiferBubble::fromBuilder(bubble.builderCommand());
        require(decoded.yy==bubble.yy&&decoded.vx==bubble.vx&&decoded.rise==bubble.rise&&decoded.phase==bubble.phase,
                "builder retains the microbubble's fractional position, motion and image");
        require(random.drawCount()==5&&!bubble.obtainable(),"microbubble consumes five Create draws and gives no air");
        const auto noWall=[](int,std::int32_t,std::int32_t,bool& hit){hit=false;return true;};
        const auto oldY=bubble.yy;
        require(bubble.step(false,true,water,170,noWall)&&bubble.yy<oldY&&bubble.live,"wet microbubble rises");
        require(bubble.step(false,true,water,200,noWall)&&!bubble.live,"microbubble retires above view");
        bubble.drawMotion(random,true);
        bubble.drawAnimation(random);
        bubble.live=true;
        auto hard=bubble;
        require(!bubble.obtainable(),"small bubble has a collection delay");
        bubble.age=10;
        require(bubble.obtainable(),"small bubble becomes collectible at alarm 1");
        const auto start=bubble.yy;
        require(bubble.step(false,false,water,170,noWall)&&bubble.yy==start&&!bubble.animate,
                "small bubble holds in stopped time");
        require(bubble.step(false,true,water,170,noWall)&&hard.step(true,true,water,170,noWall)&&
                bubble.yy==start-bubble.rise&&hard.yy==start-hard.rise/3,"hard small bubble rises one third as fast");
        bubble.xx=Q::fromInteger(240).v;
        bubble.yy=Q::fromInteger(190).v;
        require(bubble.reaches({252,256,189,193},Q::fromInteger(100))&&
                !bubble.reaches({252,256,189,193},Q::fromInteger(20)),"collection radius scales with oxygen");
        require(bubble.reaches({248,252,190,193},Q::fromInteger(0)),"collection radius floors at eight");
        bubble.yy=Q::fromInteger(150).v;
        bubble.publish();
        require(bubble.step(false,true,water,140,noWall)&&!bubble.live,"small bubble retires outside water");
    }
    for (bool hard : {false,true}) {
        using Air = downwell::AquiferOxygen;
        using Q = downwell::Fixed16;
        Air air;
        auto oxygen = Air::full;
        air.reset(hard);
        const unsigned rate = hard ? 7 : 13;
        const auto stepAir = [&](bool wet, bool stopped, bool immune) {
            bool drown = false;
            for (unsigned i=0;i<rate;++i) {
                const bool hit = air.advanceDepletion(oxygen,hard,wet,stopped,immune);
                require(!hit||i+1==rate,"drowning only on alarm 9");
                drown |= hit;
            }
            return drown;
        };
        require(!stepAir(true,false,false)&&oxygen.v==Q::fromInteger(99).v,"wet depletion cadence");
        require(!stepAir(false,false,false)&&oxygen.v==Air::full.v,"first dry alarm refills air");
        oxygen=Q::fromInteger(1);
        require(!stepAir(true,false,true)&&oxygen.v==Q::fromInteger(1).v,"immunity holds depletion");
        require(!stepAir(true,true,false)&&oxygen.v==Q::fromInteger(1).v,"time-stop holds depletion");
        require(stepAir(true,false,false)&&oxygen.v==0,"the last air unit causes drowning");
        require(!stepAir(true,false,true)&&oxygen.v==0,"immunity blocks repeated drowning");
        air.gain(oxygen,Q::fromInteger(30));
        require(air.depletionAlarm==30&&air.breathAlarm==5&&air.refillStun==7,"refill resets both alarms and flashes");
        for(unsigned i=0;i<7;++i){
            air.draw(oxygen,hard,true,true);
            require(air.ringSprite==726&&air.ringFrame==9,"refill ring is white and one frame fuller");
        }
        air.draw(oxygen,hard,true,true);
        require(air.ringSprite==725&&air.ringFrame==10,"refill flash lasts seven Draws");
        air.gain(oxygen,Q::fromInteger(100));
        require(oxygen.v==Air::full.v,"refill clamps above full");
        air.draw(oxygen,hard,false,false);
        require(!air.readoutVisible&&!air.ringSprite&&air.refillStun==7,"hidden ring preserves refill flash");

        for(int remaining:{41,40,21,20,0}){
            air.reset(hard);
            oxygen=Q::fromInteger(remaining);
            for(unsigned i=1;i<60;++i)
                require(air.advanceBreath(oxygen,true)==Air::Breath::none,"initial breath delay");
            for(unsigned puff=0;puff<3;++puff){
                require(air.advanceBreath(oxygen,true)==Air::Breath::bubble,"three silent breath puffs");
                for(unsigned i=1;i<5;++i)
                    require(air.advanceBreath(oxygen,true)==Air::Breath::none,"five steps between puffs");
            }
            const auto sound = air.advanceBreath(oxygen,true);
            require(sound==(remaining>40?Air::Breath::breathe:remaining>20?Air::Breath::warning:Air::Breath::urgent),
                "breath and warning sound thresholds");
            require(air.breathAlarm==(remaining>40?120u:remaining>20?60u:40u),"breath cadence follows the warning");
        }
        air.reset(hard);
        air.draw(Q::fromInteger(100),hard,true,true);
        require(!air.warningRed()&&air.ringFrame==0,"full air clears the warning");
        for(unsigned i=0;i<(hard?4u:5u);++i)air.draw(Q::fromInteger(19),hard,true,true);
        require(air.warningRed(),"warning changes to the accent pen at the source rate");
        air.reset(hard);
        require(!air.readoutVisible&&!air.ringSprite&&!air.refillStun&&air.depletionAlarm==rate,
            "new player clears the air presentation and timers");
    }
    {
        downwell::AquiferWater water;
        water.create(176);
        bool wet = false;
        int rise = 0;
        require(water.playerContact(0,-17*256,false,wet,rise)&&!wet,"player just above WaterLine mask");
        require(water.playerContact(0,-16*256,false,wet,rise)&&wet&&rise==1,"inclusive player entry and splash origin");
        require(water.point(-8,167)&&water.point(472,167)&&!water.point(473,167)&&!water.point(0,166),
                "WaterLine retains its serialized rectangle");
        downwell::GameMakerRandom random(2);
        water.splash(0,-16*256,1,4*1280,true,7,random);
        unsigned count=0;
        unsigned remaining=water.splashCount();
        require(water.drawSplashBefore(remaining,7,[&](int,int,unsigned){++count;return true;})&&count==0,
                "a shot born after the splash draws first");
        require(water.drawSplashBefore(remaining,6,[&](int x,int y,unsigned frame){
            ++count;
            return x>=238&&x<=242&&y==159&&frame<4;
        })&&count==24&&random.drawCount()==144,"splash publishes 24 Create states with the source RNG draws");
        require(water.step(false,[](const auto&,bool& hit){hit=true;return true;}),"splash wall retirement");
        count=0;
        remaining=water.splashCount();
        water.drawSplashBefore(remaining,0,[&](int,int,unsigned){++count;return true;});
        require(count==0,"wall collision removes splash before Draw");
        PlayerMotion player(false,1000);
        player.setWaterContact(true);
        for(unsigned i=0;i<7;++i)player.step({});
        require(player.speedYFifths()==1280,"seven underwater gravity Steps add one pixel of speed");
        for(unsigned i=0;i<60;++i)player.step({});
        require(player.speedYFifths()==6*1280,"underwater terminal speed");
        PlayerMotion shotgun(false,1000);
        shotgun.place(0,-15*256);
        shotgun.setWaterContact(true);
        shotgun.configureGun(5,-20,false,-1792);
        shotgun.configureWaterContact([](void* source,PlayerMotion& motion,bool){
            bool contact;
            int rise;
            if(!static_cast<downwell::AquiferWater*>(source)->playerContact(
                motion.offsetXFixed(),motion.offsetYFixed(),motion.inWater(),contact,rise))return false;
            motion.setWaterContact(contact);
            return true;
        },&water);
        downwell::Input fire{};fire.fire=true;
        for(unsigned i=0;i<8;++i)shotgun.step(fire);
        require(shotgun.motionSucceeded()&&!shotgun.inWater()&&shotgun.shots()==1,
                "carried shotgun recoil can take the player back through the surface");
        water.reset();
        require(!water.present()&&!water.point(160,180),"room retirement clears water contact");
    }
    for(bool heldBeforeBirth:{false,true}){
        Fixture f;downwell::Input right;right.right=true;
        f.step(heldBeforeBirth?right:downwell::Input{});
        require(f.run.shops.previous.right==heldBeforeBirth,
            "empty shop family retains raw input history");
        require(f.run.shops.input.right==heldBeforeBirth,
            "empty family publishes edges for later registered callbacks");
        downwell::ShopWorld::Instance* born=nullptr;
        downwell::stepGameplayPlayer(f.player,f.death,f.run,f.currency,f.health,f.random,right,
            240,176,160,34,false,downwell::NoPlayerPositionPublication{},downwell::NoPlayerScalePublication{},
            downwell::UnindexedPlayerGoalContact{},[&](const auto&,int x,int y){
                born=f.run.shops.create(x+100,y,[](unsigned,unsigned hi){return hi;},[]{return 1u;},4,1);
                require(born!=nullptr,"synchronous callback creates the first shop");
                born->menu.active=born->menu.speaking=true;
                born->menu.menuState=1;born->menu.cursor=1;
                born->keeper.alarm2=3;
                return true;
            });
        require(born&&born->menu.cursor==(heldBeforeBirth?1u:2u),
            "first shop sees the true press edge in its birth update");
        require(born->keeper.alarm2==2&&born->menu.cursorPhaseQuarters==1,
            "first shop runs alarms and presentation in the callback update");
        require(f.run.effectsSucceeded&&f.run.shops.previous.right,
            "shop family dispatch preserves successful input publication");
    }
    {
        Fixture f;
        for(unsigned streak:{0u,0u,99u,100u,100u,101u,0u,0xffffffffu,99u}){
            f.currency.streak=streak;
            f.run.gemHigh=!(downwell::machineGunProfileForStreak(streak).level!=0);
            f.run.selectWeaponLevel(f.currency);
            require(f.run.gemHigh==(downwell::machineGunProfileForStreak(streak).level!=0),
                "retained weapon selection matches reference at unchanged and changed inputs");
            auto copy=f.run;
            copy.selectWeaponLevel(f.currency);
            require(copy.gemHigh==f.run.gemHigh,"copied session retains weapon selection");
        }
        f.currency.streak=99;f.run.selectWeaponLevel(f.currency);
        f.currency.streak=100;
        require(!f.run.gemHigh,"pickup does not select a profile before Begin Step");
        f.run.selectWeaponLevel(f.currency);
        require(f.run.gemHigh,"next Begin Step selects updated streak");
    }
    for(bool accept:{false,true}){
        Fixture f;downwell::Input right;right.right=true;unsigned transitions=0;bool published=false;
        downwell::stepGameplayPlayer(f.player,f.death,f.run,f.currency,f.health,f.random,right,
            240,176,160,34,false,[&](int,int){published=true;return true;},downwell::NoPlayerScalePublication{},
            downwell::UnindexedPlayerGoalContact{},[&](const auto& motion,int x,int y){
                ++transitions;
                require(published&&f.run.clock.ticks==1&&!f.run.shops.previous.right,
                    "transition follows position/clock but precedes later shop processing");
                require(&motion==&f.player&&x==240+downwell::roundGameMakerQ8(motion.offsetXFixed())&&
                    y==176+downwell::roundGameMakerQ8(motion.offsetYFixed()),"transition sees authoritative current player motion");
                return accept;
            });
        require(transitions==1&&f.run.effectsSucceeded==accept&&f.run.shops.previous.right==accept,
            "transition failure stops subsequent shared player work");
    }
    for(unsigned guard:{0u,1u,2u})for(bool accept:{false,true})for(bool hit:{false,true}){
        Fixture f;f.run.goalStopped=guard==1;f.death.active=guard==2;
        unsigned calls=0;
        downwell::Input right;right.right=true;
        downwell::stepGameplayPlayer(f.player,f.death,f.run,f.currency,f.health,f.random,right,
            240,176,160,34,false,downwell::NoPlayerPositionPublication{},downwell::NoPlayerScalePublication{},
            [&](downwell::RunSession&,int x,int y,int,bool& found){
                ++calls;
                require(x==240&&y==176,"bound goal query receives old published coordinates");
                found=hit;return accept;
            });
        require(calls==(guard?0u:1u)&&f.run.effectsSucceeded==(guard||accept),"bound query preserves guards and checked failure");
        require(f.run.clock.ticks==unsigned(!guard&&accept&&!hit),"bound collision result controls clock without fallback");
        require(f.run.shops.previous.right==(guard||accept),"query failure stops before shop input");
    }
    for(bool accept:{false,true}){
        Fixture f;downwell::Input right;right.right=true;
        bool called=false;
        downwell::stepGameplayPlayer(f.player,f.death,f.run,f.currency,f.health,f.random,right,
            240,176,160,34,false,[&](int x,int y){
                called=true;
                require(f.run.clock.ticks==1&&!f.run.shops.previous.right,
                        "position publication follows clock but precedes shop input");
                require(x==240+downwell::roundGameMakerQ8(f.player.offsetXFixed())&&
                        y==176+downwell::roundGameMakerQ8(f.player.offsetYFixed()),
                        "publish rounded source instance coordinates, not private fixed-point values");
                return accept;
            });
        require(called&&f.run.effectsSucceeded==accept&&f.run.shops.previous.right==accept,
                "rejected position publication stops later phases without undoing the clock");
    }
    for(unsigned guard:{0u,1u,2u}){
        Fixture f;
        // An unsupported field makes an accidentally evaluated query fail.
        f.run.levelExitPresent=true;f.run.goalField.x=2147483647;
        f.run.goalStopped=guard==1;f.death.active=guard==2;
        downwell::Input right;right.right=true;
        f.step(right);
        require(f.run.effectsSucceeded==(guard!=0),"clock guards skip the field query itself");
        require(f.run.clock.ticks==0,"guarded or failed clock query never increments time");
        require(f.run.shops.previous.right==(guard!=0),
                "failed clock query stops before shop input processing; guarded clock still permits it");
        require(f.random.drawCount()==0,"clock guard and failure do not consume RNG");
    }
    {
        Fixture failed;
        failed.player.configureSolidResolver([](void*,int,int y){return y<=-12;},nullptr,-60,60);
        failed.player.configureBreakBoxResolver([](void*,long,long,bool& found){found=false;return false;},nullptr);
        downwell::Input jump;jump.fire=true;
        failed.step(jump);
        const auto ticks=failed.run.clock.ticks;
        failed.step(jump);
        require(!failed.run.effectsSucceeded&&!failed.player.motionSucceeded(),
                "checked head-box failure reaches shared run owner");
        require(failed.run.clock.ticks==ticks,"failed player step does not run later clock phase");
    }
    std::ifstream maskFile("generated/downwell-goal-mask.mask", std::ios::binary);
    const std::vector<unsigned char> mask((std::istreambuf_iterator<char>(maskFile)), {});
    require(mask.size() == 2048, "original precise mask is available for independent pixel queries");
    downwell::GoalTimeField field;
    field.x = 240; field.y = 4000;
    downwell::RunSession contacts;
    contacts.levelExitPresent=true;contacts.goalField=field;
    for (int dy = -144; dy <= 144; ++dy) for (int dx = -144; dx <= 144; ++dx) {
        bool expected = false;
        for (int py = dy - 4; py < dy + 8 && !expected; ++py)
            for (int px = dx - 4; px < dx + 4; ++px) {
                if (px < -128 || px >= 128 || py < -128 || py >= 128) continue;
                const int x = (px + 128) / 2, y = (py + 128) / 2;
                if (mask[y * 16 + x / 8] & (128 >> (x % 8))) { expected = true; break; }
            }
        require(field.meetsPlayer(240 + dx, 4000 + dy) == expected,
                "compact overlap exactly matches original mask pixels at every boundary position");
        for(int facing:{-1,1}){
            bool actual=!expected;
            require(contacts.playerGoalContact(downwell::MotionBinary64::fromInteger(240+dx),
                downwell::MotionBinary64::fromInteger(4000+dy),facing,actual) && actual==expected,
                "live field adapter preserves integral clock contacts in both directions");
            bool pixels=!expected;
            require(contacts.playerGoalContactPixels(240+dx,4000+dy,facing,pixels) && pixels==expected,
                "whole-pixel goal contact equals the binary64 query");
        }
    }
    unsigned differentPositions=0;
    for(int dy=-136;dy<=136;dy+=2)for(int dx=-136;dx<=136;dx+=2){
        auto x=downwell::MotionBinary64::fromInteger(240+dx);
        auto y=downwell::MotionBinary64::fromInteger(4000+dy);
        require(x.add({0x3fd00000u,0}) && y.add({0x3fe80000u,0}),"fractional fixture setup");
        downwell::RunnerImageValue px,py,sx,sy;
        require(px.assign(x) && py.assign(y) && sx.assign(downwell::MotionBinary64::fromInteger(-1)) &&
            sy.assign(downwell::MotionBinary64::fromInteger(1)),"query transform setup");
        bool expected=false,actual=false;
        require(downwell::TimeStopGoalContact::query(downwell::TimeStopGoalContact::Mask::Player,
            px,py,sx,sy,field,expected) && contacts.playerGoalContact(x,y,-1,actual) && expected==actual,
            "fractional adapter uses precise mirrored query rather than rounded publication");
        differentPositions+=actual!=field.meetsPlayer(240+dx,4000+dy);
    }
    require(differentPositions!=0,"old publication and private motion can disagree at a field boundary");
    bool unchanged=true;
    contacts.goalField.x=2147483647;
    require(!contacts.playerGoalContact({}, {},1,unchanged) && !contacts.effectsSucceeded && unchanged,
        "unsupported field coordinates latch failure without publishing a false overlap");
    contacts.reset();
    require(contacts.playerGoalContact({}, {},1,unchanged) && !unchanged && contacts.effectsSucceeded,
        "run reset clears query failure and retires the field");
    Fixture entering;
    entering.player = PlayerMotion(false, 1000);
    entering.run.levelExitPresent = true;
    entering.run.goalField.x = 240; entering.run.goalField.y = 312;
    bool crossed = false;
    for (unsigned tick = 0; tick < 15; ++tick) {
        const bool priorOverlap = entering.run.goalField.meetsPlayer(240,
            176 + downwell::roundGameMakerQ8(entering.player.offsetYFixed()));
        const auto priorClock = entering.run.clock.ticks;
        entering.step();
        const bool currentOverlap = entering.run.goalField.meetsPlayer(240,
            176 + downwell::roundGameMakerQ8(entering.player.offsetYFixed()));
        crossed |= !priorOverlap && currentOverlap;
        require(entering.run.clock.ticks == priorClock + !priorOverlap,
                "exit-field clock checks old published position, not newly integrated movement");
    }
    require(crossed, "clock fixture crosses the actual precise mask boundary");
    entering.run.levelExitPresent = false;
    const auto priorClock = entering.run.clock.ticks;
    entering.step();
    require(entering.run.clock.ticks == priorClock + 1,
            "retired field cannot suppress the next room's clock");

    Fixture dying;
    dying.health = 0;
    dying.currency.gameGem = 37;
    dying.step();
    require(dying.death.active && !dying.death.started && dying.run.clock.ticks == 1 &&
            !dying.run.gems.recorded,
            "health publication follows movement and clock, not the other way around");
    dying.step();
    require(dying.death.started && dying.death.frames == 1 && dying.death.alarm == 29 &&
            dying.run.clock.ticks == 1 && dying.run.gems.lifetime == 37 &&
            dying.run.gems.savedRunGems == 37,
            "first death movement records gems and advances its new alarm in the same update");
    dying.step();
    require(dying.run.gems.lifetime == 37, "later death updates do not record gems twice");

    Fixture combo;
    combo.health = 0;
    combo.run.combo.state.count = 25;
    combo.step();
    require(combo.health == 1 && !combo.death.active && combo.player.ammoCapacity() == 9 &&
            combo.currency.currency == 100 && combo.run.combo.completion.rewardCreated,
            "grounded combo grants precede health publication and survive empty follow-up completion");
    combo.step();
    require(combo.health == 1 && combo.currency.currency == 100 &&
            !combo.run.combo.completion.rewardCreated,
            "next Begin Step resets completion effects without repeating grants");

    // A direct movement after the shared phase must not call expired stack
    // contexts. The still-pending combo is deliberately observable.
    combo.run.combo.state.count = 8;
    combo.player.step({});
    require(combo.run.combo.state.count == 8 && combo.currency.currency == 100,
            "shared phase detaches its temporary callbacks before returning");
    auto copied = combo;
    copied.step();
    require(copied.currency.currency == 200 && combo.currency.currency == 100,
            "copied simulation binds the next phase to its own state");

    downwell::Input right;
    right.right = true;
    Fixture locked, moving;
    locked.step(right, true);
    moving.step(right);
    require(locked.player.offsetXFixed() == 0 && moving.player.offsetXFixed() > 0,
            "scene control lock is preserved independently of shop and exit locks");
    require(locked.random.drawCount() == 0 && moving.random.drawCount() == 0,
            "empty shops and ordinary movement do not consume RNG");
    std::cout << "shared gameplay player phase tests passed\n";
}

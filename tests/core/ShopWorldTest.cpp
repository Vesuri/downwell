#include "core/RunSession.h"
#include "core/PlayerMotion.h"
#include "core/ShopFixtures.h"
#include "core/LaserSightRay.h"
#include "core/ShopChildCreation.h"
#include "core/ShopChildDraw.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
static void require(bool ok, const char* message) {
    if (!ok) { std::fprintf(stderr, "%s\n", message); std::abort(); }
}
int main() {
    {
        downwell::ShopWorld world;
        downwell::Input held;held.fire=true;held.right=true;
        world.publishInput(held);
        auto& shared=world.input;
        require(shared.confirm&&shared.right&&!shared.left&&!shared.cancel,"publish source Shop input edges");
        shared.confirm=false;
        require(!world.input.confirm&&world.previous.fire,"consumption does not change raw history");
        world.publishInput(held);
        require(!shared.confirm&&!shared.right,"held buttons do not recreate consumed edges");
        world.publishInput({});world.publishInput(held);
        require(shared.confirm&&shared.right,"a release and press publishes new edges");
        world.reset();
        require(!shared.confirm&&!shared.right&&!world.previous.fire,"room reset clears publication and history");
        held={};held.pause=true;world.publishInput(held);
        require(!shared.cancel,"Pause must not masquerade as padCancel");
        held.cancel=true;world.publishInput(held);
        require(shared.cancel,"publish the independent padCancel edge");
        shared.cancel=false;world.publishInput(held);
        require(!shared.cancel&&world.previous.cancel,"consuming cancel does not recreate its held edge");
        held.cancel=false;world.publishInput(held);held.cancel=true;world.publishInput(held);
        require(shared.cancel,"cancel is available again after release");
    }
    for(unsigned area:{1u,3u})for(unsigned reject=0;reject<=3;++reject){
        struct Ops {
            unsigned currentArea,reject,calls=0;bool good=true;
            bool event(){return ++calls!=reject;}
            bool self(){good=good&&calls==0;return event();}
            bool area(unsigned& out){good=good&&calls==1;out=currentArea;return event();}
            downwell::MotionBinary64 x(){return downwell::MotionBinary64::fromInteger(3);}
            downwell::MotionBinary64 y(){return downwell::MotionBinary64::fromInteger(10);}
            bool sprite(int id,unsigned frame,downwell::MotionBinary64 x,downwell::MotionBinary64 y){
                good=good&&calls==2&&id==725&&frame==0&&x.high==0x40080000u&&!x.low&&y.high==0x40100000u&&!y.low;
                return event();
            }
        } ops{area,reject};
        const unsigned total=area==3?3:2;
        require(downwell::ShopChildDraw::draw(280,ops)==!(reject&&reject<=total)&&ops.good&&
            ops.calls==(reject&&reject<=total?reject:total),"keeper Draw order and failure prefix");
    }
    for(unsigned area:{1u,3u,5u})for(unsigned reject:{0u,1u,8u,10u,11u,12u}){
        if(area==5&&reject>=11)continue; // No radio operation exists to reject.
        downwell::ShopWorld world;bool good=true;unsigned rng=0,choices=0;
        struct Owner {
            unsigned reject,area,births=0,writes=0,audio=0;downwell::ShopWorld::Instance* parent=nullptr;
            bool begin(downwell::ShopWorld::Instance& shop){
                require(!parent,"parent registered once");parent=&shop;shop.sourceId=860000;return true;
            }
            bool play(int sound,int priority,bool loop,int& handle){
                require(parent&&area!=5&&!births&&!audio&&sound==(area==3?201:192)&&priority==100&&loop,
                    "shop starts source radio before child births");handle=902;++audio;return reject!=11;
            }
            bool setGain(int handle,downwell::AudioLevel gain,int duration){
                require(audio==1&&!births&&handle==902&&gain.zero()&&duration==0,
                    "shop radio is muted immediately after play");++audio;return reject!=12;
            }
            unsigned create(int,int,int){
                require(parent&&parent->sourceId==860000,"parent identity precedes children");
                require(audio==(area==5?0u:2u),"area-specific radio setup precedes fixtures");
                ++births;return births==reject?0:860000+births*3;
            }
            bool readX(unsigned,int& x){x=118;return true;}
            bool readXReal(unsigned,downwell::MotionBinary64& x){
                require(births==7,"message anchor follows initial text Create");x={0x405da000u,0};return true; // 118.5
            }
            bool position(unsigned id,int& x,int& y){
                require(id==parent->children.cases[writes/2],"registered creation reads retained case");
                x=145+int(writes/2)*19;y=691;return true;
            }
            bool upgrade(unsigned id,unsigned value){
                require(id==parent->children.items[writes/2]&&value==parent->stock.items[writes/2].upgrade,
                    "registered shop retains item identity before field write");++writes;return true;
            }
            bool stored(unsigned,unsigned value){require(value==1,"stored item flag");++writes;return true;}
        } owner{reject,area};
        auto range=[&](unsigned,unsigned){
            require(owner.births==7,"registered fixtures before stock selection");
            require(owner.parent->messageX.high==0x405e2000u&&!owner.parent->messageX.low,"fractional message anchor precedes stock RNG");
            const unsigned values[]={100,101,104,105};return values[rng++];
        };
        struct Lookup {unsigned calls=0;bool lookup(const char*,const char*& out){++calls;out="translated";return true;}} lookup;
        auto choice=[&]{require(owner.births==10&&owner.writes==6&&lookup.calls==13,"farewell follows all items and preceding language reads");++choices;return 2u;};
        auto* shop=world.createRegisteredWithText(100,700,range,choice,4,area,false,0,false,owner,good,lookup);
        require(bool(shop)==(reject==0)&&good==(reject==0)&&world.allocatedCount==1,"registered shop failure prefix retained");
        require(rng==((reject==1||reject>=11)?0u:4u)&&choices==(reject?0u:1u),"registered shop RNG prefix");
        if(reject>=11)require(!owner.births&&owner.audio==reject-10,"radio failure stops before child births");
        if(!reject){
            require(shop->farewellVariant==2&&shop->radio==(area==5?-1:902),"registered farewell and radio retained");
            // Make every compact callback observable: an expired blink alarm,
            // confirmation in an open item menu, wobble and out-of-view cleanup.
            shop->keeper.sprite=487;shop->keeper.alarm1=1;
            shop->feedback.resetKeeperImage=true;shop->feedback.soundCount=1;
            shop->menu.active=shop->menu.speaking=true;shop->menu.menuState=1;
            shop->menu.cursorWobbleX=6;shop->menu.cursorPhaseQuarters=12;
            world.interactable=true;world.noControl=true;
            downwell::CurrencyAccount money;money.currency=10000;int facing=1;
            unsigned calls=0;auto random=[&](unsigned lo,unsigned){++calls;return lo;};
            world.keeperAlarms(random);world.advanceKeepers(0,false,area,random);
            downwell::Input input;input.fire=true;
            world.step(input,100,700,false,false,facing,money,[&]{++calls;return 1u;},
                [&](unsigned){++calls;},[&](auto&,auto){++calls;});
            world.advancePresentation();world.endStep(5000);
            require(!calls&&money.currency==10000&&shop->keeper.alarm1==1&&
                shop->menu.cursorWobbleX==6&&shop->menu.cursorPhaseQuarters==12&&
                shop->feedback.resetKeeperImage&&shop->feedback.soundCount==1&&
                shop->present&&shop->wallPresent&&world.noControl&&facing==1,
                "compact player-frame path leaves registered Shop events and lifetimes alone");
        }
        else require(!world.createRegistered(100,700,range,choice,4,area,false,0,false,owner,good)&&world.allocatedCount==1,
            "failed registered shop cannot continue creation");
    }
    for(unsigned failure=0;failure<=10;++failure){
        downwell::ShopChildCreation children;downwell::ShopInventory stock;
        const unsigned expected[]={278,279,279,279,98,280,212,283,283,283};
        unsigned births=0,reads=0,writes=0,rng=0;
        auto create=[&](int object,int x,int y)->unsigned{
            require(births<10&&unsigned(object)==expected[births],"shop child source order");
            const auto i=births++;
            require((i<7?rng==0:rng==4),"shop children straddle stock RNG");
            if(i==0)require(x==164&&y==700,"shop table position");
            if(i>=1&&i<=3)require(x==145+int(i-1)*19&&y==691,"shop case positions");
            if(i==4)require(x==100&&y==708,"shop invisible wall position");
            if(i==5)require(x==118&&y==700,"shop keeper position");
            if(i==6)require(x==-100&&y==-100,"rising text is absolute, not shop-relative");
            if(i>=7)require(x==900+int(i-7)&&y==801,"items use retained case positions");
            return failure==births?0:850000+i*7;
        };
        bool okay=children.beforeStock(100,700,create,[&](unsigned id,int& x){
            require(id==850035&&births==6,"read keeper after its Create");x=321;return true;
        });
        if(okay){
            const unsigned choices[]={100,101,104,105};
            stock.create([&](unsigned,unsigned){return choices[rng++];},4);
            okay=children.afterStock(stock,create,[&](unsigned id,int& x,int& y){
                require(id==850007+reads*7,"case source ID retained across intervening births");
                x=900+int(reads++);y=800;return true;
            },[&](unsigned id,unsigned value){
                require(id==850049+(writes/2)*7&&value==stock.items[writes/2].upgrade,
                    "item upgrade write uses returned child ID");++writes;return true;
            },[&](unsigned id,unsigned value){
                require(id==850007+(writes/2)*7&&value==1,"case storedItem follows item whichUg");++writes;return true;
            });
        }
        require(okay==(failure==0)&&births==(failure?failure:10),"failed child stops later births");
        if(okay)require(children.keeperX==321&&writes==6&&rng==4,"complete shop child phases");
        else require(!children.succeeded()&&rng==(failure<=7?0u:4u),"failure preserves RNG prefix");
        const auto before=births;
        require(!children.beforeStock(100,700,create,[](unsigned,int&){return true;})&&births==before,
            "partial or complete child phase cannot be replayed");
    }
    {
        downwell::ShopWorld world;
        unsigned calls = 0;
        const unsigned choices[] = {100,101,104,105,0};
        auto random = [&](unsigned, unsigned) { return choices[calls++ % 5]; };
        for (unsigned i = 0; i < world.capacity; ++i) {
            auto* shop = world.create(100+i,200+i,random,[&] { return random(0,2); },4,1);
            require(shop != nullptr, "reset fixture fills every shop slot");
            shop->menu.active = true; shop->menu.cursor = 2;
            shop->feedback.itemPresent[1] = false;
            shop->keeper.alarm0 = 12; shop->keeper.present = false;
            shop->prompt.step(true);
        }
        world.noControl = world.interactable = world.previous.fire = true;
        const unsigned before = calls;
        for (unsigned repeat = 0; repeat < 2; ++repeat) {
            world.reset();
            require(!world.allocatedCount && !world.fixtureRevision && !world.noControl &&
                    !world.interactable && !world.previous.fire,
                    "shop reset clears world ownership and input history");
            for (const auto& shop : world.instances) {
                require(!shop.allocated && !shop.present && !shop.wallPresent && !shop.x && !shop.y &&
                        !shop.artRevision && shop.maskEnabled && shop.interactOk &&
                        !shop.menu.active && shop.menu.leave && shop.menu.cursor == 1 &&
                        shop.keeper.present && shop.keeper.sprite == 485 && shop.keeper.alarm0 == -1 &&
                        !shop.prompt.frame(), "slot reset restores nonzero presentation defaults");
                for (unsigned item = 0; item < 3; ++item)
                    require(shop.stock.items[item].upgrade == 100 && shop.stock.items[item].remaining == 1 &&
                            !shop.stock.items[item].price && shop.feedback.itemPresent[item] &&
                            shop.feedback.storedItem[item], "slot reset restores inventory defaults");
            }
        }
        require(calls == before && world.create(0,0,random,[&] { return random(0,2); },4,1) == &world.instances[0],
                "reset consumes no RNG and reuses the first retired slot");
    }
    {
        downwell::ShopWorld world;
        using C = downwell::LaserSightRay::Coordinate;
        using Segment = downwell::ProjectileSegment;
        constexpr auto unit = downwell::MachineGunTrajectory::unit;
        require(!world.rayWallIntersects(Segment(C{45,0}, C{-20,0}, 0, 8*unit)),
                "unallocated shop supplies no ray targets");
        unsigned randomCalls = 0;
        const unsigned choices[] = {100, 101, 104, 105, 0};
        auto* shop = world.create(0, 0, [&](unsigned lo, unsigned hi) {
            require(randomCalls < 5, "bounded stock setup");
            const unsigned value = choices[randomCalls++];
            require(value >= lo && value <= hi, "stock setup stays within requested range");
            return value;
        }, [&] { require(randomCalls == 4, "farewell choice follows stock"); ++randomCalls; return 0u; }, 4, 1);
        const unsigned creationCalls = randomCalls;
        unsigned multipleContacts=0;
        for(int y=-25;y<25;++y)for(int x=-15;x<105;++x){
            const downwell::ContactBounds smoke{x-2,x+2,y-1,y+2};
            unsigned expected=0,actual=0;
            auto hit=[&](int left,int top,int right,int bottom){
                if(x+1>=left && x-2<=right && y+1>=top && y-1<=bottom)++expected;
            };
            hit(-8,0,7,15);hit(34,0,93,7);
            for(int i=0;i<3;++i)hit(36+19*i,-18,53+19*i,-1);
            require(world.visitWallContacts(smoke,[&](){++actual;return true;}) && actual==expected,
                "smoke contacts preserve every overlapping source shop child");
            multipleContacts+=actual>1;
        }
        require(multipleContacts>0,"contact fixture includes overlapping case/table and adjacent cases");
        require(!world.visitWallContacts({40,44,-1,2},[](){return false;}),"wall callback failure propagates");
        {
            downwell::RunSession run;
            run.shops=world;
            struct Random { unsigned draws=0;std::uint32_t nextU32(){++draws;return 0;} } random;
            const auto handle=run.smokeEffects.create(downwell::Fixed16::fromInteger(45),{},random);
            require(handle!=0,"session collision fixture creates smoke at the table/case seam");
            auto& smoke=*run.smokeEffects.get(handle);
            const auto before=smoke.speed;
            run.collideSmokeShopWalls();
            require(smoke.speed==before,"nocol suppresses live shop responses");
            smoke.alarm0();
            run.collideSmokeShopWalls();
            using Q=downwell::Fixed16;
            const Q expected=Q::multiply(Q::multiply(Q::fromInteger(2),Q::raw(13107)),Q::raw(13107)); // 2 * 0.2 * 0.2
            require(run.effectsSucceeded && smoke.speed==expected && random.draws==3,
                "shared session applies separate case and table responses without RNG");
            smoke.destroyRequested=true;
            const auto retiredSpeed=smoke.speed;
            run.collideSmokeShopWalls();
            require(smoke.speed==retiredSpeed,
                "pending smoke destruction suppresses shop collision dispatch");
        }
        // Independently enumerate the source default child rectangles, rather
        // than deriving expected hits from visitPlayerSolids itself.
        for (int y = -25; y < 25; ++y) for (int x = -15; x < 105; ++x) {
            bool expected = (x >= -8 && x <= 7 && y >= 0 && y <= 15) ||
                            (x >= 34 && x <= 93 && y >= 0 && y <= 7);
            for (int i = 0; i < 3; ++i)
                expected |= x >= 36+19*i && x <= 53+19*i && y >= -18 && y <= -1;
            require(world.rayWallIntersects(Segment(C{x,0}, C{y,0}, 0, 0)) == expected,
                    "ray zero-length queries match source shop child rectangles");
        }
        auto walls = [&](const Segment& s) { return world.rayWallIntersects(s); };
        auto noEnemy = [](const Segment&) { return false; };
        auto ray = downwell::LaserSightRay::trace(C{45,0}, C{-30,0}, C{40,0}, 0, walls, noEnemy);
        require(ray.y.pixel == -14, "ray stops on case at stepped endpoint, not table below");
        ray = downwell::LaserSightRay::trace(C{54,0}, C{-30,0}, C{40,0}, 0, walls, noEnemy);
        require(ray.y.pixel == 2, "ray passes between cases and hits table");
        shop->feedback.itemPresent[0] = false;
        shop->present = shop->maskEnabled = false;
        require(world.rayWallIntersects(Segment(C{45,0}, C{-20,0}, 0, 8*unit)),
                "sold contents and retired counter do not remove case masks");
        shop->wallPresent = false;
        require(!world.rayWallIntersects(Segment(C{0,0}, C{-2,0}, 0, 8*unit)),
                "retired invisible wall is absent from ray targets");
        require(world.rayWallIntersects(Segment(C{34,0}, C{7,unit-1}, 0, 0)) &&
                !world.rayWallIntersects(Segment(C{34,0}, C{8,0}, 0, 0)),
                "shop ray uses the shared half-open subpixel rectangle convention");
        require(randomCalls == creationCalls && world.allocatedCount == 1 && shop->artRevision == 1,
                "ray queries neither consume random values nor change shop revision");
    }
    downwell::InteractionPrompt prompt;
    double sourcePhase = 0;
    for (unsigned tick = 0; tick < 10000; ++tick) {
        const bool eligible = (tick % 71) < 30;
        if (eligible) {
            if (sourcePhase-2 < -0.00001) sourcePhase = 2;
            if (sourcePhase-5.1 <= 0.00001) sourcePhase += 0.3;
        } else {
            sourcePhase += 0.1;
            if (sourcePhase-2 > 0.00001) sourcePhase -= 2;
        }
        require(prompt.step(eligible),"finite prompt arithmetic");
        std::uint64_t bits = 0;
        std::memcpy(&bits, &sourcePhase, sizeof(bits));
        require(prompt.phase.mantissa == ((bits & 0xfffffffffffffULL) | 0x10000000000000ULL) &&
            prompt.phase.exponent == int((bits >> 52) & 0x7ff) - 1023,
            "interaction prompt matches source binary64 phase exactly");
        require(prompt.frame() == unsigned(sourcePhase),
            "interaction prompt preserves binary64 frame boundaries through approach/leave cycles");
    }
    for(bool eligible:{false,true}){
        double value=eligible?1.999995:1.900005;
        std::uint64_t bits;std::memcpy(&bits,&value,8);
        prompt.phase={(bits&0xfffffffffffffULL)|0x10000000000000ULL,int((bits>>52)&0x7ff)-1023};
        // Both comparisons are inside the runner's epsilon band: neither
        // clamp to two nor subtract two just because exact ordering differs.
        value+=eligible?0.3:0.1;std::memcpy(&bits,&value,8);
        require(prompt.step(eligible)&&prompt.phase.mantissa==((bits&0xfffffffffffffULL)|0x10000000000000ULL)&&
            prompt.phase.exponent==int((bits>>52)&0x7ff)-1023,"prompt comparison uses the runner epsilon band");
    }
    for (unsigned farewell = 0; farewell < 3; ++farewell) {
        downwell::ShopWorld world;
        unsigned call = 0;
        const unsigned lower[] = {100, 100, 102, 102, 0};
        const unsigned upper[] = {101, 103, 105, 105, 2};
        const unsigned values[] = {100, 101, 104, 105, farewell};
        auto* created = world.create(0, 0, [&](unsigned lo, unsigned hi) {
            require(call < 5 && lo == lower[call] && hi == upper[call],
                "source stock ranges precede scrShopAssignText's three-way choice");
            return values[call++];
        }, [&] { require(call == 4, "farewell uses a separate choose callback after stock"); ++call; return farewell; }, 4, 1);
        require(call == 5 && created->stock.items[2].upgrade == 105 &&
            created->farewellVariant == farewell, "all three creation-time farewell choices are retained");
    }
    using Feedback = downwell::ShopFeedback;
    {
        downwell::ShopWorld world;
        auto& sign = world.instances[0];
        sign.present = true; sign.x = 320; sign.y = 500;
        sign.prompt.phase = downwell::HudReal::integer(5);
        unsigned draws = 0;
        auto emit = [&](int sprite, unsigned frame, int x, int y) {
            require(sprite == 707 && frame == 5 && x == 320 && y == 480,
                "sign uses original sprite/frame and counter-relative anchor");
            ++draws;
        };
        downwell::drawShopPrompts(world, false, emit);
        sign.menu.speaking = true;
        downwell::drawShopPrompts(world, false, emit);
        sign.menu.speaking = false;
        downwell::drawShopPrompts(world, true, emit);
        sign.present = false;
        downwell::drawShopPrompts(world, false, emit);
        require(draws == 1, "speaking, criminal and retired-shop prompt suppression");
    }
    using Effect = downwell::ShopInteraction::Effect;
    Feedback feedback;
    downwell::ShopInventory stock;
    const Effect replies[] = {Effect::welcome, Effect::hello, Effect::hoho,
        Effect::poor, Effect::question, Effect::what, Effect::huh, Effect::thank};
    const unsigned sounds[] = {101, 95, 96, 100, 98, 102, 97, 99};
    for (unsigned i = 0; i < 8; ++i) {
        feedback.beginStep();
        feedback.apply(replies[i], 1, stock);
        require(feedback.soundCount == 1 && feedback.sounds[0].resource == sounds[i] &&
            feedback.sounds[0].priority == 90 && feedback.sounds[0].channel == Feedback::Channel::merchant &&
            feedback.message != Feedback::Message::none, "source merchant reply resource/channel mapping");
    }
    feedback.confused = 2;
    feedback.beginStep(); feedback.apply(Effect::opened, 1, stock);
    require(feedback.confused == 2 && !feedback.thankful && !feedback.goodbye &&
        !feedback.resetKeeperImage && feedback.soundCount == 0,
        "opening must not invent a confusion clear or image reset");
    feedback.apply(Effect::purchased, 1, stock);
    require(feedback.itemPresent[0], "only exhausted stock removes case contents");
    feedback.beginStep();
    feedback.apply(Effect::moveRight, 1, stock); feedback.apply(Effect::moveLeft, 1, stock);
    feedback.apply(Effect::browse, 1, stock); feedback.apply(Effect::cancel, 1, stock);
    require(feedback.soundCount == 4 && feedback.sounds[0].resource == 109 &&
        feedback.sounds[1].resource == 109 && feedback.sounds[2].resource == 107 &&
        feedback.sounds[3].resource == 108 && feedback.sounds[3].channel == Feedback::Channel::ui,
        "direction, browse and cancel sounds retain order on UI channel");
    for (unsigned i = 0; i < Feedback::soundCapacity; ++i)
        feedback.apply(Effect::moveRight, 1, stock);
    require(feedback.overflow && feedback.soundCount == Feedback::soundCapacity,
        "feedback capacity failure is explicit, never out-of-bounds");
    downwell::RunSession run;
    downwell::CurrencyAccount money;
    money.currency = 1000;
    unsigned draws = 0;
    auto range = [&](unsigned lo, unsigned) { ++draws; return lo + (draws % 4 == 2 ? 1 : 0); };
    auto* shop = run.shops.create(5, 0, range, [&] { return range(0,2); }, 4, 1);
    require(shop && draws == 5 && shop->farewellVariant == 0,
        "registration consumes stock rolls followed by one farewell choice");
    unsigned fixtures = 0;
    downwell::drawShopFixtures(run.shops, [&](int sprite, int frame, int x, int y) {
        const int expectedSprite[] = {480, 481, 482, 482, 482, 152, 143, 151};
        const int expectedX[] = {5, 69, 50, 69, 88, 50, 69, 88};
        require(fixtures < 8 && sprite == expectedSprite[fixtures] && frame == (fixtures < 5 ? 0 : 1) &&
            x == expectedX[fixtures] && y == (fixtures < 2 ? 0 : fixtures < 5 ? -9 : -8),
            "fixture draw stream preserves original IDs, positions and creation order");
        ++fixtures;
    });
    require(fixtures == 8 && run.shops.fixtureRevision == 1, "registration invalidates fixture rows once");
    fixtures = 0;
    downwell::drawShopKeepers(run.shops, 1, [&](int sprite, unsigned frame, int x, int y) {
        require(sprite == 485 && frame == 0 && x == 23 && y == 0,
            "merchant drawing uses recovered child anchor and current animation");
        ++fixtures;
    });
    require(fixtures == 1, "merchant is a separate moving-object draw");
    fixtures = 0;
    downwell::drawShopKeepers(run.shops, 3, [&](int sprite, unsigned frame, int x, int y) {
        require(fixtures < 2 && sprite == (fixtures ? 725 : 485) && frame == 0 &&
                x == 23 && y == (fixtures ? -6 : 0),
                "Aquifer keeper draws its bubble over its own sprite");
        ++fixtures;
    });
    require(fixtures == 2, "Aquifer keeper and bubble both draw");
    shop->children.table=1;shop->children.cases[1]=2;shop->children.keeper=3;
    unsigned tables=0,cases=0,keepers=0;
    downwell::drawShopFixtures(run.shops,[&](int sprite,int,int,int){tables+=sprite==481;cases+=sprite==482;});
    downwell::drawShopKeepers(run.shops,3,[&](int,unsigned,int,int){++keepers;});
    require(tables==0&&cases==2&&keepers==0,"registered children do not have compact Draw duplicates");
    shop->children.table=shop->children.cases[1]=shop->children.keeper=0;
    require(run.shops.playerSolidAt(39, 0) && run.shops.playerSolidAt(98, 7) &&
        !run.shops.playerSolidAt(38, 0) && !run.shops.playerSolidAt(99, 7),
        "table uses cropped solid mask, not full artwork bounds");
    require(run.shops.playerSolidAt(41, -18) && run.shops.playerSolidAt(58, -1) &&
        !run.shops.playerSolidAt(40, -18) && !run.shops.playerSolidAt(59, -1),
        "glass case uses 18x18 mask and leaves one-pixel gaps between cases");
    require(run.shops.playerSolidAt(-3, 0) && run.shops.playerSolidAt(12, 15) &&
        !run.shops.playerSolidAt(-4, 0), "counter child uses full invisible-wall mask");
    require(run.shops.playerLanding(50, -100, 1000) == -26 &&
        run.shops.playerLanding(50, -25, 1000) == -8,
        "landing chooses case top before table, skipping tops already above the player");
    for (int shopX : {0, -45}) {
        downwell::ShopWorld fallingWorld;
        fallingWorld.create(shopX, 100, range, [&] { return range(0,2); }, 4, 1);
        PlayerMotion falling(false, 1000);
        falling.configureLandingResolver([](void* opaque, int x, int minimumY) {
            return static_cast<downwell::ShopWorld*>(opaque)->playerLanding(x, minimumY, 1000);
        }, &fallingWorld);
        for (unsigned i = 0; i < 120 && !falling.grounded(); ++i) falling.step({});
        require(falling.grounded() && falling.offsetY() == (shopX == 0 ? 92 : 74),
            "shared player lands on invisible wall or case at recovered top");
    }
    PlayerMotion player;
    unsigned greetings = 0;
    auto tick = [&](bool fire, bool left = false, bool right = false, bool cancel=false) {
        downwell::Input input; input.fire = fire; input.left = left; input.right = right;
        input.cancel=cancel;
        player.step(input, run.shops.noControl, false, run.shops.interactable);
        run.shops.observePlayer(player.offsetX(), player.offsetY(),
            player.grounded(), player.speedXFixed());
        int facing = player.facing();
        run.shops.step(input, player.offsetX(), player.offsetY(), false, false,
            facing, money, [&] { ++greetings; return 1u; },
            [&](unsigned id) { run.consumables.grant(id, money); },
            [](auto&, auto) {});
    };
    tick(false); // Publish eligibility for the next player Begin Step.
    require(run.shops.interactable, "stationary grounded mask overlap is eligible");
    tick(true);
    require(shop->menu.active && run.shops.noControl && player.grounded() &&
        money.currency == 1000 && greetings == 1, "opening consumes press without jumping or buying");
    require(!run.shops.input.confirm&&run.shops.previous.fire,
        "later registered parents borrow the compact parent's consumed confirmation");
    tick(true);
    require(money.currency == 1000, "held confirmation does not purchase");
    require(shop->feedback.soundCount == 0 && !shop->feedback.resetKeeperImage,
        "presentation requests expire instead of replaying while input is held");
    tick(false); tick(true);
    require(money.currency == 700 && run.consumables.pending[0] == 1 &&
        shop->stock.items[0].remaining == 0, "fresh confirmation purchases into run queue");
    require(!shop->feedback.storedItem[0] && !shop->feedback.itemPresent[0] &&
        shop->feedback.itemPresent[1] && shop->feedback.thankful == 1 &&
        shop->feedback.resetKeeperImage && shop->feedback.soundCount == 2 &&
        shop->feedback.sounds[0].resource == 104 && shop->feedback.sounds[1].resource == 105 &&
        shop->feedback.sounds[1].priority == 50,
        "purchase removes only purchased contents and retains ordered merchant/UI feedback");
    require(run.shops.fixtureRevision == 1, "purchase must not dirty unchanged furniture");
    require(shop->artRevision == 2, "purchase invalidates cached contents once");
    fixtures = 0;
    downwell::drawShopFixtures(run.shops, [&](int sprite, int, int, int) {
        require(sprite != 152, "purchased item disappears from shared drawing stream");
        ++fixtures;
    });
    require(fixtures == 7, "only purchased item disappears, not its case");
    require(run.shops.playerSolidAt(50, -10), "sold case remains physically solid");
    tick(false, true); // First item -> Leave; locked player stays still.
    require(shop->menu.cursor == 0 && player.offsetX() == 0, "menu navigation does not move player");
    tick(true);
    require(!run.shops.noControl && !shop->menu.active, "Leave unlocks world controls");
    require(shop->feedback.goodbye == 1 && shop->feedback.resetKeeperImage &&
        shop->feedback.message == downwell::ShopFeedback::Message::thank,
        "thanked exit requests keeper goodbye and rising text");
    tick(false); tick(true);
    require(shop->menu.active && shop->stock.items[0].remaining == 0, "reentry retains sold stock");
    require(shop->farewellVariant == 0, "exit and reentry do not reroll farewell text");
    require(shop->feedback.goodbye == 0 && shop->feedback.thankful == 0 &&
        !shop->feedback.itemPresent[0], "opening clears keeper thanks/goodbye without respawning contents");
    tick(false,false,false,true);
    require(!shop->menu.active&&!run.shops.noControl&&
        shop->feedback.soundCount==1&&shop->feedback.sounds[0].resource==108,
        "independent Cancel exits the live Shop and emits source UI cancel feedback");
    using World = downwell::ShopWorld;
    require(World::meets(*shop, -8, -8) && !World::meets(*shop, -9, -8) &&
        World::meets(*shop, 8, 12) && !World::meets(*shop, 9, 12), "inclusive source mask edges");
    run.shops.observePlayer(0, 0, true, 1);
    require(!run.shops.interactable, "horizontal movement disallows interaction");
    for (unsigned i = 1; i < World::capacity; ++i)
        require(run.shops.create(100, 0, range, [&] { return range(0,2); }, 4, 1), "bounded registration succeeds");
    const unsigned before = draws;
    require(!run.shops.create(100, 0, range, [&] { return range(0,2); }, 4, 1) && draws == before,
        "exhaustion is explicit and consumes no RNG");
    run.shops.endStep(320);
    require(shop->present, "retirement boundary is strict");
    run.shops.endStep(321);
    require(!shop->present, "offscreen shop retires at source threshold");
    require(!shop->wallPresent && run.shops.playerSolidAt(50, -10) && shop->allocated,
        "invisible wall retires separately; tables/cases survive counter retirement");
    run.reset();
    require(!run.shops.noControl && !run.shops.interactable &&
        !run.shops.previous.fire && !run.shops.instances[0].present &&
        run.consumables.pending[0] == 0, "new run clears shops, edges, locks and deferred grants");
    std::puts("Shop world ownership, player input ordering and purchase lifecycle passed");
}

#include <type_traits>
// Host replay of the recorded slice routes (.inputs and .states, and an
// .end record for catacomb routes).
//   build/amiga-world-one-replay-test <rooms> <objects> <patterns> <route base> [catacomb patterns]
// replays the tape through the shipping world and checks every recorded
// witness, in seconds rather than an emulator run.
//   DOWNWELL_REPLAY_RECORD=1   write witnesses from the replay
//   DOWNWELL_REPLAY_UNOWNED=1  the shipping configuration: no collision
//                              owner, the world owns objDitherAbove
//   DOWNWELL_REPLAY_SOUNDS=<f> write the replay's sound requests
//   DOWNWELL_REPLAY_DRAWS=<f>  write each frame's gameplay draw list
//   DOWNWELL_SLICE_HARD=1      the hard-mode routes' run style
//   DOWNWELL_REPLAY_PROMOTION=1 compose every promoted frame's controller
//                              surface with all gems and partitioned (the
//                              sprite suffix above it); the final pixels
//                              must match
// tools/compare-world-one-ownership.sh requires both ownership modes to give
// the same sounds, draw lists and effect-surface producers.
#define main scene_runtime_test_main
#include "AmigaSceneRuntimeTest.cpp"
#undef main
#include "platform/amiga/AmigaGameplayDrawList.h"
#include <sstream>
#include "core/CurrencySmokeComposition.h"

int amigaBlitterDrawPlanarMasked(const UBYTE*,const UBYTE*,UWORD,UWORD,UWORD,UBYTE*,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD,int){return 0;}
int amigaBlitterClearPlanar(UBYTE*,UWORD,UWORD){return 0;}
int amigaBlitterSolidRect(UBYTE*,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD){return 0;}

static void replaySlice(const char* roomPath, const char* objectPath, const char* patternPath,
                        const std::string& base, const char* catacombPath) {
    const bool worldTwo=catacombPath!=nullptr;
    auto rb=readFile(roomPath),ob=readFile(objectPath),pb=readFile(patternPath);
    auto catacombPatterns=worldTwo?readFile(catacombPath):std::vector<std::uint8_t>{};
    downwell::RoomPack rooms(rb.data(),rb.size());
    downwell::ObjectPack objects(ob.data(),ob.size());
    downwell::BuilderPatternPack patterns(pb.data(),pb.size());
    downwell::PackedRoom room;require(rooms.findRoom(11,room),"replay room");
    // The unowned draw order's depth table is instance_create's depth.
    for(std::uint32_t i=0;i<objects.objectCount();++i){
        downwell::PackedObject o;require(objects.object(i,o),"replay object");
        if((o.objectId>=111&&o.objectId<=119&&o.objectId!=114)||
           (worldTwo&&(o.objectId==120||downwell::catacombFlier(o.objectId)||o.objectId==126)))
            require(downwell::enemyDrawDepth(o.objectId)==o.creationDepth,"enemy draw depth matches the object pack");
    }
    const bool owned=!std::getenv("DOWNWELL_REPLAY_UNOWNED");
    auto sb=readFile("generated/downwell-sprites.dwsc");
    static std::unique_ptr<downwell::SpriteCollisionPack> sprites;
    sprites.reset(new downwell::SpriteCollisionPack(sb.data(),sb.size()));
    static decltype(downwell::makeCollisionOwner(objects,*sprites)) owner;
    static std::unique_ptr<AmigaPortRuntime> gamePointer;
    if(owned){
        owner=downwell::makeCollisionOwner(objects,*sprites,{},{},&rooms,
            downwell::GameplayCollisionOwner::Ownership::nativeScenery,true,true,false);
        require(owner->valid()&&owner->declareExternalCollisionBackend(),"replay owner");
        gamePointer.reset(new AmigaPortRuntime(300,false,1201-176,true,
            owner->enemyBinding(),owner->breakableBinding(),owner->playerBinding(),nullptr,&rooms,
            GameplayWorld::PlayerBirthTiming::authoredRoom));
        require(gamePointer->effectsSucceeded()&&owner->attach(*gamePointer),"replay owner attaches");
    }else{
        gamePointer.reset(new AmigaPortRuntime(300,false,1201-176,true,{},{},{},nullptr,&rooms,
            GameplayWorld::PlayerBirthTiming::authoredRoom));
        require(gamePointer->bindOwnedDitherAbove(),"replay world owns objDitherAbove");
    }
    auto& game=*gamePointer;
    game.configureCompactAreaTitles(downwell::area_titles::entries,downwell::area_titles::count,"english");
    require(game.configureCompactShopSpeech(downwell::shop_speech::entries,downwell::shop_speech::count,"english"),
        "replay merchant speech strings");
    game.initializeEntryInput(false);
    std::unique_ptr<downwell::GameplayEncounterSession> session;
    if(owned){
        session.reset(new downwell::GameplayEncounterSession(game,*owner));
        require(session->start(),"replay encounter session");
    }
    LiveSceneWorld live(patterns,objects);
    live.bind(game,rooms,room);
    if(std::getenv("DOWNWELL_SLICE_HARD")){
        require(game.beginRun(0,true),"hard-mode replay begins the run");
        live.builder.applyRunStyle(0,true);
    }
    // DOWNWELL_REPLAY_SOUNDS=<path>: the replay's sound requests, in the
    // slice's log format, for comparing ownership modes.
    std::unique_ptr<downwell_test::SoundRequestLog> sounds;
    if(const char* path=std::getenv("DOWNWELL_REPLAY_SOUNDS"))sounds.reset(new downwell_test::SoundRequestLog(path));
    game.soundRequests().clear();
    bool resultsBank=false;
    auto drainSounds=[&]{
        if(!sounds){game.soundRequests().clear();return;}
        resultsBank=resultsBank||(game.deathResults().active&&!game.exitDither().active);
        const bool clearBank=(game.levelResultRequested()||game.levelClearActive())&&!game.nextLevelRequested();
        sounds->banks(game.soundRequests().tick(),"run",clearBank?"clear":resultsBank?"results":"none");
        sounds->drain(game.soundRequests(),game.soundVoices());
    };
    // The shipping gameplay CPU bank, as DownwellAmiga.cpp collects from it.
    auto art=readFile("generated/amiga-cavern.dwap");
    static AmigaActorFrames frames;require(frames.prepare(art.data(),art.data()+art.size()),"replay actor frames");
    std::unique_ptr<std::ofstream> draws;
    if(const char* path=std::getenv("DOWNWELL_REPLAY_DRAWS"))draws.reset(new std::ofstream(path));
    static AmigaGameplayDrawList list;
    static downwell::EffectMaskAssets effects;require(effects.bind(art.data(),art.size()),"replay effect assets");
    const bool promotionCheck=std::getenv("DOWNWELL_REPLAY_PROMOTION")!=nullptr;
    static AmigaGameplayDrawList promotion;
    static downwell::CurrencySmokeComposition allGems,partitioned;
    unsigned promotionFrames=0,partialFrames=0,titleFrames=0;
    const auto visitCompactShades=[&](auto emit){
        for(unsigned i=0;i<game.enemyCount();++i){
            const auto& e=game.enemyAt(i);
            if(e.active&&e.awake&&e.castsShade())emit(std::int32_t(240+e.x),std::int32_t(176+e.y));
        }
        unsigned end;
        const auto* bones=game.compactBones(end);
        for(unsigned i=0;i<end;++i)
            if(bones[i].live)emit(std::int32_t(240+bones[i].shot.x),std::int32_t(176+bones[i].shot.y));
    };
    auto checkPromotion=[&]{
        if(!promotionCheck||game.levelResultRequested()||game.levelClearActive()||game.dead())return;
        if(game.levelNumbers()&&game.levelNumbers()->size()){++titleFrames;return;}
        const int vx=160+game.cameraOffsetX(),vy=34+game.cameraOffsetY();
        require(promotion.collect(game,art.data(),art.data()+art.size(),vx,vy,true,&frames),"promotion collect");
        const unsigned first=promotion.count;
        const bool hardware=game.gemSlotEnd()&&promotion.promoteCurrency(game,vx,vy,effects,frames);
        if(!hardware)require(promotion.count==first,"failed promotion leaves the actor list");
        using Real=downwell::Fixed16;
        const downwell::EffectSurfacePlacement::View view{Real::fromInteger(vx),Real::fromInteger(vy),
            Real::fromInteger(160),Real::fromInteger(284)};
        downwell::CurrencySmokeComposition::Settings settings;settings.noControl=game.shops().noControl;
        const auto compose=[&](downwell::CurrencySmokeComposition& target,bool split){
            bool shades=true;
            require(target.prepareWithSurfaceProducers([&](auto emit){
                for(unsigned i=game.gemSlotEnd();i>(split?promotion.currencyRasterFirst:0);--i){
                    const auto& gem=game.gemAt(i-1);
                    if(gem.active&&gem.motion.lifetime.visible())
                        emit(gem.large,gem.motion.animation.frame(),std::int32_t(240+gem.x),std::int32_t(176+gem.y));
                }
            },game.smokeEffects(),effects,view,settings,[&](auto emit){
                return game.visitRegisteredEffectSurfaces(effects,view,emit);
            },[](auto){return true;},[&](auto emit){
                visitCompactShades(emit);
                shades=game.visitRegisteredEnemyShades([&](Real x,Real y){emit(x,y);return true;});
            },[](Real n,std::int32_t& out){out=Real::roundQ16(n.v);return true;})&&shades,"promotion composition");
        };
        if(!hardware)return;
        ++promotionFrames;
        compose(allGems,false);compose(partitioned,true);
        for(unsigned i=first;i<promotion.count;++i){const auto& bob=promotion.actors[i];
            const auto& a=*effects.currency(bob.sprite==134,bob.frame);
            partitioned.surface().add(
                {{a.mask.data,a.mask.bytes,a.mask.width,a.mask.height,a.mask.stride},a.low,a.high},
                bob.x-downwellPlayfieldX-a.originX,bob.y-a.originY);
        }
        static std::vector<std::uint8_t> expected(256*284),actual(256*284);
        std::fill(expected.begin(),expected.end(),0);std::fill(actual.begin(),actual.end(),0);
        const auto render=[](const downwell::PaletteEffectSurface<>& surface,std::vector<std::uint8_t>& out){
            surface.visit([&](unsigned x,unsigned y,std::uint16_t a,std::uint16_t low,std::uint16_t high){
                for(unsigned b=0;b<16;++b){const std::uint16_t bit=std::uint16_t(0x8000u>>b);
                    if(a&bit)out[y*256+x+b]=std::uint8_t(1+unsigned(bool(low&bit))+2*unsigned(bool(high&bit)));}
            });
        };
        render(allGems.surface(),expected);render(partitioned.surface(),actual);
        if(expected!=actual){
            std::cout<<"PROMOTION mismatch at tick "<<game.tick()<<" suffix="<<promotion.currencySpriteCount<<" corpses="<<game.compactCorpses().size()
                <<" debris="<<game.compactDebris().size()<<" smoke="<<game.smokeEffects().size()<<" surfaces:";
            game.visitRegisteredEffectSurfaces(effects,view,[&](const downwell::EffectMaskAssets::Asset& a,auto,auto){
                std::cout<<' '<<a.mask.width<<'x'<<a.mask.height;return true;});
            std::cout<<std::endl;
            std::exit(1);
        }
        if(promotion.currencyRasterRequired)++partialFrames;
    };
    auto logDraw=[&]{
        // DownwellAmiga.cpp shows the clear scene instead of gameplay.
        if(!draws||game.levelResultRequested()||game.levelClearActive())return;
        const int vx=160+game.cameraOffsetX(),vy=34+game.cameraOffsetY();
        const bool ok=list.collect(game,art.data(),art.data()+art.size(),vx,vy,!game.dead(),&frames);
        require(ok,"replay gameplay draw list");
        *draws<<game.tick()<<' '<<ok<<' '<<list.count;
        for(unsigned i=0;i<list.count;++i){const auto& a=list.actors[i];
            *draws<<' '<<a.sprite<<':'<<a.frame<<':'<<a.x<<':'<<a.y<<':'<<a.flip;}
        {
            // The controller effect-surface producers DownwellAmiga.cpp uses.
            using Real=downwell::Fixed16;
            const downwell::EffectSurfacePlacement::View view{Real::fromInteger(vx),Real::fromInteger(vy),
                Real::fromInteger(160),Real::fromInteger(284)};
            *draws<<" S";
            const auto real=[](auto n){
                if constexpr(std::is_same_v<decltype(n),std::int32_t>)return Real::fromInteger(n);
                else return n;
            };
            const bool good=game.visitRegisteredEffectSurfaces(effects,view,[&](const downwell::EffectMaskAssets::Asset& a,auto px,auto py){
                // Whole-pixel emissions print as the reals they stand for.
                const Real x=real(px),y=real(py);
                *draws<<' '<<(a.low?a.low-art.data():-1)<<':'<<a.originX<<':'<<a.originY<<':'<<x.v<<':'<<y.v;return true;});
            *draws<<(good?" ok":" FAIL")<<" H";
            visitCompactShades([&](auto x,auto y){*draws<<' '<<x<<','<<y;});
            const bool shades=game.visitRegisteredEnemyShades([&](Real x,Real y){*draws<<" r"<<x.v<<','<<y.v;return true;});
            *draws<<(shades?" ok":" FAIL")<<" T"<<(game.levelNumbers()?int(game.levelNumbers()->size()):-1)
                <<" C"<<game.compactCorpses().size()<<" D"<<game.compactDebris().size()<<" M"<<game.smokeEffects().size()
                <<" R"<<(game.registeredSmoke()?int(game.registeredSmoke()->size()):-1)<<'/'<<(game.registeredCorpses()?int(game.registeredCorpses()->size()):-1)
                <<'/'<<(game.timeShardInstances()?int(game.timeShardInstances()->size()):-1);
        }
        if(game.hasRoomActorDraw()){
            *draws<<" |";
            game.visitRoomActorsReadOnly([&](GameplayWorld::DrawActor kind,downwell::InstanceHandle key,downwell::RunnerImageValue depth){
                std::int32_t d=0;depth.promoted().roundPixel(d);
                int index=-1;
                if(kind==GameplayWorld::DrawActor::enemy){if(const auto* e=game.resolveEnemyLifetime(key))index=int(e->lifetimeId)*1000+e->objectId;}
                if(kind==GameplayWorld::DrawActor::bullet){if(const auto* b=game.resolveBulletLifetime(key))index=int(b-&game.bulletAt(0));}
                *draws<<' '<<int(kind)<<'@'<<d<<'#'<<index;return true;});
        }
        *draws<<'\n';
    };
    const auto tape=readFile((base+".inputs").c_str());
    std::vector<std::string> witnesses;
    const bool record=std::getenv("DOWNWELL_REPLAY_RECORD")!=nullptr;
    std::ofstream recorded;
    if(record){
        recorded.open(base+".states");
        require(bool(recorded),"open replay witness output");
    }else{
        std::ifstream in(base+".states");
        require(bool(in),"open replay witnesses");
        std::string line;while(std::getline(in,line))witnesses.push_back(line);
    }
    std::size_t t=0,w=0;
    auto check=[&]{
        std::ostringstream state;
        state<<game.tick()<<' '<<game.runStage().level<<' '<<game.player().offsetXFixed()<<' '<<game.player().offsetYFixed()
            <<' '<<game.health()<<' '<<game.randomDrawCount()<<' '<<game.currency()
            <<' '<<game.shops().noControl<<' '<<game.compactShopSpeechLive();
        if(record){recorded<<state.str()<<'\n';++w;return;}
        if(w>=witnesses.size()||state.str()!=witnesses[w]){
            if(draws)draws->flush();
            if(sounds)sounds->flush();
            std::cout<<"REPLAY first divergence at witness "<<w<<" (tape byte "<<t<<"): replay="<<state.str()
                <<" recorded="<<(w<witnesses.size()?witnesses[w]:std::string("<none>"))<<std::endl;
            std::exit(1);
        }
        ++w;
    };
    unsigned enemyPeak=0,bulletPeak=0,breakablePeak=0,gemPeak=0;
    auto frameStep=[&](auto&& step){
        enemyPeak=std::max(enemyPeak,game.enemyCount());bulletPeak=std::max(bulletPeak,game.bulletSlotEnd());
        breakablePeak=std::max(breakablePeak,game.breakableSlots());gemPeak=std::max(gemPeak,game.gemSlotEnd());
        if(!session){step();drainSounds();logDraw();checkPromotion();return;}
        downwell::GameplayEncounterSession::Frame frame(*session);
        require(frame.valid()&&frame.sampleInput(downwell::unpackReplayInput(std::uint8_t(tape[t-1]))),"replay frame samples input");
        step();
        drainSounds();
        require(frame.beginDraw(true),"replay frame draws");
        logDraw();checkPromotion();
        require(frame.finish(),"replay frame completes");
    };
    // W1.20: without the owner the world births objEnterDither 73 with the
    // player. Its y falls 16 per Step from view_yview and alarm 0 destroys
    // it at the 120th update; the owned world keeps it in its own store.
    unsigned entrySteps=0;std::int32_t entryY=0;
    auto entryBorn=[&]{
        const auto* e=game.compactEntryDither();
        if(owned){require(!e,"the owned world keeps no compact entry wipe");return;}
        require(e&&e->alarm0==120&&e->y.roundPixel(entryY),"room load births the entry wipe");
        entrySteps=0;
    };
    auto entryStep=[&]{
        if(owned||entrySteps>=120)return;
        const auto* e=game.compactEntryDither();++entrySteps;std::int32_t y;
        if(entrySteps==120){require(!e,"alarm 0 destroys the entry wipe");return;}
        require(e&&e->alarm0==int(120-entrySteps)&&e->y.roundPixel(y)&&y==entryY+16*int(entrySteps),
            "the entry wipe falls 16 per Step");
    };
    entryBorn();
    const unsigned roomsToReplay=worldTwo?6:3;
    for(unsigned roomIndex=1;roomIndex<=roomsToReplay&&t<tape.size();++roomIndex){
        while(t<tape.size()&&!game.levelResultRequested()&&!game.dead()){
            check();
            const auto packed=std::uint8_t(tape[t++]);
            frameStep([&]{game.step(packed);});
            entryStep();
            require(game.effectsSucceeded()&&game.generationSucceeded(),"replay gameplay step");
        }
        if(game.dead()){
            if(worldTwo)require(game.runStage().area==2,"world-two death occurs in the catacombs");
            while(t<tape.size()){const auto packed=std::uint8_t(tape[t++]);frameStep([&]{game.step(packed);});}
            break;
        }
        if(worldTwo&&t==tape.size()&&!game.levelResultRequested()){
            require(game.runStage().area==2,"world-two route reaches the catacombs");
            break;
        }
        bool heart=false;require(game.enterLevelClear(0,heart),"replay Result Create");
        // AmigaUpgradeScene: left/right press edges against the previous
        // frame's input, the last gameplay frame's included.
        auto previous=t?downwell::unpackReplayInput(std::uint8_t(tape[t-1])):downwell::Input{};
        while(t<tape.size()&&!game.nextLevelRequested()){
            check();
            const auto input=downwell::unpackReplayInput(std::uint8_t(tape[t++]));
            const bool left=input.left&&!previous.left,right=input.right&&!previous.right;previous=input;
            bool fire=input.fire;
            frameStep([&]{require(game.stepLevelClear(fire,left,right,heart,[](auto,unsigned){}),"replay Result Step");});
        }
        if(roomIndex<roomsToReplay&&game.nextLevelRequested()){
            if(!worldTwo){previous={};previous.fire=true;}
            require(game.prepareNextLevel(previous,300),"replay next level");
            if(worldTwo&&roomIndex==3){
                patterns=downwell::BuilderPatternPack(catacombPatterns.data(),catacombPatterns.size());
                require(patterns.valid(),"replay catacomb patterns");
                art=readFile("generated/amiga-catacomb.dwap");
                require(frames.prepare(art.data(),art.data()+art.size())&&
                    effects.bind(art.data(),art.size()),"replay catacomb actor frames");
            }
            live.bind(game,rooms,room,true);
            entryBorn();
            if(worldTwo&&roomIndex==3){
                std::cout<<"CATACOMB UPGRADES";
                for(unsigned id=0;id<=downwell::UpgradeInventory::highestId;++id)
                    if(game.upgrades().levels[id])std::cout<<' '<<id<<':'<<unsigned(game.upgrades().levels[id]);
                std::cout<<'\n';
            }
            if(worldTwo)std::cout<<"ARRIVAL "<<game.runStage().area<<' '<<game.runStage().level
                <<' '<<game.tick()<<' '<<game.health()<<' '<<game.randomDrawCount()<<' '<<game.upgrades().count<<'\n';
        }else if(worldTwo&&roomIndex==roomsToReplay&&game.nextLevelRequested()){
            require(game.stopBeforeNextArea(),"replay aquifer handoff");
        }
    }
    if(worldTwo){
        std::ostringstream endpoint;
        endpoint<<game.runStage().area<<' '<<game.runStage().level<<' '<<game.tick()<<' '
            <<game.health()<<' '<<game.randomDrawCount()<<' '<<game.currency()<<' '
            <<game.upgrades().count<<' '<<game.hardMode();
        if(record){
            std::ofstream end(base+".end");
            end<<endpoint.str()<<'\n';
            require(bool(end),"write world-two endpoint");
        }else{
            std::ifstream end(base+".end");
            std::string expected;
            require(bool(std::getline(end,expected))&&expected==endpoint.str(),"world-two endpoint matches");
        }
    }
    if(sounds){
        sounds->flush();
        if(const char* route=std::getenv("DOWNWELL_REPLAY_SOUND_ROUTE")){
            std::string reason;
            if(!sounds->matchesExpectation(route,reason)){
                std::cerr<<reason<<'\n';
                std::exit(1);
            }
            require(!sounds->dropped(),"replay sound request ring has no drops");
        }
    }
    if(promotionCheck){
        std::cout<<"PROMOTION "<<promotionFrames<<" exact frames ("<<partialFrames<<" over retained raster currency); "
            <<titleFrames<<" title frames skipped"<<std::endl;
    }
    std::cout<<"REPLAY "<<(owned?"owned":"unowned")<<" matched "<<w<<" witnesses over "<<t<<" of "<<tape.size()
        <<" inputs; tick="<<game.tick()<<" area="<<game.runStage().area<<" level="<<game.runStage().level
        <<" hp="<<game.health()<<" draws="<<game.randomDrawCount()
        <<" terrain-peak="<<nativeTerrainPeak<<" run-peak="<<nativeRunPeak<<" enemy-peak="<<enemyPeak<<" bullet-peak="<<bulletPeak<<" breakable-peak="<<breakablePeak<<" gem-peak="<<gemPeak<<std::endl;
    require((record?bool(recorded):w==witnesses.size())&&t==tape.size(),"replay consumes the whole route");
}


int main(int argc, char** argv) {
    if(argc!=5&&argc!=6){std::fprintf(stderr,"usage: %s rooms objects patterns route-base [catacomb-patterns]\n",argv[0]);return 2;}
    replaySlice(argv[1],argv[2],argv[3],argv[4],argc==6?argv[5]:nullptr);
    return 0;
}

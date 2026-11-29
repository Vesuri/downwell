#include "core/GameplayWorld.h"
#include "core/GameplayCollisionOwner.h"
#include "CollisionOwnerFixture.h"
#include "core/CurrencyHomingMath.h"
#include "core/PortableAtan.h"
#include "../../generated/downwell-area-titles.h"
#include <cassert>
#include <memory>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>
// The registered flash ball's binary64 Create (narrow, jitter, narrow), the
// oracle for the world-two burst children; the compact owner is Q16.
template<class Random> static bool flashOracle(downwell::FlashBallEffect& child,downwell::MotionBinary64 x,
    downwell::MotionBinary64 y,Random& random){
    using downwell::MotionBinary64;
    if(!child.x.assign(x)||!child.y.assign(y))return false;
    auto jx=child.x.promoted();
    if(!jx.add(MotionBinary64::fromInteger(int(random.irandomSmall(4))-2))||!child.x.assign(jx))return false;
    auto jy=child.y.promoted();
    return jy.add(MotionBinary64::fromInteger(int(random.irandomSmall(4))-2))&&child.y.assign(jy);
}
static std::vector<unsigned char> load(const char* path){
    std::ifstream input(path,std::ios::binary);return {std::istreambuf_iterator<char>(input),{}};
}
template<class World,class Kills> void check(World& world,Kills kills,unsigned failure){
    const auto before=world.runCombo().state.count;const auto killed=kills();
    unsigned calls=0;bool noKill=true;
    struct Audio {
        unsigned& calls;unsigned failure;
        bool isPlaying(int id,bool& result){assert(id==0);++calls;result=true;return failure!=1;}
        bool stop(int id){assert(id==0&&calls==1);++calls;return failure!=2;}
    } audio{calls,failure};
    const bool okay=world.recordEnemyDeath(true,audio,[&]{
        assert(kills()==killed+1&&calls==2);++calls;noKill=false;return failure!=3;
    },[&]{assert(!noKill&&calls==3);++calls;return failure!=4;
    },[&]{assert(calls==4);++calls;return failure!=5;});
    assert(okay==(failure==0)&&world.effectsSucceeded()==okay&&
        world.runCombo().state.count==before+1&&kills()==killed+(failure&&failure<3?0:1)&&
        calls==(failure?failure:5));
}
template<class World,class Kills> void checkOwnedAchievement(World& world,Kills kills,unsigned failure){
    assert(world.noKillAchievement());const auto before=kills();unsigned calls=0;
    struct Audio {
        unsigned& calls;unsigned failure;
        bool isPlaying(int id,bool& result){assert(id==0);++calls;result=true;return failure!=1;}
        bool stop(int id){assert(id==0&&calls==1);++calls;return failure!=2;}
    } audio{calls,failure};
    const bool okay=world.recordEnemyDeath(true,audio,[&]{
        assert(kills()==before+1&&!world.noKillAchievement()&&calls==2);++calls;return failure!=3;
    },[&]{assert(!world.noKillAchievement()&&calls==3);++calls;return failure!=4;});
    assert(okay==(failure==0)&&world.effectsSucceeded()==okay&&
        world.noKillAchievement()==(failure==1||failure==2)&&
        kills()==before+(failure==1||failure==2?0:1)&&calls==(failure?failure:4));
}
template<class World> void checkCue(World& world,unsigned failure,bool ending=false,bool changeArea=false,bool musicPlaying=false){
    using namespace downwell;
    const_cast<RunStage&>(world.runStage()).area=ending?5:1;
    bool firstLand=false;int bgm=10;unsigned calls=0;
    std::vector<int> trace;
    auto operation=[&](int tag){trace.push_back(tag);return ++calls!=failure;};
    struct Audio {
        decltype(operation)& op;bool& firstLand;bool ending,musicPlaying;
        bool isPlaying(int id,bool& playing){
            assert(firstLand);playing=id==186||id==900||(ending&&id==10)||(musicPlaying&&id==20);
            return op(id==186?2:id==0?7:id==900?12:5);
        }
        bool stop(int id){assert(id==186||id==10);return op(id==186?3:13);}
        bool setGain(int id,AudioLevel gain,unsigned time){
            assert((id==20||id==900)&&gain==downwell::audio_level::one&&!time);
            return op(id==20?6:10);
        }
        bool play(int id,int priority,bool loop,int& voice){
            assert(id==20&&priority==100&&loop);voice=900;return op(8);
        }
        bool getGain(int id,AudioLevel& gain){assert(id==900);gain=downwell::audio_level::one;return op(9);}
        bool setPitch(int id,AudioLevel pitch){assert(id==900&&pitch==downwell::audio_level::one);return op(11);}
    } audio{operation,firstLand,ending,musicPlaying};
    SoundPlayState caller;SoundPlayEnvironment env;
    const auto x=MotionBinary64::fromInteger(241),y=MotionBinary64::fromInteger(603);
    assert(world.beginLevelCue(firstLand,true,bgm,x,y,[](auto...){std::abort();return false;},
        [](int,int&){std::abort();return false;},caller,env,audio)&&!firstLand&&bgm==10&&!calls);
    const bool ok=world.beginLevelCue(firstLand,false,bgm,x,y,[&](int object,auto px,auto py){
        assert(!firstLand&&!ending&&object==372&&px.high==x.high&&px.low==x.low&&py.high==y.high&&py.low==y.low);
        if(changeArea)const_cast<RunStage&>(world.runStage()).area=2;
        return operation(1);
    },[&](int area,int& id){assert(firstLand&&area==(changeArea?2:ending?5:1));id=20;return operation(4);},caller,env,audio);
    const std::vector<int> expected=ending?std::vector<int>{2,3,5,13,4,4}:musicPlaying?std::vector<int>{1,2,3,4,4,5}:
        std::vector<int>{1,2,3,4,4,5,6,7,8,9,10,11,12};
    assert(ok==(failure==0)&&world.effectsSucceeded()==ok&&trace.size()==(failure?failure:expected.size()));
    for(unsigned i=0;i<trace.size();++i)assert(trace[i]==expected[i]);
    assert(firstLand==(ending||failure!=1));
    assert(bgm==((!failure||failure>(ending?6u:5u))?20:10));
    if(ok){
        const auto before=calls;
        assert(world.beginLevelCue(firstLand,false,bgm,x,y,[](auto...){std::abort();return false;},
            [](int,int&){std::abort();return false;},caller,env,audio)&&calls==before);
    }
}
template<class World> void checkDamageDuck(World& world,unsigned failure){
    downwell::ContactDamageScripts caller;
    struct Audio {
        int music;unsigned failure,calls=0;
        bool call(int id){assert(id==music);return ++calls!=failure;}
        bool isPlaying(int id,bool& playing){playing=true;return call(id);}
        bool getGain(int id,downwell::AudioLevel& value){value=downwell::audio_level::one;return call(id);}
        bool setGain(int id,downwell::AudioLevel value,int duration){
            assert(duration==(calls==2?0:500)&&value==(calls==2?downwell::AudioLevel::raw(45875):downwell::audio_level::one));
            return call(id);
        }
    } audio{world.backgroundMusicId(),failure};
    assert(world.duckMusic(caller.music,500,downwell::AudioLevel::raw(45875),audio)==!failure&&
        world.effectsSucceeded()==!failure&&audio.calls==(failure?failure:4)&&caller.music.duckDuration==500);
    if(failure){const auto count=audio.calls;
        assert(!world.duckMusic(caller.music,123,{},audio)&&audio.calls==count&&caller.music.duckDuration==500);}
}
int main(){
    for(unsigned failure=0;failure<=4;++failure){
        auto native=std::make_unique<GameplayWorld>(300,true,0,false);checkDamageDuck(*native,failure);
    }
    for(int area=0;area<=6;++area){
        int music=-1;const bool valid=downwell::RunSession::areaMusic(area,music);
        assert(valid==(area>=1&&area<=5)&&music==(valid?193+area:-1));
    }
    {
        auto native=std::make_unique<GameplayWorld>(300,true,0,false);
        checkCue(*native,0,false,false,true);
    }
    {
        auto native=std::make_unique<GameplayWorld>(300,true,0,false);
        checkCue(*native,0,false,true);
    }
    for(bool ending:{false,true})for(unsigned failure=0;failure<=(ending?6u:13u);++failure){
        auto native=std::make_unique<GameplayWorld>(300,true,0,false);
        checkCue(*native,failure,ending);
    }
    {
        downwell::InstanceRecord controllers[2];int speed=60;
        assert(downwell::MomentDelay::request(speed,[&](auto apply){
            return apply(controllers[0])&&apply(controllers[1]);
        }));
        assert(speed==30&&controllers[0].controllerSlow==30&&controllers[1].controllerSlow==30&&
            controllers[0].alarms.get(0)==1&&controllers[1].alarms.get(0)==1);
        speed=60;assert(downwell::MomentDelay::request(speed,[](auto){return true;})&&speed==60);
    }
    const auto roomsData=load("generated/downwell-rooms.dwrm"),objectsData=load("generated/downwell-objects.dwob");
    downwell::RoomPack rooms(roomsData.data(),roomsData.size());
    downwell::ObjectPack objects(objectsData.data(),objectsData.size());
    assert(rooms.valid()&&objects.valid());
    const auto spriteData=load("generated/downwell-sprites.dwsc"),maskData=load("generated/downwell-sprite-masks.dwsm");
    downwell::SpriteCollisionPack sprites(spriteData.data(),spriteData.size());
    downwell::SpriteMaskPack masks(maskData.data(),maskData.size());
    assert(sprites.valid()&&masks.valid());
    const auto fontData=load("generated/downwell-fonts.dwfn");downwell::FontPack fonts(fontData.data(),fontData.size());
    assert(fonts.valid());
    // Seed 15 dies through two resource-bound blast contacts; seed 16 dies
    // inside the ordinary gameplay tick and then runs its children to cleanup.
    for(unsigned seed:{15u,16u}){
        using namespace downwell;
        // The multi-frame case must stay inside scrOutofview's lower limit;
        // the distant single-event fixture intentionally avoids world contacts.
        const int skeletonY=seed==16?200:40000;
        std::uint32_t first=105502;
        auto owner=makeCollisionOwner(objects,sprites);
        auto native=std::make_unique<GameplayWorld>(300,true,0,seed==15,owner->enemyBinding(),owner->breakableBinding(),
            owner->playerBinding(),&owner->terrain());
        assert(owner->attach(*native)&&owner->configureCorpseMasks(masks));
        int nativeSpeed=60;InstanceHandle controller,other,shared;
        assert(native->bindControllerRoomSpeed(nativeSpeed)&&owner->runControllers().create(105500,{}, {},
            [](InstanceHandle){return true;},controller));
        assert(native->createSkeletonWithSourceId(first-1,240,skeletonY,other));
        assert(GameplayCollisionView::encode(GameplayCollisionView::Kind::skeleton,other,shared));
        auto prepare=[&](auto& actor,auto&,bool&){actor.money=14;
            if(seed!=15){actor.health=0;actor.takenImpact=MotionBinary64::fromInteger(2);}return true;};
        assert(owner->skeletons().dispatch(other,prepare));
        struct Audio {
            std::vector<int> plays;
            bool isPlaying(int,bool& playing){playing=false;return true;}
            bool stop(int){return true;}
            bool play(int id,int,bool,int& voice){plays.push_back(id);voice=1000+id;return true;}
            bool getGain(int,AudioLevel& gain){gain=downwell::audio_level::one;return true;}
            bool setGain(int,AudioLevel,int){return true;}
            bool setPitch(int,AudioLevel){return true;}
        } nativeAudio;
        struct Queries {
            bool wall(InstanceHandle,MotionBinary64,MotionBinary64,bool& hit){hit=false;return true;}
            bool tile(InstanceHandle,int layer,MotionBinary64,MotionBinary64,bool& hit){assert(layer==100);hit=false;return true;}
        } queries;
        auto tile=[&](auto key,int layer,auto x,auto y,bool& hit){return queries.tile(key,layer,x,y,hit);};
        const char* language="english";unsigned font=2;bool hard=false;
        LevelNumberTextContext text{fonts,area_titles::entries,area_titles::count,language,font,hard};
        TimeStopEffects<4> stop;SoundPlayEnvironment nativeEnv;
        // Reach death through resource-bound contacts, not a health override.
        // Each blast owns separate hit memory; its impact Create consumes an
        // ID before the next blast.
        if(seed==15){
            unsigned next=first;
            for(unsigned hit=0;hit<2;++hit){
                InstanceHandle b,bShared;
                assert(owner->createBlast(next++,MotionBinary64::fromInteger(240),MotionBinary64::fromInteger(40000),b)&&
                    GameplayCollisionView::encode(GameplayCollisionView::Kind::blast,b,bShared));
                RunnerCollisionEventContext nc;
                assert(owner->dispatchCollisionEvent(nc,bShared,shared,{true,false},[&](const auto& event){
                    return owner->dispatchBlastSkeletonCollisionWithEffects(event,[&](unsigned& id){id=next++;return true;},
                        [&](int sprite,unsigned& count){return sprites.frameCount(sprite,count);},nativeEnv,nativeAudio);
                }));
                assert(owner->skeletons().find(other)->state.health==(hit?-40:10));
            }
            first=next;
        }
        if(seed==16){
            // Children born during this ordinary Step must not receive an
            // ordinary Step from the snapshot already being dispatched.
            auto noChildStep=[](auto&&...)->bool{std::abort();};
            // Death enters through the ordinary gameplay tick,
            // rather than a manually invoked Step after that tick finishes.
            auto phase=std::make_unique<GameplayCollisionOwner::SkeletonBoneStepOrder>();
            auto next=first;unsigned selected=0;
            assert(owner->withSkeletonBoneSteps(*phase,[&](InstanceHandle h){
                ++selected;
                return owner->stepRegisteredSkeleton(h,stop,true,[&](std::uint32_t& id){id=next++;return true;},
                    tile,queries,text,nativeEnv,nativeAudio);
            },noChildStep,[&]{native->step(0);return native->effectsSucceeded();}));
            assert(selected==1&&native->debrisEffects().size()==2&&owner->blood().size()==2&&
                owner->registeredFlash().size()>=4);
            // Advance the death's actual children on the following world tick.
            // Every unexpected family/alarm is a failure, not a placeholder.
            auto effectsPhase=std::make_unique<GameplayCollisionOwner::EncounterStepOrder>();
            CurrencyHomingMath math(portableAtan);
            struct CorpseEnvironment {
                int area(){return 1;}int restInPieces(){return 0;}
                bool create(int,MotionBinary64,MotionBinary64){return false;}
            } corpseEnvironment;
            unsigned bloodSteps=0,smokeSteps=0,corpseSteps=0,currencySteps=0,debrisSteps=0;
            unsigned currencyExpiries=0;
            const auto smokeCount=owner->registeredSmoke().size();
            owner->configureCorpseChildIds([](void* p,std::uint32_t& id){
                id=(*static_cast<std::uint32_t*>(p))++;return true;
            },&next);
            auto effectsTick=[&]{return native->withCurrencyEvents([&](InstanceHandle key,GameplayWorld::CurrencyPhase phase,unsigned alarm){
                if(phase==GameplayWorld::CurrencyPhase::alarm){
                    if(alarm!=2)return false;
                    ++currencyExpiries;
                    return owner->currency().expire(key,downwell::audio_level::one,false,nativeAudio);
                }
                ++currencySteps;InstanceHandle h;MotionBinary64 px,py;
                return GameplayCollisionView::encode(GameplayCollisionView::Kind::currency,key,h)&&
                    ContactCoordinates::playerGlobals(native->player().frameStartXFixed(),
                        native->player().frameStartYFixed(),240,176,px,py)&&
                    owner->stepCurrency(h,stop.player.stopped,480,px,py,masks,math,
                        [&](auto& top){top=MotionBinary64::fromInteger(34);return true;},
                        nativeAudio,audio_level::one,false);
            },[&]{return owner->withEncounterSteps(*effectsPhase,[&](InstanceHandle h,int object){
                if(object==220){++bloodSteps;return owner->stepBlood(h,stop.player.stopped,480,masks);}
                if(object==225){++smokeSteps;return owner->stepSmoke(h);}
                if(object==263){++corpseSteps;return owner->stepCorpse(h,stop.player.stopped,480,corpseEnvironment);}
                return false;
            },[&]{return native->stepWithOwnedDebris(0,
                [&](auto key,const auto&,bool& frozen){
                    ++debrisSteps;return owner->debrisFrozen(key,stop.player.stopped,480,masks,frozen);
                },[&](auto key,const auto&,auto x,auto y,bool& hit){
                    return owner->debrisPlaceMeeting(key,x,y,masks,hit);
                });});});};
            assert(effectsTick());
            if(!(bloodSteps==2&&smokeSteps==smokeCount&&corpseSteps==1&&currencySteps==3&&debrisSteps==2))
                std::fprintf(stderr,"Death follow-up Steps: blood=%u smoke=%u/%u corpse=%u currency=%u debris=%u\n",
                    bloodSteps,smokeSteps,smokeCount,corpseSteps,currencySteps,debrisSteps);
            assert(bloodSteps==2&&smokeSteps==smokeCount&&corpseSteps==1&&currencySteps==3&&debrisSteps==2);
            bool sawExpiry=false;
            // Cover corpse Alarm 0 (180) plus its 12-frame / 0.3 image
            // sequence, and currency's 10 + 180 + 120 alarm chain.
            for(unsigned tick=0;tick<340;++tick){
                assert(owner->prepareDraw());
                assert(effectsTick());
                sawExpiry=sawExpiry||owner->registeredExpiry().size()!=0;
            }
            assert(owner->prepareDraw());
            if(!(sawExpiry&&owner->registeredCorpses().size()==0&&owner->registeredExpiry().size()==0&&
                owner->blood().size()==0&&owner->registeredSmoke().size()==0&&owner->registeredFlash().size()==0&&
                native->debrisEffects().size()==0))
                std::fprintf(stderr,"Death cleanup: expirySeen=%d corpse=%u expiry=%u blood=%u smoke=%u flash=%u debris=%u\n",
                    sawExpiry,owner->registeredCorpses().size(),owner->registeredExpiry().size(),owner->blood().size(),
                    owner->registeredSmoke().size(),owner->registeredFlash().size(),native->debrisEffects().size());
            assert(currencyExpiries==3&&sawExpiry&&owner->registeredCorpses().size()==0&&
                owner->registeredExpiry().size()==0&&owner->blood().size()==0&&
                owner->registeredSmoke().size()==0&&owner->registeredFlash().size()==0&&native->debrisEffects().size()==0);
            continue;
        }
        auto next=first;
        assert(owner->stepRegisteredSkeleton(shared,stop,true,[&](std::uint32_t& id){id=next++;return true;},
            tile,queries,text,nativeEnv,nativeAudio));
        assert(owner->skeletons().find(other)->state.destroyRequested);
        // Every ID the death allocated belongs to exactly one registered child.
        unsigned compared=0;
        auto child=[&](std::uint32_t id,int,RunnerImageValue,RunnerImageValue){
            assert(id>=first&&id<next);++compared;
        };
        GameplayCollisionView view(*native);
        assert(owner->visitRegistrationOrder([&](auto key,int,auto){
            GameplayCollisionView::Record r;assert(view.resolve(key,r));
            if(r.blood)child(r.blood->sourceId,220,r.blood->x,r.blood->y);
            if(r.smoke)child(r.smoke->sourceId,225,r.smoke->x,r.smoke->y);
            if(r.flashBall)child(r.flashBall->sourceId,224,r.flashBall->x,r.flashBall->y);
            if(r.currency)child(r.currency->sourceId,248,r.currency->x,r.currency->y);
            if(r.corpse)child(r.corpse->sourceId,263,r.corpse->x,r.corpse->y);
            if(r.levelNumber)child(r.levelNumber->sourceId,372,r.levelNumber->x,r.levelNumber->y);
            if(r.debris)child(r.debris->sourceId,370,r.debris->effect->x,r.debris->effect->y);
            return true;
        }));
        assert(compared==next-first);
    }
    for(auto mode:{downwell::GameplayCollisionOwner::Ownership::reference,
                  downwell::GameplayCollisionOwner::Ownership::native,
                  downwell::GameplayCollisionOwner::Ownership::nativeScenery})for(unsigned failure=0;failure<=19;++failure){
        using namespace downwell;
        auto owner=makeCollisionOwner(objects,sprites,GameplayTerrainInstances::Presentation{},
            GameplayTerrainInstances::WallCollision{},nullptr,mode);
        auto world=std::make_unique<GameplayWorld>(300,true,0,false,owner->enemyBinding(),owner->breakableBinding(),
            owner->playerBinding(),mode==GameplayCollisionOwner::Ownership::reference?&owner->terrain():nullptr);
        assert(owner->attach(*world)&&owner->configureCorpseMasks(masks));
        auto terrain=std::make_unique<GameplayWorld::NativeTerrain>();
        if(mode!=GameplayCollisionOwner::Ownership::reference)assert(world->bindNativeTerrain(*terrain));
        int speed=60;InstanceHandle controller,skeleton,shared;
        assert(world->bindControllerRoomSpeed(speed)&&owner->runControllers().create(105500,{}, {},
            [](InstanceHandle){return true;},controller));
        assert(world->createSkeletonWithSourceId(105501,240,200,skeleton));
        assert(GameplayCollisionView::encode(GameplayCollisionView::Kind::skeleton,skeleton,shared));
        assert(owner->skeletons().dispatch(skeleton,[](auto& actor,auto&,bool&){
            actor.health=0;actor.money=14;actor.takenImpact=MotionBinary64::fromInteger(2);return true;
        }));
        struct Audio {
            std::vector<int> played;
            bool isPlaying(int,bool& playing){playing=false;return true;}
            bool stop(int){return true;}
            bool play(int id,int,bool,int& voice){played.push_back(id);voice=1000+id;return true;}
            bool getGain(int,AudioLevel& gain){gain=downwell::audio_level::one;return true;}
            bool setGain(int,AudioLevel,int){return true;}
            bool setPitch(int,AudioLevel){return true;}
        } audio;
        struct Queries {
            bool wall(InstanceHandle,MotionBinary64,MotionBinary64,bool& hit){hit=false;return true;}
            bool tile(InstanceHandle,int layer,MotionBinary64,MotionBinary64,bool& hit){assert(layer==100);hit=false;return true;}
        } queries;
        const char* language="english";unsigned font=2;bool hard=false;
        LevelNumberTextContext text{fonts,area_titles::entries,area_titles::count,language,font,hard};
        TimeStopEffects<4> stop;SoundPlayEnvironment environment;std::uint32_t next=106000;unsigned allocations=0;
        const bool complete=owner->stepRegisteredSkeleton(shared,stop,true,[&](std::uint32_t& id){
            ++allocations;if(allocations==failure)return false;id=next++;return true;},
            [&](auto key,int layer,auto x,auto y,bool& hit){return queries.tile(key,layer,x,y,hit);},
            queries,text,environment,audio);
        assert(complete==!failure);
        if(failure){
            assert(allocations==failure&&!world->effectsSucceeded()&&!owner->valid());
            const auto* retained=owner->skeletons().find(skeleton);
            assert(retained&&!retained->destroyRequested&&retained->state.takenImpact.high==0x40000000u);
            assert(!owner->stepRegisteredSkeleton(shared,stop,true,
                [&](std::uint32_t&){std::abort();return false;},
                [&](auto key,int layer,auto x,auto y,bool& hit){return queries.tile(key,layer,x,y,hit);},
                queries,text,environment,audio));
            continue;
        }
        assert(allocations==19);
        const auto* record=owner->skeletons().find(skeleton);assert(record&&record->destroyRequested);
        assert(record->state.myFx>=106001&&record->state.reward.myGem>record->state.myFx&&
            record->state.myDeadBody>record->state.reward.myGem&&!record->state.takenImpact.high);
        assert(world->enemiesDefeated()==1&&!world->noKillAchievement()&&speed==30);
        assert(owner->levelNumbers().size()==1&&owner->currency().size()==3&&
            owner->registeredCorpses().size()==1&&owner->debris().size()==2);
        assert(owner->registeredSmoke().size()>=4&&owner->registeredFlash().size()>=4);
        assert((audio.played==std::vector<int>{194,132}));
        assert(next==record->state.myDeadBody+3&&owner->prepareDraw()&&!owner->skeletons().find(skeleton));
    }
    for(unsigned failure:{0u,1u,2u}){
        using namespace downwell;
        auto prepare=[](auto& actor,auto& publish){
            actor.xx=actor.yy=MotionBinary64::fromInteger(-999);
            actor.xsp={0x3fb99999u,0x9999999au};return publish.facing(-1);
        };
        auto verify=[&](const SkeletonActor& actor,unsigned id,const CorpseAnimation* child){
            assert(actor.bodySprite==206&&actor.impactSp.high==0x40100000u&&!actor.impactSp.low);
            assert(actor.myDeadBody==(failure?0:id));
            assert(actor.xsp.high==(failure?0x3fb99999u:0xbff80000u));
            if(failure==1){assert(!child);return;}
            assert(child&&child->x.bits==0x43700000u&&child->y.bits==0x471c4000u);
            if(!failure)assert(child->spriteId==206&&child->imageXscale.bits==0xbf800000u&&
                child->ysp.high==0x40100000u&&child->xsp.high==0xc0180000u&&child->explosionFx==102);
        };
        {
            auto owner=makeCollisionOwner(objects,sprites);
            auto world=std::make_unique<GameplayWorld>(300,true,0,false,owner->enemyBinding(),owner->breakableBinding(),
                owner->playerBinding(),&owner->terrain());assert(owner->attach(*world)&&owner->configureCorpseMasks(masks));
            InstanceHandle skeleton;assert(world->createSkeletonWithSourceId(505001,240,40000,skeleton));
            auto random=world->randomState();unsigned allocations=0;
            assert(owner->skeletons().dispatchPublished(skeleton,[&](auto& actor,auto&,auto& publish,bool&){
                assert(prepare(actor,publish));
                return world->emitSkeletonCorpse(publish,MotionBinary64::fromInteger(9),[&](std::uint32_t& id){
                    assert(actor.bodySprite==206&&actor.impactSp.high==0x40100000u&&!actor.myDeadBody);
                    ++allocations;id=506000;return failure!=1;
                },[&](auto,int layer,auto,auto,bool& hit){assert(layer==100);hit=false;return failure!=2;});
            })==!failure);
            const auto* corpse=owner->registeredCorpses().find(owner->registeredCorpses().sourceHandle(506000));
            verify(owner->skeletons().find(skeleton)->state,506000,corpse?&corpse->state:nullptr);
            assert(allocations==1&&world->effectsSucceeded()==!failure);
            if(failure!=1)for(unsigned i=0;i<3;++i)random.nextU32();
            for(unsigned i=0;i<16;++i)assert(random.stateWord(i)==world->randomState().stateWord(i));
        }
    }
    for(bool stomped:{false,true})for(bool failSecond:{false,true}){
        using namespace downwell;
        auto verify=[&](const SkeletonActor& actor,unsigned first,unsigned calls,const auto& world,auto child){
            assert(calls==(failSecond?2u:3u)&&world.effectsSucceeded()==!failSecond);
            assert(actor.reward.atrState==stomped&&actor.reward.myGem==first+(failSecond?0:2));
            assert(actor.reward.moniAmount.high==(failSecond?0x40100000u:0u)&&!actor.reward.moniAmount.low);
            for(unsigned i=0;i<calls;++i){
                const auto* state=child(first+i);assert(state);
                const bool complete=!failSecond||i==0;
                assert(state->getAmount==(i==0?10:2)&&state->size==(i==0?1:0));
                assert(state->attracted==(complete&&stomped));
                assert(state->x.bits==0x43700000u&&state->y.bits==0x471c4000u); // published 240,40000
            }
        };
        {
            auto owner=makeCollisionOwner(objects,sprites);
            auto world=std::make_unique<GameplayWorld>(300,true,0,false,owner->enemyBinding(),owner->breakableBinding(),
                owner->playerBinding(),&owner->terrain());assert(owner->attach(*world));
            InstanceHandle skeleton;assert(world->createSkeletonWithSourceId(505001,240,40000,skeleton));
            struct Queries {
                bool fail;unsigned calls=0;
                bool wall(InstanceHandle,MotionBinary64,MotionBinary64,bool& hit){hit=false;return true;}
                bool tile(InstanceHandle,int layer,MotionBinary64,MotionBinary64,bool& hit){
                    assert(layer==100);hit=false;return !(++calls==2&&fail);
                }
            } queries{failSecond};
            auto random=world->randomState();std::uint32_t next=506000;
            assert(owner->skeletons().dispatch(skeleton,[&](auto& actor,auto&,bool&){
                actor.money=14;actor.stomped=stomped;actor.xx=actor.yy=MotionBinary64::fromInteger(999);
                return world->emitSkeletonCurrency(objects,actor,[&](std::uint32_t& id){id=next++;return true;},queries);
            })==!failSecond);
            verify(owner->skeletons().find(skeleton)->state,506000,queries.calls,*world,[&](unsigned id){
                const auto* r=owner->currency().find(owner->currency().handleForSourceId(id));return r?&r->state:nullptr;
            });
            for(unsigned i=0;i<queries.calls*8;++i)random.nextU32();
            for(unsigned i=0;i<16;++i)assert(random.stateWord(i)==world->randomState().stateWord(i));
        }
    }
    for(auto mode:{downwell::GameplayCollisionOwner::Ownership::reference,
                  downwell::GameplayCollisionOwner::Ownership::native,
                  downwell::GameplayCollisionOwner::Ownership::nativeScenery}){
        using namespace downwell;
        const bool native=mode!=GameplayCollisionOwner::Ownership::reference;
        auto owner=makeCollisionOwner(objects,sprites,GameplayTerrainInstances::Presentation{},
            GameplayTerrainInstances::WallCollision{},&rooms,mode);
        auto world=std::make_unique<GameplayWorld>(300,true,0,true,owner->enemyBinding(),owner->breakableBinding(),
            owner->playerBinding(),native?nullptr:&owner->terrain(),&rooms);
        auto terrain=std::make_unique<GameplayWorld::NativeTerrain>();
        assert(owner->attach(*world)&&(!native||world->bindNativeTerrain(*terrain)));
        SkeletonActor actor;actor.xx=MotionBinary64::fromInteger(240);actor.yy=MotionBinary64::fromInteger(704);
        auto random=world->randomState();SmokeBurstCaller expected;std::vector<FlashBallEffect> children;
        assert((flashBurstPublished<6,2,10>(expected,actor.xx,actor.yy,random,[&](int,auto x,auto y){
            FlashBallEffect child;if(!flashOracle(child,x,y,random))return false;children.push_back(child);return true;
        })));
        unsigned next=510000;
        assert(world->emitSkeletonFlash(actor,[&](unsigned& id){id=next++;return true;}));
        assert(owner->registeredFlash().size()==children.size()&&actor.smokeScript.smokenum==int(children.size()));
        for(unsigned i=0;i<16;++i)assert(random.stateWord(i)==world->randomState().stateWord(i));
        unsigned drawn=0;
        assert(world->visitRoomActorsReadOnly([&](auto kind,auto key,auto depth){
            if(kind==GameplayWorld::DrawActor::flashBall){
                const auto* r=owner->registeredFlash().find(key);RunnerImageValue expectedDepth;
                assert(expectedDepth.assignInteger(-200000)&&r&&depth.bits==expectedDepth.bits);
                const auto& expectedChild=children[r->sourceId-510000];
                assert(r->x.bits==expectedChild.x.bits&&r->y.bits==expectedChild.y.bits);
                GameplayCollisionView::Record resolved;InstanceHandle shared;
                assert(GameplayCollisionView::encode(GameplayCollisionView::Kind::flashBall,key,shared)&&
                    GameplayCollisionView(*world).resolve(shared,resolved)&&resolved.flashBall==r);
                ++drawn;
            }
            return true;
        })&&drawn==children.size());
        for(unsigned frame=0;frame<7;++frame){
            world->step(0);assert(world->effectsSucceeded()&&owner->valid()&&owner->prepareDraw());
            assert(owner->registeredFlash().size()==(frame==6?0u:children.size()));
        }
        assert(world->emitSkeletonFlash(actor,[&](unsigned& id){id=next++;return true;}));
        assert(world->restartFromResults(DeathMenuSequence::Action::Retry,2,0)==ResultsDestination::gameplay&&
            owner->registeredFlash().size()==0&&owner->valid());
    }
    for(unsigned failAllocation=0;failAllocation<=2;++failAllocation){
        using namespace downwell;
        auto owner=makeCollisionOwner(objects,sprites);
        auto world=std::make_unique<GameplayWorld>(300,true,0,false,owner->enemyBinding(),
            owner->breakableBinding(),owner->playerBinding(),&owner->terrain());
        assert(owner->attach(*world));InstanceHandle skeleton;
        assert(world->createSkeletonWithSourceId(505001,240,704,skeleton));
        auto random=world->randomState();const auto draws=world->randomDrawCount();unsigned calls=0;
        const bool okay=owner->skeletons().dispatch(skeleton,[&](auto& actor,auto&,bool&){
            actor.xx=actor.yy=MotionBinary64::fromInteger(999); // Script reads published x/y, not private accumulators.
            return world->emitSkeletonBlood(actor,[&](unsigned& id){++calls;id=506000+calls;return calls!=failAllocation;});
        });
        const unsigned births=calls-unsigned(failAllocation!=0);
        const auto* actor=owner->skeletons().find(skeleton);
        assert(okay==!failAllocation&&actor&&actor->state.myFx==(births?506000+births:0)&&
            world->bloodInstances()->size()==births&&world->randomDrawCount()==draws+calls);
        for(unsigned i=0;i<calls;++i)random.nextU32();
        for(unsigned i=0;i<16;++i)assert(random.stateWord(i)==world->randomState().stateWord(i));
        for(unsigned i=0;i<births;++i){const auto* child=world->bloodInstances()->find({i,i+1});
            assert(child&&child->sourceId==506001+i&&child->x.bits==0x43700000u&&child->y.bits==0x44300000u&&child->spriteId==84);}
        if(okay){
            SmokeBurstCaller expected;SmokeEffect children[6];unsigned count=0,allocated=0;
            assert((smokeBurstPublished<5,1>(expected,MotionBinary64::fromInteger(999),MotionBinary64::fromInteger(999),random,
                [&](int object,auto x,auto y){return object==225&&count<6&&children[count++].create(x,y,random);})));
            assert(owner->skeletons().dispatch(skeleton,[&](auto& state,auto&,bool&){
                return world->emitSkeletonSmoke(state,[&](unsigned& id){id=506003+allocated++;return true;});
            }));
            assert(allocated==count&&actor->state.myFx==506002&&actor->state.smokeScript.smokenum==int(count)&&
                actor->state.smokeScript.smx.high==expected.smx.high&&actor->state.smokeScript.smx.low==expected.smx.low);
            for(unsigned i=0;i<count;++i){const auto* child=world->registeredSmoke()->find(world->registeredSmoke()->sourceHandle(506003+i));
                assert(child&&child->x.bits==children[i].x.bits&&child->y.bits==children[i].y.bits);}
            for(unsigned i=0;i<16;++i)assert(random.stateWord(i)==world->randomState().stateWord(i));
        }
    }
    for(bool stopped:{false,true})for(bool badFont:{false,true})for(bool musicPlaying:{false,true}){
        using namespace downwell;
        auto owner=makeCollisionOwner(objects,sprites);
        auto world=std::make_unique<GameplayWorld>(300,true,0,false,owner->enemyBinding(),
            owner->breakableBinding(),owner->playerBinding(),&owner->terrain());
        assert(owner->attach(*world));int speed=60;InstanceHandle controller,skeleton;
        // Explicit native source-ID fixture (the run controller's 100065);
        // production startup admission is separate.
        assert(world->bindControllerRoomSpeed(speed)&&owner->runControllers().create(100065,{}, {},
            [&](InstanceHandle key){const auto* record=owner->runControllers().find(key);
                return record&&record->controllerSlow==0&&record->alarms.get(0)==-1;},controller));
        assert(world->createSkeletonWithSourceId(505001,240,704,skeleton));
        const unsigned titleId=505002;unsigned allocated=0,queries=0;
        const char* language="english";unsigned font=badFont?999:2;bool hard=false;
        LevelNumberTextContext text{fonts,area_titles::entries,area_titles::count,language,font,hard};
        TimeStopEffects<4> stop;stop.player.stopped=stopped;SoundPlayEnvironment environment;
        struct Audio {
            unsigned& queries;bool musicPlaying;unsigned plays=0;
            bool isPlaying(int id,bool& playing){
                ++queries;assert(id==(queries==1?0:queries==2?186:queries==3?194:queries==4?0:900));
                playing=id==900||(id==194&&musicPlaying);return true;
            }
            bool stop(int){std::abort();}
            bool play(int id,int priority,bool loop,int& voice){assert(id==194&&priority==100&&loop);++plays;voice=900;return true;}
            bool getGain(int id,AudioLevel& gain){assert(id==900);gain=downwell::audio_level::one;return true;}
            bool setGain(int id,AudioLevel gain,int time){assert((id==194||id==900)&&gain==downwell::audio_level::one&&!time);return true;}
            bool setPitch(int id,AudioLevel pitch){assert(id==900&&pitch==downwell::audio_level::one);return true;}
        } audio{queries,musicPlaying};
        const bool okay=owner->skeletons().dispatch(skeleton,[&](auto& actor,auto&,bool&){
            return owner->recordSkeletonDeath(actor,true,stop,
                [&](unsigned& id){++allocated;id=titleId;return true;},text,environment,audio);
        });
        assert(okay==(stopped||!badFont)&&speed==30&&queries==(stopped||badFont?1u:musicPlaying?3u:5u));
        assert(audio.plays==unsigned(!stopped&&!badFont&&!musicPlaying));
        const auto* actor=&owner->skeletons().find(skeleton)->state;
        if(audio.plays)assert(actor->sound.sfxIndex==194&&actor->sound.sndsnd==900&&actor->sound.chanNum==5);
        assert(!world->noKillAchievement());
        assert(world->enemiesDefeated()==1);
        assert(world->firstLand()==(!stopped&&!badFont));
        assert(world->backgroundMusicId()==(!stopped&&!badFont?194:193));
        const auto* control=owner->runControllers().find(controller);
        assert(control&&control->controllerSlow==30&&control->alarms.get(0)==1&&allocated==unsigned(!stopped));
        const auto* child=owner->levelNumbers().find(owner->levelNumbers().sourceHandle(titleId));
        assert(bool(child)==!stopped);
        if(child)assert(child->x.bits==0x43700000u&&child->y.bits==0x44300000u);
    }
    for(bool badFont:{false,true}){
        using namespace downwell;
        auto nativeOwner=makeCollisionOwner(objects,sprites);
        auto world=std::make_unique<GameplayWorld>(300,true,0,false,nativeOwner->enemyBinding(),
            nativeOwner->breakableBinding(),nativeOwner->playerBinding(),&nativeOwner->terrain());
        assert(nativeOwner->attach(*world));
        const char* language="japanese";unsigned font=badFont?999:2;bool hard=true;
        auto firstLand=[&]{return world->firstLand();};
        auto musicId=[&]{return world->backgroundMusicId();};
        TimeStopEffects<4> stop;
        LevelNumberTextContext text{fonts,area_titles::entries,area_titles::count,language,font,hard};
        unsigned source=105187,allocations=0,queries=0;
        auto title=[&]()->const LevelNumber<64>*{
            auto* r=nativeOwner->levelNumbers().find(nativeOwner->levelNumbers().sourceHandle(source));return r?&r->state:nullptr;
        };
        struct Audio {
            decltype(title)& child;decltype(firstLand)& first;unsigned& queries;
            bool isPlaying(int id,bool& playing){assert(first()&&child()&&child()->created);++queries;playing=id==194;return true;}
            bool stop(int){std::abort();}
            bool setGain(int,AudioLevel,unsigned){std::abort();}
            bool play(int,int,bool,int&){std::abort();}
            bool getGain(int,AudioLevel&){std::abort();}
            bool setPitch(int,AudioLevel){std::abort();}
        } audio{title,firstLand,queries};
        SoundPlayState caller;SoundPlayEnvironment env;
        auto invoke=[&](bool stopped){
            stop.player.stopped=stopped;
            return world->beginLevelCueWithTitle(stop,{}, {},
                [&](unsigned& id){++allocations;id=source;return true;},text,caller,env,audio);
        };
        assert(musicId()==193&&invoke(true)&&!title()&&!firstLand()&&!queries&&!allocations);
        assert(invoke(false)==!badFont&&title()&&firstLand()==!badFont&&queries==(badFont?0u:2u));
        assert(musicId()==(badFont?193:194));
        assert(allocations==1);
        if(badFont){assert(!title()->created);continue;}
        LevelNumber<64> expected;
        assert(text.initialize(expected,world->runStage())&&title()->length==expected.length&&
            title()->width==expected.width);
        for(unsigned i=1;i<=expected.length;++i)assert(title()->characters[i].token==expected.characters[i].token);
        assert(invoke(false)&&queries==2); // No second child/audio after firstLand.
        assert(world->restartFromResults(DeathMenuSequence::Action::Retry,2,300)==ResultsDestination::gameplay);
        assert(!world->firstLand()&&world->backgroundMusicId()==194);
    }
    for(unsigned failure=0;failure<=4;++failure){
        auto native=std::make_unique<GameplayWorld>(300,true,0,false);
        checkOwnedAchievement(*native,[&]{return native->enemiesDefeated();},failure);
        if(!failure){
            assert(native->restartFromResults(downwell::DeathMenuSequence::Action::Retry,2,300)==downwell::ResultsDestination::gameplay&&
                native->noKillAchievement());
        }
    }
    for(unsigned failure=0;failure<=5;++failure){
        auto native=std::make_unique<GameplayWorld>(300,true,0,false);
        check(*native,[&]{return native->enemiesDefeated();},failure);
    }
    std::puts("Enemy death: native-world counters and level-begin cue; five bookkeeping, thirteen normal cue and six ending cue failure prefixes passed");
}

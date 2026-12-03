#ifndef DOWNWELL_CORE_TIME_SHARD_EFFECTS_H
#define DOWNWELL_CORE_TIME_SHARD_EFFECTS_H
#include "TimeShardAnimation.h"
#include "TimeShardParticle.h"
namespace downwell {
// Object-238 storage. Capture phase cutoffs at GLOBAL phase entry. World
// callbacks must not mutate this store or retain references beyond a call.
// Effect is TimeShardAnimation (registered paths, the VM form) or
// TimeShardParticle (the compact world's Q16 motion).
template<unsigned Capacity,class Effect=TimeShardAnimation> class TimeShardEffects {
    static_assert(Capacity>0,"Shard storage must be nonempty");
public:
    using Handle=std::uint32_t;
    struct Phase{Handle newest;};
    struct Slot{Handle handle=0;std::uint32_t sourceId=0;Effect effect;};
    // Borrowed world registration. The world owns the numeric instance ID;
    // our monotonic handle only identifies an effect lifetime/phase cutoff.
    // Registration precedes synchronous Create and therefore its six RNG words.
    // Callbacks must not mutate this store. Failed callbacks are terminal: do
    // not replay a partial Create or recycle a still-registered lifetime.
    template<class World> bool bind(World& world){
        if(count_||context_||!succeeded_)return false;
        context_=&world;
        birth_=[](void* p,Handle h,const Effect& effect,std::uint32_t& id){
            return static_cast<World*>(p)->birth(h,effect.x,effect.y,id);
        };
        created_=[](void* p,Handle h,std::uint32_t id,const Effect& effect){
            return static_cast<World*>(p)->created(h,id,effect);
        };
        retire_=[](void* p,Handle h,std::uint32_t id,const Effect& effect){
            return static_cast<World*>(p)->retire(h,id,effect);
        };
        return true;
    }
    bool succeeded()const{return succeeded_;}
    template<class World> bool bindPhases(World& world){
        if(!bind(world))return false;
        deferCleanup_=true;
        population_=[](void* p,unsigned& count){return static_cast<World*>(p)->population(count);};
        eligible_=[](void* p,Handle h,std::uint32_t id,bool& eligible){
            return static_cast<World*>(p)->eventEligible(h,id,eligible);
        };
        animationEligible_=[](void* p,Handle h,std::uint32_t id,bool& eligible){
            return static_cast<World*>(p)->animationEligible(h,id,eligible);
        };
        animation_=[](void* p,Handle h,std::uint32_t id,const Effect& effect){
            return static_cast<World*>(p)->publishAnimation(h,id,effect);
        };
        step_=[](void* p,Handle h,std::uint32_t id,const Effect& effect){
            return static_cast<World*>(p)->publishStep(h,id,effect);
        };
        alarm_=[](void* p,Handle h,std::uint32_t id,const Effect& effect){
            return static_cast<World*>(p)->publishAlarm(h,id,effect);
        };
        destroyed_=[](void* p,Handle h,std::uint32_t id,const Effect& effect){
            return static_cast<World*>(p)->destroyed(h,id,effect);
        };
        return true;
    }
    template<class World> bool phasesBoundTo(const World& world)const{return context_==&world&&animation_&&step_;}
    std::uint32_t sourceId(Handle handle)const{
        for(unsigned i=0;i<count_;++i){const auto& slot=slots_[order_[i]];
            if(slot.handle==handle)return slot.sourceId;
        }
        return 0;
    }
    Phase beginPhase()const{return {next_?next_-1:0xffffffffu};}
    unsigned size()const{
        unsigned alive=0;
        for(unsigned i=0;i<count_;++i)if(!slots_[order_[i]].effect.destroyRequested)++alive;
        return alive;
    }
    Effect* get(Handle handle){
        if(handle)for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle==handle && !slot.effect.destroyRequested)return &slot.effect;
        }
        return nullptr;
    }
    bool clear(){
        if(!succeeded_)return false;
        for(unsigned i=0;i<count_;++i)slots_[order_[i]].effect.destroyRequested=true;
        return retireRequested();
    }
    template<class Random> Handle create(MotionBinary64 x,MotionBinary64 y,bool lowSpec,Random& random){
        return createWith([&](Effect& e){return e.place(x,y);},
                          [&](Effect& e){return e.create(x,y,lowSpec,random);});
    }
    // Whole-pixel births for effects that create without binary64
    // (TimeShardParticle::createWhole).
    template<class Random> Handle createWhole(std::int32_t x,std::int32_t y,bool lowSpec,Random& random){
        return createWith([&](Effect& e){e.x.v=x;e.y.v=y;return true;},
                          [&](Effect& e){return e.createWhole(x,y,lowSpec,random);});
    }
    // Global scheduler owns the outer alarm-index loop, including other types.
    void advanceAlarm(Phase phase,unsigned index){
        if(!succeeded_)return;
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle<=phase.newest&&!advanceSlotAlarm(slot,index))return;
        }
        if(!deferCleanup_)retireRequested();
    }
    // W1.41: indices 0..last for each effect in one pass. The same events
    // as advanceAlarm per index when nothing between the indices reads
    // these effects: their alarm events touch only their own state and draw
    // no RNG.
    void advanceAlarms(Phase phase,unsigned last){
        if(!succeeded_)return;
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle>phase.newest)continue;
            for(unsigned index=0;index<=last;++index)if(!advanceSlotAlarm(slot,index))return;
        }
        if(!deferCleanup_)retireRequested();
    }
    bool dispatchAlarm(Handle handle,std::uint32_t id,const AlarmBank& alarms,unsigned index){
        if(!succeeded_)return false;
        if(!deferCleanup_||index>2||alarms.get(index)!=0){succeeded_=false;return false;}
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle!=handle)continue;
            if(slot.sourceId!=id||slot.effect.destroyRequested){succeeded_=false;return false;}
            bool eligible=true;if(!eventEligible(slot,eligible))return false;
            if(!eligible)return true;
            // Import all counters: publishing a fired event must not restore
            // sibling countdowns already advanced by the global scheduler.
            slot.effect.alarm0=alarms.get(0);slot.effect.alarm1=alarms.get(1);slot.effect.alarm2=alarms.get(2);
            slot.effect.fireAlarm(index);
            if(!alarm_(context_,handle,id,slot.effect)||
                (slot.effect.destroyRequested&&!destroyed_(context_,handle,id,slot.effect))){succeeded_=false;return false;}
            return true;
        }
        succeeded_=false;return false;
    }
    bool advanceAnimation(Phase phase){
        if(!succeeded_)return false;
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle<=phase.newest&&!slot.effect.destroyRequested){
                if(!advanceImage(slot))return false;
            }
        }
        return true;
    }
    bool advanceAnimationFor(Handle handle,std::uint32_t id){
        if(!succeeded_)return false;
        if(!deferCleanup_){succeeded_=false;return false;}
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle!=handle)continue;
            if(slot.sourceId!=id){succeeded_=false;return false;}
            return slot.effect.destroyRequested||advanceImage(slot);
        }
        succeeded_=false;return false;
    }
    template<class Random,class Meeting,class Outside>
    bool step(Phase phase,bool stopped,Random& random,Meeting meeting,Outside outside){
        return step(phase,stopped,random,meeting,outside,NoRegion{});
    }
    // W1.41: Region(handle, effect, left, top, right, bottom, touched), one
    // meeting for a box of positions (TimeShardParticle). The population
    // each Step reads is counted once per phase, then kept as Steps destroy.
    template<class Random,class Meeting,class Outside,class Region>
    bool step(Phase phase,bool stopped,Random& random,Meeting meeting,Outside outside,Region region){
        if(!succeeded_)return false;
        unsigned alive=size();
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle>phase.newest || slot.effect.destroyRequested)continue;
            if(!stepOne(slot,nullptr,stopped,random,meeting,outside,region,&alive))return false;
            if(slot.effect.destroyRequested)--alive;
        }
        return deferCleanup_||retireRequested();
    }
    template<class Random,class Meeting,class Outside>
    bool stepFor(Handle handle,std::uint32_t id,const AlarmBank& alarms,bool stopped,Random& random,Meeting meeting,Outside outside){
        if(!succeeded_)return false;
        if(!deferCleanup_){succeeded_=false;return false;}
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle!=handle)continue;
            if(slot.sourceId!=id||slot.effect.destroyRequested){succeeded_=false;return false;}
            return stepOne(slot,&alarms,stopped,random,meeting,outside,NoRegion{},nullptr);
        }
        succeeded_=false;return false;
    }
    // xsp/ysp are the player's speeds in whatever form the effect reads.
    template<class Random,class Velocity=MotionBinary64> bool playerContact(Handle handle,Velocity xsp,Velocity ysp,Random& random,
                                             const AlarmBank* worldAlarms=nullptr){
        if(!succeeded_)return false;
        auto* effect=get(handle);
        if(!effect)return true;
        bool eligible=true;
        const auto id=sourceId(handle);
        if(eligible_&&!eligible_(context_,handle,id,eligible)){succeeded_=false;return false;}
        if(!eligible||effect->noTouch)return true;
        // Only alarm 2 is assigned by Collision. Preserve the room scheduler's
        // latest sibling counters when publishing the effect back to its owner.
        if(worldAlarms){
            effect->alarm0=worldAlarms->get(0);effect->alarm1=worldAlarms->get(1);
            effect->alarm2=worldAlarms->get(2);
        }
        if(!effect->playerContact(xsp,ysp,random)||
           (alarm_&&!alarm_(context_,handle,id,*effect))){succeeded_=false;return false;}
        return true;
    }
    // A global room-list sweep selects one lifetime, not an entire family.
    // Both keys must match: numeric IDs are external and slots may be reused.
    // Reject live/stale selections before publishing any retirement.
    bool retireMarked(Handle handle,std::uint32_t id){
        if(!succeeded_)return false;
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.handle!=handle)continue;
            if(slot.sourceId!=id||!slot.effect.destroyRequested){succeeded_=false;return false;}
            if(retire_&&!retire_(context_,handle,id,slot.effect)){succeeded_=false;return false;}
            slot.handle=slot.sourceId=0;
            for(unsigned j=i+1;j<count_;++j)order_[j-1]=order_[j];
            --count_;return true;
        }
        succeeded_=false;return false;
    }
    bool retireRequested(){
        if(!succeeded_)return false;
        unsigned kept=0;
        for(unsigned i=0;i<count_;++i){auto& slot=slots_[order_[i]];
            if(slot.effect.destroyRequested){
                if(retire_&&!retire_(context_,slot.handle,slot.sourceId,slot.effect)){
                    // Keep the failed and unvisited registrations intact;
                    // successful earlier retirements must not be retried.
                    for(unsigned j=i;j<count_;++j)order_[kept++]=order_[j];
                    count_=kept;succeeded_=false;return false;
                }
                slot.handle=slot.sourceId=0;
            }
            else order_[kept++]=order_[i];
        }
        count_=kept;return true;
    }
    // Unfiltered visitation supports state hashing and both drawFx modes.
    // Draw eligibility is dflash<=0 (GameMaker truth), NOT C++ !dflash.
    template<class Visit> void visitNewest(Visit visit)const{
        for(unsigned i=0;i<count_;++i){const auto& slot=slots_[order_[i]];
            if(!slot.effect.destroyRequested)visit(slot.handle,slot.effect);
        }
    }
private:
    template<class Place,class Make> Handle createWith(Place place,Make make){
        if(!succeeded_||(!deferCleanup_&&!retireRequested()))return 0;
        if(!next_ || count_==Capacity)return 0;
        for(unsigned index=0;index<Capacity;++index)if(!slots_[index].handle){
            auto& slot=slots_[index];slot.effect=Effect{};
            if(!place(slot.effect))return 0;
            slot.handle=next_++;slot.sourceId=slot.handle;
            for(unsigned i=count_;i>0;--i)order_[i]=order_[i-1];
            order_[0]=index;++count_;
            if(birth_&&!birth_(context_,slot.handle,slot.effect,slot.sourceId)){
                succeeded_=false;return 0;
            }
            if(!slot.sourceId||slot.sourceId>0x7fffffffu){succeeded_=false;return 0;}
            for(unsigned i=1;i<count_;++i)if(slots_[order_[i]].sourceId==slot.sourceId){
                succeeded_=false;return 0;
            }
            if(!make(slot.effect)||
               (created_&&!created_(context_,slot.handle,slot.sourceId,slot.effect))){
                succeeded_=false;return 0;
            }
            return slot.handle;
        }
        return 0;
    }
    struct NoRegion{};
    // The effect's own Step without a box (TimeShardAnimation has none).
    template<class Random,class M,class C,class O,class D>
    static bool stepWith(Slot& slot,bool stopped,Random& random,M meet,C count,O out,D destroy,NoRegion){
        return slot.effect.step(stopped,random,meet,count,out,destroy);
    }
    template<class Random,class M,class C,class O,class D,class Region>
    static bool stepWith(Slot& slot,bool stopped,Random& random,M meet,C count,O out,D destroy,Region region){
        return slot.effect.step(stopped,random,meet,count,out,destroy,
            [&](auto left,auto top,auto right,auto bottom,bool& touched){
                return region(slot.handle,static_cast<const Effect&>(slot.effect),left,top,right,bottom,touched);
            });
    }
    template<class Random,class Meeting,class Outside,class Region>
    bool stepOne(Slot& slot,const AlarmBank* alarms,bool stopped,Random& random,Meeting meeting,Outside outside,
                 Region region,const unsigned* alive){
        bool eligible=true;if(!eventEligible(slot,eligible))return false;
        if(!eligible)return true;
        if(alarms){
            slot.effect.alarm0=alarms->get(0);slot.effect.alarm1=alarms->get(1);slot.effect.alarm2=alarms->get(2);
        }
        auto meet=[&](auto x,auto y,bool& hit){return meeting(slot.handle,static_cast<const Effect&>(slot.effect),x,y,hit);};
        // size() at the Step's count: the phase's survivors less this
        // effect if its Step has just destroyed it.
        auto count=[&](){
            unsigned count=alive?*alive-(slot.effect.destroyRequested?1u:0u):size();
            if(population_&&(!population_(context_,count)||count>0x7fffffffu))return -1;
            return static_cast<int>(count);
        };
        auto out=[&](const auto& effect,bool& retire){return outside(slot.handle,effect,retire);};
        auto destroy=[&](){return !destroyed_||destroyed_(context_,slot.handle,slot.sourceId,slot.effect);};
        if(!stepWith(slot,stopped,random,meet,count,out,destroy,region)||(step_&&!step_(context_,slot.handle,slot.sourceId,slot.effect))){succeeded_=false;return false;}
        return true;
    }
    bool advanceImage(Slot& slot){
        bool eligible=true;
        if(animationEligible_&&!animationEligible_(context_,slot.handle,slot.sourceId,eligible)){
            succeeded_=false;return false;
        }
        if(!eligible)return true;
        if(!slot.effect.advanceImage()||(animation_&&!animation_(context_,slot.handle,slot.sourceId,slot.effect))){
            succeeded_=false;return false;
        }
        return true;
    }
    bool advanceSlotAlarm(Slot& slot,unsigned index){
        if(slot.effect.destroyRequested)return true;
        bool eligible=true;
        if(!eventEligible(slot,eligible))return false;
        if(!eligible)return true;
        slot.effect.advanceAlarm(index);
        if(alarm_&&!alarm_(context_,slot.handle,slot.sourceId,slot.effect)){succeeded_=false;return false;}
        if(slot.effect.destroyRequested&&destroyed_&&!destroyed_(context_,slot.handle,slot.sourceId,slot.effect)){
            succeeded_=false;return false;
        }
        return true;
    }
    bool eventEligible(const Slot& slot,bool& eligible){
        if(eligible_&&!eligible_(context_,slot.handle,slot.sourceId,eligible)){
            succeeded_=false;return false;
        }
        return true;
    }
    Slot slots_[Capacity];unsigned order_[Capacity]{},count_=0;Handle next_=1;
    bool succeeded_=true;
    // Source frame cleanup is explicit (normally Draw entry), not each phase
    // or the next Create. Unbound component fixtures retain eager cleanup.
    bool deferCleanup_=false;
    void* context_=nullptr;
    bool (*population_)(void*,unsigned&)=nullptr;
    bool (*eligible_)(void*,Handle,std::uint32_t,bool&)=nullptr;
    bool (*animationEligible_)(void*,Handle,std::uint32_t,bool&)=nullptr;
    bool (*birth_)(void*,Handle,const Effect&,std::uint32_t&)=nullptr;
    bool (*created_)(void*,Handle,std::uint32_t,const Effect&)=nullptr;
    bool (*retire_)(void*,Handle,std::uint32_t,const Effect&)=nullptr;
    bool (*animation_)(void*,Handle,std::uint32_t,const Effect&)=nullptr;
    bool (*step_)(void*,Handle,std::uint32_t,const Effect&)=nullptr;
    bool (*alarm_)(void*,Handle,std::uint32_t,const Effect&)=nullptr;
    bool (*destroyed_)(void*,Handle,std::uint32_t,const Effect&)=nullptr;
};
}
#endif

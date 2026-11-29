#include "core/GameplayWorld.h"
#include "core/EventScheduler.h"
#include <cassert>
#include <fstream>
#include <iterator>
#include <vector>
#include <cstdio>
using namespace downwell;
static void equalRandom(const GameMakerRandom& a,const GameMakerRandom& b){assert(a.drawCount()==b.drawCount());for(unsigned i=0;i<16;++i)assert(a.stateWord(i)==b.stateWord(i));}
template<class World> static void flashFailure(World& world){
    unsigned bursts=0;
    while(world.emitFlashBurst({},{}))assert(++bursts<9);
    assert(!world.effectsSucceeded());
    const auto random=world.randomState();
    const auto births=world.flashEffects().birthSequence().next;
    assert(!world.emitFlashBurst({},{}));
    assert(!world.emitSmokeBurst({},{}));
    equalRandom(random,world.randomState());
    world.step(0);
    equalRandom(random,world.randomState());
    assert(world.flashEffects().birthSequence().next==births);
}
int main(){
    // Native world: fixture births during generation belong to a later Step.
    GameplayWorld world(0,true,0,false);
    world.configureEnemyRandom(GameMakerRandom(84));
    bool born=false;
    world.configureGenerationStep([](void* context,GameplayWorld& w,GameMakerRandom&,int){
        auto& born=*static_cast<bool*>(context);
        if(!born){born=true;return w.emitSmokeBurst(downwell::Fixed16::fromInteger(240),downwell::Fixed16::fromInteger(176));}
        return true;
    },&born);
    world.step(0);assert(born && world.effectsSucceeded() && world.smokeEffects().size()>=4);
    world.smokeEffects().visitNewest([](auto,const auto& e){assert(!e.allSet && e.frame16==0);});
    auto random=world.randomState();
    auto expected=world.smokeEffects();
    auto phase=expected.beginPhase();assert(expected.advanceAnimation(phase)&&expected.step(phase,random));
    world.step(0);assert(world.effectsSucceeded());equalRandom(world.randomState(),random);
    world.smokeEffects().visitNewest([&](auto handle,const auto& e){
        const auto* r=expected.get(handle);assert(r && e.allSet);
        assert(e.xx==r->xx && e.yy==r->yy);
        assert(e.frame16==r->frame16 && e.rate16==r->rate16);
    });
    for(unsigned i=0;i<100;++i)world.step(0);
    assert(world.effectsSucceeded() && world.smokeEffects().size()==0);

    // Retry reconstructs GameplayWorld in place. It must not reuse the old
    // world's effect keys, unlike a genuinely new independent identity domain.
    assert(world.emitSmokeBurst({}, {})&&world.emitFlashBurst({}, {}));
    const auto smokeSequence=world.smokeEffects().birthSequence();
    const auto flashSequence=world.flashEffects().birthSequence();
    world.restartFromResults(DeathMenuSequence::Action::Retry,84,0);
    assert(world.effectsSucceeded());
    assert(world.smokeEffects().birthSequence().next==smokeSequence.next);
    assert(world.flashEffects().birthSequence().next==flashSequence.next);
    assert(world.emitSmokeBurst({}, {})&&world.emitFlashBurst({}, {}));
    world.smokeEffects().visitNewest([&](auto key,const auto&){assert(key>=smokeSequence.next);});
    for(unsigned i=0;i<32;++i)if(world.flashEffects().slot(i).handle)
        assert(world.flashEffects().slot(i).handle>=flashSequence.next);
    flashFailure(world);

    // Scheduler cutoff must follow alarm births and precede ordinary-Step births.
    InstanceStore<1> instances;instances.create(1,1,1,false);auto* instance=instances.find(1);
    instance->alarms.set(0,1);
    SmokeEffects<8> owner;GameMakerRandom rng(12);
    SmokeEffects<8>::Phase cutoff{};unsigned alarmBirth=0,stepBirth=0;
    EventScheduler<1>::runStep(instances,[](const auto&){return AlarmBank::allEvents;},
        [&](auto&,StepEvent e){if(e.phase==StepEventPhase::alarm)alarmBirth=owner.create({}, {},rng);
            if(e.phase==StepEventPhase::step)stepBirth=owner.create({}, {},rng);},
        [&](StepEventPhase phase){if(phase==StepEventPhase::step)cutoff=owner.beginPhase();});
    assert(owner.step(cutoff,rng));assert(owner.get(alarmBirth)->allSet && !owner.get(stepBirth)->allSet);

    std::puts("Smoke worlds: Create RNG, generation/phase exclusion, next-step motion and exhaustion passed");
}

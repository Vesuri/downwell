#include "core/RunSession.h"
#include <cassert>
#include <cstdio>
extern "C" { volatile unsigned long gDownwellProfileDamageBirths=0; }
static unsigned active=profileEnemyContact, calls[profilePhaseCount]{};
unsigned downwellProfileEnter(unsigned phase){unsigned previous=active;active=phase;++calls[phase];return previous;}
void downwellProfilePhase(unsigned phase){active=phase;}
int main(){
    downwell::RunSession run;
    assert(run.contactDamageNumber(128,-128,0,0,240,176));
    const auto* number=run.damageNumbers.atNewest(0);
    assert(number->direction==45*65536&&number->amount==1); // Q8 (0.5, -0.5) from (0, 0).
    assert(run.stepDamageNumbers(run.damageNumbers.beginPhase()));
    assert(active==profileEnemyContact);
    for(unsigned i=1;i<8;++i)assert(run.createDamageNumber(downwell::Fixed16{},downwell::Fixed16{},0,0));
    assert(!run.createDamageNumber(downwell::Fixed16{},downwell::Fixed16{},0,0)&&!run.effectsSucceeded);
    assert(active==profileEnemyContact);
#if defined(DOWNWELL_PROBES) || defined(DOWNWELL_FPSCOUNT)
    assert(gDownwellProfileDamageBirths==8); // Failed allocation is not a birth.
#else
    assert(gDownwellProfileDamageBirths==0);
#endif
#ifdef DOWNWELL_PROBES
    assert(calls[profileContactDirection]==1&&calls[profileDamageNumberCreate]==9&&calls[profileDamageNumberStep]==1);
#else
    for(auto count:calls)assert(count==0);
#endif
    std::puts("Damage probes: unchanged state, successful births only, enclosing phase restored");
}

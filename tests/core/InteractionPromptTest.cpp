// W3.20: InteractionPrompt's threshold comparisons equal the binary64
// compareRunnerReal form they replace, near each threshold and over long
// random sign-prompt sequences.
#include "core/InteractionPrompt.h"
#include "core/RunnerRealComparison.h"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace downwell;
static MotionBinary64 real(HudReal value){
    if(!value.mantissa)return {};
    return {(unsigned(value.exponent+1023)<<20)|(std::uint32_t(value.mantissa>>32)&0xfffffu),std::uint32_t(value.mantissa)};
}
static HudReal hud(std::uint64_t bits){
    if(!bits)return {};
    return {(bits&0xfffffffffffffULL)|(1ULL<<52),int(bits>>52)-1023};
}
static int reference(HudReal phase,HudReal constant){
    int order;assert(compareRunnerReal(real(phase),real(constant),order));return order;
}
// The binary64 step being replaced.
struct ReferencePrompt {
    HudReal phase;
    void step(bool eligible){
        const auto two=HudReal::integer(2);
        if(eligible){
            if(reference(phase,two)<0)phase=two;
            if(reference(phase,{0x14666666666666ULL,2})<=0)phase=phase.add({0x13333333333333ULL,-2});
        }else{
            phase=phase.add({0x1999999999999aULL,-4});
            if(reference(phase,two)>0)phase=phase.subtract(two);
        }
    }
};
int main(){
    const HudReal constants[2]={HudReal::integer(2),{0x14666666666666ULL,2}};
    const InteractionPrompt::Bounds bounds[2]={InteractionPrompt::twoBounds,InteractionPrompt::limitBounds};
    unsigned long long checks=0;
    for(unsigned c=0;c<2;++c){
        const std::uint64_t centre[3]={
            (std::uint64_t(real(bounds[c].below).high)<<32)|real(bounds[c].below).low,
            (std::uint64_t(real(bounds[c].above).high)<<32)|real(bounds[c].above).low,
            (std::uint64_t(real(constants[c]).high)<<32)|real(constants[c]).low};
        for(auto m:centre)for(std::int64_t d=-(1<<20);d<=(1<<20);++d){
            const auto v=hud(m+std::uint64_t(d));
            assert(InteractionPrompt::order(v,bounds[c])==reference(v,constants[c]));++checks;
        }
        // Every 2^-20 step over [0, 8].
        for(std::uint32_t i=0;i<=(8u<<20);++i){
            double x=double(i)/double(1u<<20);std::uint64_t b;std::memcpy(&b,&x,8);
            const auto v=hud(b);
            assert(InteractionPrompt::order(v,bounds[c])==reference(v,constants[c]));++checks;
        }
    }
    std::uint32_t seed=1;unsigned long steps=0;
    for(unsigned run=0;run<2000;++run){
        InteractionPrompt prompt;ReferencePrompt oracle;
        for(unsigned tick=0;tick<4000;++tick){
            seed=seed*1103515245u+12345u;
            const bool eligible=((seed>>16)%(run%7+2))!=0;
            assert(prompt.step(eligible));oracle.step(eligible);++steps;
            assert(prompt.phase.equal(oracle.phase)&&prompt.frame()==oracle.phase.floor());
        }
    }
    std::printf("Interaction prompt: %llu threshold comparisons and %lu prompt steps equal the binary64 form\n",checks,steps);
}

#ifndef DOWNWELL_RUNNER_SPATIAL_STATES_H
#define DOWNWELL_RUNNER_SPATIAL_STATES_H
#include "RunnerSpatialState.h"
#include "PreparedTerrainBirthBounds.h"
#include "RunnerValueRead.h"
namespace downwell {
template<class State,unsigned Capacity,unsigned First,unsigned Last>
class RunnerSpatialStates {
    State values_[Capacity]{};
public:
    using Read=const State*;
    struct Edit {State& value;State& get(){return value;}};
    Read read(unsigned slot)const{return &values_[slot];}
    Edit edit(unsigned slot){return {values_[slot]};}
    template<bool> Edit editDomain(unsigned slot){return edit(slot);}
    std::uint32_t flags(unsigned slot)const{return values_[slot].flags;}
    bool special(unsigned slot)const{return values_[slot].special;}
    unsigned kind(unsigned slot)const{return values_[slot].kind;}
    bool capture(unsigned slot){auto& s=values_[slot];s.previous={s.x,s.y};return true;}
    void fresh(unsigned slot,const State& state){values_[slot]=state;values_[slot].previous={state.x,state.y};}
    void cache(unsigned slot,const decltype(State{}.bounds)& box,PreparedTerrainBirthBounds::Key){values_[slot].bounds=box;}
    template<class T> bool bind(T&){return true;}
    void geometry(const PreparedTerrainBirthBounds&){}
    template<unsigned N> void prepare(const PreparedObjectDefaults<N>&){}
    bool valid()const{return true;}
    void clear(){}
};
}
#endif

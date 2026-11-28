#include "core/PlayerDamageNumbers.h"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace downwell;
static Fixed16 n(int v){return Fixed16::fromInteger(v);}
struct Hooks {
    std::vector<unsigned> births,retired,positions;
    unsigned failBirth=0,failRetire=0,failPosition=0;
    Fixed16 lastX,lastY;
    bool birth(unsigned h,Fixed16 x,Fixed16 y){births.push_back(h);lastX=x;lastY=y;return h!=failBirth;}
    bool retire(unsigned h,const PlayerDamageNumber&){retired.push_back(h);return h!=failRetire;}
    bool position(unsigned h,bool x,const PlayerDamageNumber&){positions.push_back(h*2+unsigned(x));return h!=failPosition;}
};
int main(){
    PlayerDamageNumbers<3> owner;Hooks hooks;unsigned previous=0;
    for(unsigned run=0;run<256;++run){
        const auto empty=owner.beginPhase();
        const auto a=owner.createFromPlayer(n(240),n(500),1,90*65536,hooks);
        assert(a>previous&&owner.get(a)&&owner.get(a)->y==n(496));
        assert(owner.get(a)->amount==1&&owner.get(a)->direction==90*65536);
        assert(owner.step(empty,hooks)&&hooks.positions.empty());
        const auto first=owner.beginPhase();
        const auto b=owner.create(n(250),n(600),hooks);assert(b==a+1);
        assert(owner.advanceAlarm(first,0,hooks));
        assert(owner.get(a)->alarm0==59&&owner.get(b)->alarm0==60);
        assert(owner.step(first,hooks)&&hooks.positions==std::vector<unsigned>({a*2,a*2+1}));
        assert(owner.get(a)->x==n(240)); // lengthdir_x(2, 90) is zero.
        hooks.positions.clear();
        const auto all=owner.beginPhase();
        assert(owner.step(all,hooks)&&hooks.positions==std::vector<unsigned>({b*2,b*2+1,a*2,a*2+1}));
        assert(owner.get(b)->x==n(252)); // Direction 0: +2.
        std::vector<unsigned> drawn;
        assert(owner.visitNewest([&](auto h,const auto&){drawn.push_back(h);return true;}));
        assert(drawn==std::vector<unsigned>({b,a}));
        assert(!owner.visitNewest([](auto,const auto&){return false;}));
        assert(owner.valid()); // Draw adapter failure is latched by its world.
        owner.get(a)->alarm0=1;
        assert(owner.advanceAlarm(all,0,hooks)&&!owner.get(a)&&owner.get(b)&&owner.size()==1);
        const auto c=owner.create(n(0),n(0),hooks);assert(c==b+1&&!owner.get(a));
        // Slot reuse cannot make an old phase include the new lifetime.
        hooks.positions.clear();assert(owner.step(all,hooks));
        assert(hooks.positions==std::vector<unsigned>({b*2,b*2+1}));
        assert(owner.clear(hooks)&&!owner.get(b)&&!owner.get(c)&&owner.size()==0);
        previous=c;hooks={};
    }
    {
        PlayerDamageNumbers<2> fields;Hooks h;
        // Four is subtracted before the birth hook sees the coordinates.
        const auto id=fields.createFromPlayer(n(240),n(1000),1,0,h);
        assert(id&&fields.get(id)->y==n(996)&&h.lastY==n(996)&&h.lastX==n(240));
        const auto second=fields.create({}, {},h);assert(second);
        assert(!fields.create({}, {},h)&&!fields.valid()&&h.births.size()==2);
        assert(!fields.step(fields.beginPhase(),h)&&h.positions.empty());
        assert(fields.clear(h)&&fields.valid());
        assert(fields.create({}, {},h)>second);
    }
    {
        PlayerDamageNumbers<3> fields;Hooks h;h.failBirth=1;
        assert(!fields.create({}, {},h)&&!fields.valid()&&fields.size()==1);
        assert(fields.clear(h)&&h.retired==std::vector<unsigned>{1});
        h.failBirth=0;
        auto a=fields.create({}, {},h),b=fields.create({}, {},h);assert(a==2&&b==3);
        h.failPosition=b;
        assert(!fields.step(fields.beginPhase(),h)&&!fields.valid());
        assert(h.positions==std::vector<unsigned>{b*2});
        h.failRetire=a;
        assert(!fields.clear(h)); // b retired; a failure remains recoverable.
        h.failRetire=0;assert(fields.clear(h));
        assert(h.retired==std::vector<unsigned>({1,b,a,a}));
    }
    {
        // y - 4 below the Q16 range fails before any birth.
        PlayerDamageNumbers<2> fields;Hooks h;
        assert(!fields.createFromPlayer({},Fixed16::raw(-0x7fffffff-1),1,0,h));
        assert(h.births.empty()&&!fields.valid());
    }
    std::puts("Damage-number ownership: 256 room cycles, wrapper coordinates, phase cutoffs, stale keys, publication/cleanup failures passed");
}

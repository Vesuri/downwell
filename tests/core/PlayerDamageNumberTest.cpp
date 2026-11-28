#include "core/PlayerDamageNumber.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <vector>
using namespace downwell;
static Fixed16 q(double v){return Fixed16::raw(std::int32_t(std::lround(v*65536)));}
struct Draw {
    struct Text {Fixed16 x,y;std::int32_t amount;int color;};
    std::vector<int> events;std::vector<Text> texts;
    int currentColor=99,currentAlign=99,fail=0;
    void align(int v){currentAlign=v;events.push_back(10+v);}
    void color(int v){currentColor=v;events.push_back(v);}
    bool text(Fixed16 x,Fixed16 y,std::int32_t amount){
        assert(currentAlign==1);events.push_back(1000);texts.push_back({x,y,amount,currentColor});
        return int(texts.size())!=fail;
    }
};
// The Q16 recurrence, written out: xsp = lengthdir_x(2, dir) on the first
// Step, then y -= ysp, x += xsp, both speeds * 0.8 rounded to nearest.
static std::int32_t damp(std::int32_t v){
    const std::int64_t p=std::int64_t(v<0?-v:v)*52429;
    const std::int32_t r=std::int32_t((p+0x8000)>>16);
    return v<0?-r:r;
}
int main(){
    double worstX=0,worstY=0;
    for(unsigned sample=0;sample<256;++sample){
        PlayerDamageNumber effect;
        const double px=240.125+double(sample)/16,py=-96.375+double(sample)*4;
        effect.create(q(px),q(py));
        assert(effect.amount==0&&effect.direction==0&&effect.xSpeed==Fixed16::fromInteger(999)&&effect.alarm0==60);
        const std::int32_t direction=std::int32_t(sample)*92160; // 1.40625 degrees apart
        assert(effect.assignDamage(1+sample%4,direction));
        std::int32_t x=q(px).v,y=q(py).v,vx=FixedTrig::lengthdir(false,2*65536,direction),vy=3*65536;
        double fx=px,fy=py,fvx=2*std::cos(direction/65536.0*M_PI/180),fvy=3;
        unsigned publications=0;
        for(unsigned tick=0;tick<59;++tick){
            effect.advanceAlarm(1);assert(effect.alarm0==60-int(tick));
            effect.advanceAlarm(0);assert(!effect.destroyRequested);
            const std::int32_t beforeX=x;
            y-=vy;x+=vx;fy-=fvy;fx+=fvx;
            assert(effect.step([&](bool horizontal,const auto& state){
                assert(horizontal==bool(publications&1));++publications;
                assert(state.y.v==y&&state.x.v==(horizontal?x:beforeX));
                assert(state.ySpeed.v==vy&&state.xSpeed.v==vx);
                return true;
            }));
            vy=damp(vy);vx=damp(vx);fvy*=0.8;fvx*=0.8;
            assert(effect.x.v==x&&effect.y.v==y&&effect.xSpeed.v==vx&&effect.ySpeed.v==vy);
            worstX=std::fmax(worstX,std::fabs(x/65536.0-fx));worstY=std::fmax(worstY,std::fabs(y/65536.0-fy));
        }
        assert(publications==118);
        Draw draw;
        assert(effect.draw(draw)&&draw.texts.size()==5&&draw.currentAlign==0&&draw.currentColor==255);
        assert((draw.events==std::vector<int>{11,0,1000,1000,1000,1000,255,1000,10}));
        for(unsigned i=0;i<5;++i){
            const auto& t=draw.texts[i];
            assert(t.x.v==x+(i==0?65536:i==1?-65536:0)&&t.y.v==y+(i==2?65536:i==3?-65536:0));
            assert(t.amount==effect.amount&&t.color==(i==4?255:0));
        }
        effect.advanceAlarm(0);assert(effect.destroyRequested&&effect.alarm0==0);
        assert(effect.step([&](bool,const auto&){assert(false);return false;}));
        Draw retired;assert(effect.draw(retired)&&retired.events.empty());
    }
    // The Q16 motion stays within a hundredth of a pixel of exact reals.
    assert(worstX<0.01&&worstY<0.01);
    {
        PlayerDamageNumber effect;effect.create(q(0.25),q(0.5));
        effect.alarm0=0;effect.advanceAlarm(0);assert(effect.alarm0==-1&&!effect.destroyRequested);
        effect.advanceAlarm(0);assert(effect.alarm0==-1);
    }
    for(bool failX:{false,true}){
        PlayerDamageNumber effect;effect.create(q(10.25),q(20.5));
        unsigned calls=0;
        assert(!effect.step([&](bool x,const auto&){++calls;return x!=failX;}));
        assert(!effect.valid&&calls==unsigned(failX?2:1));
        assert(effect.y==q(17.5)&&effect.x==(failX?q(12.25):q(10.25)));
        assert(effect.ySpeed==q(3)&&effect.xSpeed==q(2)); // No damping after failure.
        assert(!effect.step([](bool,const auto&){return true;}));
    }
    {
        // A position step that would leave the Q16 range fails.
        PlayerDamageNumber effect;effect.create(Fixed16::raw(0x7fffffff),Fixed16{});
        assert(!effect.step([](bool,const auto&){return true;})&&!effect.valid);
    }
    for(int failure=1;failure<=5;++failure){
        PlayerDamageNumber effect;effect.create({}, {});
        Draw draw;draw.fail=failure;assert(!effect.draw(draw)&&int(draw.texts.size())==failure&&draw.currentAlign==1);
    }
    std::printf("Player damage numbers: 15104 Q16 steps (worst %.5f, %.5f px from reals), publication order, alarm lifetime, outline commands and failures passed\n",
        worstX,worstY);
}

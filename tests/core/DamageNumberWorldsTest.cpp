#include "core/GameplayWorld.h"
#include <cassert>
#include <vector>
#include <cstdio>
using namespace downwell;
static auto n(int v){return MotionBinary64::fromInteger(v);}
static PlayerDamageNumber snapshot(const PlayerDamageNumbers<8>& owner){
    PlayerDamageNumber result;unsigned count=0;
    assert(owner.visitNewest([&](auto,const auto& e){result=e;++count;return true;}));assert(count==1);return result;
}
int main(){
    // These machine-gun trajectory fixtures predate W1.4's compact guns.
    GameplayWorld::compactGunsAdmitted=false;
    GameplayWorld::compactTimeStopAdmitted=false; // and W1.5 time-stop
    {
        // Inject failure at the synchronous generation boundary. Earlier
        // creation is retained, but bullets and later phases must not advance.
        GameplayWorld encounter(0,true,0,false);
        for(unsigned tick=0;tick<100 && !encounter.bulletCount();++tick)
            encounter.step(tick%10<5?4:0);
        assert(encounter.bulletCount()>0);
        struct Failure { unsigned calls=0; int bulletY=0; } failure;
        encounter.configureGenerationStep([](void* context,GameplayWorld& world,GameMakerRandom&,int){
            auto& state=*static_cast<Failure*>(context);
            ++state.calls;
            state.bulletY=world.bulletAt(0).y;
            assert(world.configureEnemy(0,116,153,1,0,0,0,15,0));
            return false;
        },&failure);
        encounter.step(0);
        assert(!encounter.generationSucceeded() && failure.calls==1);
        assert(encounter.enemyCount()==1 && encounter.enemyAt(0).active);
        assert(encounter.bulletAt(0).y==failure.bulletY);
        assert(encounter.health()==4); // No later contact with the created bat.
        const auto stoppedTick=encounter.tick();
        encounter.step(4);
        assert(encounter.tick()==stoppedTick && failure.calls==1);
        assert(encounter.bulletAt(0).y==failure.bulletY);
    }
    {
        // Capacity fixture: retain emitted shots outside all collision
        // geometry and refill ammo. This is not a natural combat replay.
        // W1.19: a shot into the full pool is dropped; play goes on.
        GameplayWorld encounter(0,true,0,false);
        unsigned generationCalls=0;
        encounter.configureGenerationStep([](void* context,GameplayWorld&,GameMakerRandom&,int){
            ++*static_cast<unsigned*>(context);return true;
        },&generationCalls);
        unsigned fullTicks=0,shotsWhileFull=0;
        for(unsigned tick=0;tick<1000;++tick){
            const_cast<PlayerMotion&>(encounter.player()).increaseAmmoCapacity(1);
            for(unsigned i=0;i<encounter.bulletSlotEnd();++i){
                auto& bullet=const_cast<GameplayWorld::BulletState&>(encounter.bulletAt(i));
                if(bullet.active){bullet.x=1000;bullet.y=0;bullet.trajectory.reset(1000,0,false);}
            }
            const bool full=encounter.bulletCount()==GameplayWorld::bulletCapacity;
            const auto shots=encounter.player().shots(),before=generationCalls;
            encounter.step(tick%10<5?4:0);
            assert(encounter.effectsSucceeded()&&generationCalls==before+1);
            assert(encounter.bulletCount()<=GameplayWorld::bulletCapacity);
            if(full){++fullTicks;shotsWhileFull+=encounter.player().shots()-shots;}
        }
        assert(fullTicks>0&&shotsWhileFull>0);
    }
    {
        RunSession session;
        assert(session.contactDamageNumber(128,-128,0,0,240,176));
        auto effect=snapshot(session.damageNumbers);
        assert(effect.x==Fixed16::raw(0xf08000) && effect.y==Fixed16::raw(0xab8000)); // 240.5, 171.5
        assert(effect.direction==45*65536 && effect.amount==1);
    }
    {
        GameplayWorld encounter(0,true,0,false);
        assert(encounter.configureEnemy(0,116,153,1,0,0,0,15,0));
        encounter.step(0);
        assert(encounter.health()==3 && encounter.effectsSucceeded());
        auto effect=snapshot(encounter.damageNumbers());
        assert(effect.alarm0==60 && effect.xSpeed==PlayerDamageNumber::unstarted);
        assert(effect.x==Fixed16::fromInteger(240) && effect.y==Fixed16::fromInteger(172));
        encounter.step(0);
        assert(encounter.health()==3 && encounter.damageNumbers().size()==1);
        assert(encounter.damageNumbers().atNewest(0)->alarm0==59);
    }
    {
        GameplayWorld encounter(0,true,0,false);
        for(unsigned i=0;i<8;++i)assert(encounter.emitDamageNumber(n(240),n(176),n(1),{}));
        assert(encounter.configureEnemy(0,116,153,1,0,0,0,15,0));
        encounter.step(0);
        assert(encounter.health()==3 && !encounter.effectsSucceeded());
        assert(encounter.damageNumbers().size()==8);
    }
    {
        // Explicit capacity fault, not a natural enemy reward value.
        GameplayWorld encounter(0,false,10000,false);
        assert(encounter.configureEnemy(0,116,153,0,3,0,0,15,
            int(GameplayWorld::gemCapacity+1)*10));
        assert(encounter.configureEnemy(1,116,153,0,3,0,0,15,0));
        encounter.step(0);
        assert(!encounter.effectsSucceeded());
        assert(encounter.gemCount()==GameplayWorld::gemCapacity);
        assert(encounter.enemyAt(0).active&&encounter.enemyAt(0).health==15);
        assert(encounter.enemyAt(1).active&&encounter.enemyAt(1).health==15);
        assert(encounter.enemiesDefeated()==0&&encounter.player().speedYFixed()>=0);
    }
    {
        GameplayWorld encounter(0,false,10000,false);
        assert(encounter.configureEnemy(0,116,153,0,12,0,0,1,
            int(GameplayWorld::gemCapacity+1)*10));
        assert(encounter.configureEnemy(1,116,153,0,12,0,0,1,0));
        encounter.step(4); // Replay fire bit; first shot's segment reaches y=12.
        assert(!encounter.effectsSucceeded()&&encounter.gemCount()==GameplayWorld::gemCapacity);
        assert(encounter.enemyAt(0).active&&encounter.enemyAt(0).health==-8);
        assert(encounter.enemyAt(1).active&&encounter.enemyAt(1).health==1);
        assert(encounter.enemiesDefeated()==0&&encounter.bulletCount()==1);
        assert(encounter.bulletAt(0).y==4&&encounter.bulletAt(0).trajectory.y.pixel==4);
    }
    GameplayWorld target(0,true,0,false);bool born=false;
    target.configureGenerationStep([](void* context,GameplayWorld& world,GameMakerRandom&,int){
        auto& born=*static_cast<bool*>(context);
        if(born)return true;born=true;
        return world.emitDamageNumber(n(240),n(1250),n(1),n(45));
    },&born);
    target.step(0);assert(born&&target.effectsSucceeded());
    auto birth=snapshot(target.damageNumbers());
    assert(birth.xSpeed==PlayerDamageNumber::unstarted&&birth.alarm0==60&&birth.y==Fixed16::fromInteger(1246));
    for(unsigned tick=0;tick<60;++tick){
        if(tick==10)assert(target.emitCorpseExpiry({},{}));
        target.step(0);
        assert(target.effectsSucceeded());
        std::vector<unsigned> order;
        assert(target.visitForegroundEffects([&](const auto&){order.push_back(1);return true;},
            [&](const auto&){order.push_back(2);return true;}));
        assert(order==(tick==59?std::vector<unsigned>{}:tick>=10&&tick<49?
            std::vector<unsigned>{1,2}:std::vector<unsigned>{2}));
        if(tick==59){assert(target.damageNumbers().size()==0);break;}
        auto b=snapshot(target.damageNumbers());
        assert(b.alarm0==59-int(tick));
        assert(b.xSpeed!=PlayerDamageNumber::unstarted);
    }
    assert(target.emitDamageNumber({}, {},n(1),{})&&target.emitCorpseExpiry({},{}));
    const auto oldNumber=target.damageNumbers().atNewest(0)->drawBirth;
    const auto oldExpiry=target.corpseExpiryEffects().atNewest(0)->drawBirth;
    unsigned oldKey=0;
    assert(target.damageNumbers().visitNewest([&](auto key,const auto&){oldKey=key;return true;}));
    target.restartFromResults(DeathMenuSequence::Action::Retry,84,0);
    assert(target.effectsSucceeded()&&target.damageNumbers().size()==0&&target.corpseExpiryEffects().size()==0);
    assert(target.emitDamageNumber({}, {},n(1),{})&&target.emitCorpseExpiry({},{}));
    assert(target.damageNumbers().atNewest(0)->drawBirth>oldNumber&&target.corpseExpiryEffects().atNewest(0)->drawBirth>oldExpiry);
    assert(target.damageNumbers().visitNewest([&](auto key,const auto&){assert(key>oldKey);return true;}));
    std::puts("Damage-number worlds: native-world contact births/immunity/capacity, phase eligibility, 60-tick lifetime and reset passed");
}

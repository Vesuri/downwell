#ifndef DOWNWELL_CORE_CATACOMB_SCENERY_H
#define DOWNWELL_CORE_CATACOMB_SCENERY_H
#include <cstdint>
namespace downwell {
// C1.2 area two's builder scenery and hazards: spikeTrap (102),
// catacombThings (297), Cobweb (299) and Chain (300). The builder already
// drew every Create RNG word (catacombThings' irandom(4) frame); the events
// here are the VM bodies, with the world's queries and effects behind Ops.
// objSpike_n (97) has no record: no area-two pattern holds its 'A' symbol.

// spikeTrap: a subparentSolidWall (the world indexes its cell as a wall
// contact without wall art) whose spikes rise into the cell above.
// spikeImage is kept in exact tenths. Its binary64 sums 4 + 0.3k lie just
// below the decimal from k = 3 (6.999999999999998 at k = 10, so "< 7" still
// holds there) and the 0.5 decrements keep that error; no comparison other
// than "< 7" meets a value the tenths hold exactly.
struct CompactSpikeTrapRecord {
    int x=0,y=0;
    int image=0;      // image_index: 0 left end, 1 middle, 2 right end, 3 alone
    int rusty=0;      // 0, 1 (set by the left neighbour), then 2 or 3
    int spikeOut=0;   // 0 in, 1 triggered, 2 rising, 3 out, 4 falling
    int spikeTenths=0;
    int alarm[2]={-1,-1};
    std::uint32_t birth=0;
    bool allSet=false,shink=false,activated=false,live=false;
    int sprite()const{return rusty?574:573;} // sprSpikeTrapRusty once rusty
    bool spikesDrawn()const{return spikeOut&&!rusty;}
    // draw_sprite(sprite_index, ceil(spikeImage)): 7.3 rounds to 8, which
    // wraps to frame 0 of the eight.
    unsigned spikeFrame()const{return unsigned((spikeTenths+9)/10)&7u;}
    bool alarm0(){spikeOut=2;spikeTenths=40;return true;}
    bool alarm1(){spikeOut=4;return true;}
    // Ops: stopped(), boundToField(bool&), hardActivate(), hard(), level(),
    // trapAt(x,y) -> CompactSpikeTrapRecord* (place_meeting with mask16),
    // playerOnTop(bool&) (place_meeting(x, y-2, objPlayer_n) && grounded),
    // playerInSpikes(bool&) (collision_rectangle(x-7, y-8, x+7, y-16)),
    // damage() (scrTypicalDamage(global.spikeDmg, 3, 2)), sound(id),
    // flash() (emitMovingFx(x, y-6, 96, 0.7, 0, 0)), art() (appearance).
    template<class Random,class Ops> bool step(Random& random,Ops& ops){
        if(ops.stopped()){
            // alarmStop(2): held unless a time field holds the trap.
            bool bound=false;
            if(!ops.boundToField(bound))return false;
            if(!bound)for(int& a:alarm)if(a>0)++a;
            return true;
        }
        if(ops.hardActivate())activated=true;
        if(!allSet){
            const int before=image,beforeSprite=sprite();
            const bool right=ops.trapAt(x+16,y)!=nullptr;
            image=right?(ops.trapAt(x-16,y)?1:0):(ops.trapAt(x-16,y)?2:3);
            if(image==0||image==3||rusty){
                if(!rusty){
                    switch(ops.level()){
                        case 1:rusty=random.chooseIndexSmall(3)!=0;break;     // choose(0,1,1)
                        case 2:rusty=random.chooseIndexSmall(5)==4;break;     // choose(0,0,0,0,1)
                        default:rusty=0;break;
                    }
                }
                if(ops.hard())rusty=0;
                if(rusty){
                    if(auto* target=ops.trapAt(x+16,y)){
                        const int targetSprite=target->sprite();
                        target->rusty=1;target->allSet=false;
                        if(target->sprite()!=targetSprite&&!ops.artOf(*target))return false;
                    }
                }
            }
            if(rusty)rusty=random.chooseIndexSmall(5)==4?3:2; // choose(2,2,2,2,3)
            allSet=true;
            if((image!=before||sprite()!=beforeSprite)&&!ops.art())return false;
        }
        if(!spikeOut){
            bool on=false;
            if(!ops.playerOnTop(on))return false;
            if(on&&!ops.hard())activated=true;
            if(activated&&(!rusty||rusty==3)){
                spikeOut=1;spikeTenths=40;
                if(!rusty)alarm[0]=30;
                if(!ops.sound(190)||!ops.flash())return false;
                activated=false;
                if(spikesDrawn()&&!ops.art())return false;
            }
            return true;
        }
        const unsigned shown=spikesDrawn()?spikeFrame():8u;
        if(spikeOut==2){
            if(spikeTenths<=70){ // spikeImage < 7 (see above)
                spikeTenths+=3;
                if(!shink&&spikeTenths>55){
                    if(!ops.sound(189))return false; // bgmDuck(50, 0.3) is music (WM)
                    shink=true;
                }
            }else{spikeOut=3;shink=false;alarm[1]=30;}
        }
        if(spikeOut==4){
            if(spikeTenths>30)spikeTenths-=5;
            if(spikeTenths<40)spikeOut=0;
        }
        if((spikesDrawn()?spikeFrame():8u)!=shown&&!ops.art())return false;
        if(spikeTenths>50){
            bool hit=false;
            if(!ops.playerInSpikes(hit))return false;
            if(hit&&!ops.damage())return false;
        }
        return true;
    }
};

// catacombThings, Cobweb and Chain: their first Step settles the facing or
// the chain's length; afterwards only a chain changes (frame 1 once no wall
// is under it). They never leave the room.
struct CompactCatacombDecorRecord {
    int objectId=0,x=0,y=0;
    int frame=0;       // image_index
    int length=0;      // Chain's chainLength
    std::uint32_t birth=0;
    bool flip=false,allSet=false,live=false;
    int sprite()const{return objectId==297?575:objectId==299?580:581;}
    // Ops: wall(mask,x,y,bool&) (place_meeting with parentWall or, for the
    // cobweb, subparentSolidWall), art().
    template<class Ops> bool firstStep(Ops& ops){
        bool hit=false;
        if(objectId==297||objectId==299){
            // place_meeting(x+16, y, ...) with sprCatacombThings / mask16.
            if(!ops.wall(objectId==297?575:585,x+16,y,hit))return false;
            if(hit)flip=true;
        }else{
            for(;;){
                if(!ops.wall(586,x,y-length,hit))return false;
                if(hit)break;
                length+=16;
                if(length>160)break;
            }
        }
        allSet=true;
        return (!flip&&!length)||ops.art();
    }
    // Chain Step after allSet: image_index = 1 once nothing is below.
    template<class Ops> bool chainStep(Ops& ops){
        if(frame)return true;
        bool hit=false;
        if(!ops.wall(586,x,y+16,hit))return false;
        if(hit)return true;
        frame=1;
        return ops.art();
    }
};
}
#endif

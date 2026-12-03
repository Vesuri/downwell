#include "core/LaserColumnScan.h"
#include <cstdio>
#include <cstdlib>
// W3.12: the laser's memoized column test against the per-ask rescan, over
// random columns and the halving search's ask sequence, counting the point
// tests each one makes.
static void checkAt(bool ok,int line){if(!ok){std::fprintf(stderr,"Laser column check failed at line %d\n",line);std::abort();}}
#define check(ok) checkAt((ok),__LINE__)
int main(){
    unsigned long seed=1,fast=0,slow=0;unsigned rays=0;
    auto next=[&]{seed=seed*1103515245u+12345u;return unsigned(seed>>16)&0x7fff;};
    for(unsigned column=0;column<4000;++column){
        bool solid[700]{};
        const unsigned density=next()%40;
        for(auto& s:solid)s=next()%1000<density;
        const int top=int(next()%100),bottom=top+int(next()%300);
        const auto reference=[&](int py){++slow;return py>=0&&py<700&&solid[py];};
        const auto counted=[&](int py){++fast;return py>=0&&py<700&&solid[py];};
        // The halving search as stepLaserBullet asks it, both ways.
        downwell::LaserColumnScan scan(top);
        int distance=0,add=8,referenceDistance=0,referenceAdd=8;
        for(unsigned guard=0;guard<512;++guard){
            const bool a=scan.hits(top+distance+add,counted);
            const bool b=downwell::LaserColumnScan::referenceHits(top,top+referenceDistance+referenceAdd,reference);
            check(a==b);
            if(a){add/=2;if(add<1)add=1;}
            if(b){referenceAdd/=2;if(referenceAdd<1)referenceAdd=1;}
            distance+=add;referenceDistance+=referenceAdd;
            check(distance==referenceDistance);
            const bool p=scan.point(top+distance,counted),q=reference(top+distance);
            check(p==q);
            if(p||top+distance>bottom)break;
        }
        ++rays;
    }
    std::printf("Laser column: %u rays, %lu point tests instead of %lu\n",rays,fast,slow);
    check(fast*4<slow);
}

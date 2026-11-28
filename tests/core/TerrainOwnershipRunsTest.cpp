#include "core/TerrainOwnershipRuns.h"
#include "OwnedTerrainFixture.h"
#include "core/NativeTerrainLifetimes.h"
#include "core/RunnerSpatialLifetimes.h"
#include "core/RunnerRoomMembership.h"
#include "core/RunnerRunRoomMembership.h"
#include <tuple>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
using Store=downwell::TerrainOwnershipRuns<64>;
static void requireAt(bool ok,unsigned line){if(!ok){std::fprintf(stderr,"terrain check failed at line %u\n",line);std::abort();}}
#define require(ok) requireAt((ok),__LINE__)
static bool same(const Store::Identity& a,const Store::Identity& b){
    return a.handle.slot==b.handle.slot&&a.handle.generation==b.handle.generation&&
        a.object==b.object&&a.x==b.x&&a.y==b.y&&a.creationCode==b.creationCode&&a.source==b.source;
}
// Stand-in for independently captured publication order and common state.
// The ownership container must never reconstruct it from current geometry.
struct Publication {
    downwell::RunnerRegistrationOrder order;
    unsigned flags=0;
    Publication shifted(unsigned offset)const{
        Publication result=*this;
        result.order.low+=offset;if(result.order.low<order.low)++result.order.high;
        return result;
    }
    bool same(const Publication& b)const{
        return order.low==b.order.low&&order.high==b.order.high&&flags==b.flags;
    }
};
static void publicationRuns(){
    using Runs=downwell::TerrainOwnershipRuns<64,Publication>;
    Runs runs;
    struct Cell {Store::Identity id;Publication publication;};
    std::vector<Cell> cells;
    unsigned comparisons=0;
    auto compare=[&]{
        require(runs.size()==cells.size());unsigned ordinal=0;
        require(runs.visit([&](const auto& id){
            const auto& expected=cells.at(ordinal++);
            require(id.handle.slot==expected.id.handle.slot&&id.handle.generation==expected.id.handle.generation&&
                id.object==expected.id.object&&id.x==expected.id.x&&id.y==expected.id.y&&
                id.creationCode==expected.id.creationCode&&id.source==expected.id.source);
            Publication p;require(runs.publication(id.handle,p)&&p.same(expected.publication));
            return true;
        }));
        require(ordinal==cells.size()&&runs.runCount()<=runs.size());
        for(unsigned i=0;i<cells.size();++i){const auto h=runs.handle(i);
            require(h.slot==cells[i].id.handle.slot&&h.generation==cells[i].id.handle.generation);
        }
        ++comparisons;
    };
    auto append=[&](unsigned slot,unsigned generation,int x,Publication p){
        require(runs.append({slot,generation},60,x,32,0,-1,p));
        cells.push_back({{{slot,generation},60,x,32,-1,0},p});compare();
    };
    auto change=[&](unsigned ordinal,Publication p){
        require(runs.changePublication(cells[ordinal].id.handle,p));
        cells[ordinal].publication=p;compare();
    };
    auto retire=[&](unsigned ordinal){
        require(runs.retire(cells[ordinal].id.handle));cells.erase(cells.begin()+ordinal);compare();
    };
    const Publication base{{0xffffffe0u,7},0x8008};
    for(unsigned i=0;i<64;++i)append(i,i+1,int(i)*16,base.shifted(i));
    require(runs.runCount()==1);
    // No-op updates must not fragment the authoritative run.
    for(unsigned i=0;i<64;++i)change(i,cells[i].publication);
    require(runs.runCount()==1);
    // A changed cell separates common state on both sides, even at full
    // population. There is no smaller exception pool that can exhaust first.
    change(31,{{5,19},2});require(runs.runCount()==3);
    for(unsigned i=0;i<64;++i)change(i,{{i*17u,29},i});
    require(runs.runCount()==64);
    while(!cells.empty())retire(0);
    // Splits must ignore holes whose slots now belong to newer identities.
    for(unsigned i=0;i<64;++i)append(i,100+i,-int(i)*16,base.shifted(i));
    for(unsigned i=63;i;--i)if(i&1)retire(i);
    for(unsigned i=1;i<64;i+=2)append(i,200+i,int(i)*32,{{i,0},99});
    for(unsigned i=0;i<32;++i)change(i,{{i,1},17});
    unsigned random=91823,generation=1000;
    for(unsigned i=0;i<4096;++i){
        random=random*1664525u+1013904223u;
        const unsigned ordinal=(random>>8)%cells.size();
        if(random&1)change(ordinal,{{random,generation},random>>24});
        else {const unsigned slot=cells[ordinal].id.handle.slot;retire(ordinal);
            append(slot,generation++,int(slot)*16,{{random,9},0});}
    }
    const auto old=cells[0].id.handle;retire(0);
    Publication untouched{{11,12},13};
    require(!runs.publication(old,untouched)&&untouched.same({{11,12},13}));
    require(!runs.changePublication(old,{}));compare();
    while(!cells.empty())retire(0);
    // Trim all-hole prefixes/suffixes without leaking descriptors.
    for(unsigned pass=0;pass<80;++pass){
        for(unsigned i=0;i<64;++i)append(i,generation++,int(i)*16,base.shifted(i));
        while(cells.size()>1)retire(pass&1?0:unsigned(cells.size()-1));
        change(0,{{pass,18},1});require(runs.runCount()==1);retire(0);
    }
    std::printf("Authoritative terrain publication runs: %u identity/order/state comparisons passed\n",comparisons);
}
static void constructedSegments(){
    using Native=downwell::NativeTerrainLifetimes<16>;
    struct Observer {
        Native* live;std::vector<unsigned> log;int fail=-1;unsigned calls=0;
        bool event(unsigned kind,unsigned slot,unsigned value){
            log.insert(log.end(),{kind,slot,value,live->size(),live->lastLifetime(),unsigned(live->valid())});
            return int(calls++)!=fail;
        }
    };
    for(int failure=-1;failure<26;++failure){
        Native scalar,segment;Observer a{&scalar,{},failure},b{&segment,{},failure};
        auto binding=[](Observer& observer){
            Native::Binding result;
            result.context=&observer;
            result.admit=[](void* p,unsigned n){return static_cast<Observer*>(p)->event(0,0,n);};
            result.birth=[](void* p,const Native::Identity& id,bool active,std::uint32_t& order,std::uint32_t& flags){
                order=100+id.handle.generation;flags=8u;
                return static_cast<Observer*>(p)->event(1,id.handle.slot,unsigned(id.object)+unsigned(active)*1000);
            };
            result.retire=[](void*,unsigned){return true;};
            result.mark=[](void*,unsigned){return true;};
            result.create=[](void* p,const Native::Identity& id,int tile,std::uint32_t& flags){
                auto& o=*static_cast<Observer*>(p);
                require(o.live->publishCachedOffset(id.handle,16,0));flags|=0x200u;
                return o.event(2,id.handle.slot,unsigned(tile));
            };
            result.beginRun=[](void* p){return static_cast<Observer*>(p)->event(3,0,0);};
            result.endRun=[](void* p){return static_cast<Observer*>(p)->event(4,0,0);};
            return result;
        };
        require(scalar.bind(binding(a))&&segment.bind(binding(b)));
        const auto produce=[](auto birth){
            for(unsigned i=0;i<8;++i)if(!birth(i%3?60:93,240+int(i)*16,160))return false;
            return true;
        };
        bool scalarEffects=true,segmentEffects=true;
        const bool expected=scalar.publishRun([&]{return produce([&](int object,int x,int y){
            if(!scalar.append(object,x,y))return false;
            return scalarEffects=scalarEffects&&scalar.createProperties(scalar.handle(scalar.size()-1),51);
        });});
        const bool actual=segment.constructRun(51,segmentEffects,produce);
        require(actual==expected&&scalarEffects==segmentEffects&&a.log==b.log&&
            scalar.size()==segment.size()&&scalar.lastLifetime()==segment.lastLifetime()&&
            scalar.valid()==segment.valid()&&scalar.runCount()==segment.runCount());
        if(actual)for(unsigned i=0;i<scalar.size();++i){
            int as,bs,ax,ay,bx,by;unsigned ai,bi;bool ac,bc;
            require(scalar.appearance(scalar.handle(i),as,ai,ac)&&segment.appearance(segment.handle(i),bs,bi,bc));
            require(as==bs&&ai==bi&&ac==bc&&scalar.cachedOffset(scalar.handle(i),ax,ay)&&
                segment.cachedOffset(segment.handle(i),bx,by)&&ax==bx&&ay==by);
        }
    }
}
static void bulkPublicationRuns(){
    using Runs=downwell::TerrainOwnershipRuns<64,Publication>;
    for(int previous:{-16,16})for(int step:{-16,16})for(unsigned count:{1u,2u,7u,31u}){
        Runs scalar,bulk;
        const Publication base{{0xfffffff0u,3},0x8208};
        auto compare=[&]{
            require(scalar.size()==bulk.size()&&scalar.runCount()==bulk.runCount());
            for(unsigned i=0;i<scalar.size();++i){
                const auto h=scalar.handle(i);typename Runs::Identity a,b;Publication ap,bp;
                require(scalar.read(h,a)&&bulk.read(h,b));
                require(a.object==b.object&&a.x==b.x&&a.y==b.y&&a.handle.generation==b.handle.generation);
                require(scalar.publication(h,ap)&&bulk.publication(h,bp)&&ap.same(bp));
            }
        };
        for(unsigned i=0;i<2;++i){
            require(scalar.append({i,i+1},60,int(i)*previous,32,0,-1,base.shifted(i)));
            require(bulk.append({i,i+1},60,int(i)*previous,32,0,-1,base.shifted(i)));
        }
        require(bulk.appendSpan({2,3},60,2*previous,32,step,count,base.shifted(2)));
        for(unsigned i=0;i<count;++i)
            require(scalar.append({i+2,i+3},60,2*previous+int(i)*step,32,0,-1,base.shifted(i+2)));
        compare();
        require(!bulk.appendSpan({2,3},60,0,32,step,1,base));compare();
        const auto middle=scalar.handle(scalar.size()/2);
        require(scalar.changePublication(middle,{{17,9},2})&&bulk.changePublication(middle,{{17,9},2}));compare();
        require(scalar.retire(middle)&&bulk.retire(middle));compare();
        require(scalar.append(middle,93,96,48,0,-1,base)&&bulk.append(middle,93,96,48,0,-1,base));compare();
    }
    Runs invalid;
    require(!invalid.appendSpan({0,1},60,2147483647,0,16,2,{}));
    require(!invalid.appendSpan({0,1},60,(-2147483647-1),0,-16,2,{}));
    require(!invalid.appendSpan({63,1},60,0,0,16,2,{}));
    require(!invalid.appendSpan({0,0xffffffffu},60,0,0,16,2,{}));
    require(!invalid.size());
    std::puts("Whole-run publication: scalar geometry/order/merge/carry/mutation/reuse comparisons passed");
}
static void preparedSpanConstruction(){
    using Native=downwell::NativeTerrainLifetimes<16>;
    struct Observer {
        Native* live;unsigned next=100,spanCalls=0,spanCells=0,begins=0,ends=0,directMisses=0;
        downwell::RunnerRegistrationOrder clock{0xfffffffcu,7};int fail=-1;
        bool clearDuringPublication=false;
    };
    auto binding=[](Observer& observer,bool spans){
        Native::Binding b;
        b.context=&observer;b.admit=[](void*,unsigned){return true;};
        b.birth=[](void* p,const Native::Identity& id,bool,std::uint32_t& stamp,std::uint32_t& flags){
            auto& o=*static_cast<Observer*>(p);if(int(id.handle.slot)==o.fail)return false;
            stamp=o.next++;flags=0x8008u;o.clock.advance();
            o.live->setLayerState(id.handle.slot,{{o.clock,false},21,2,false});return true;
        };
        b.retire=[](void*,unsigned){return true;};b.mark=b.retire;
        b.beginRun=[](void* p){++static_cast<Observer*>(p)->begins;return true;};
        b.endRun=[](void* p){++static_cast<Observer*>(p)->ends;return true;};
        b.create=[](void*,const Native::Identity&,int,std::uint32_t& flags){flags|=0x200u;return true;};
        if(spans)b.constructSpan=[](void* p,const Native::Identity& id,Native::PreparedCells cells,int,unsigned& completed,
            std::uint32_t& stamp,std::uint32_t* flags,downwell::RunnerRetainedLayerState& layer){
            auto& o=*static_cast<Observer*>(p);++o.spanCalls;
            if(o.clearDuringPublication)require(!o.live->clear());
            const unsigned count=cells.count;completed=count;
            if(o.fail>=0&&unsigned(o.fail)>=id.handle.slot&&unsigned(o.fail)<id.handle.slot+count)
                completed=unsigned(o.fail)-id.handle.slot;
            stamp=o.next;o.next+=completed;flags[0]=flags[1]=0x8208u;o.spanCells+=completed;
            if(completed)layer={{o.clock.shifted(1),false},21,2,false};
            o.clock=o.clock.shifted(completed);
            return completed==count?Native::SpanResult::success:Native::SpanResult::failure;
        };
        return b;
    };
    for(unsigned direct:{0u,1u,2u})for(bool retained:{false,true})for(int failure:{-1,0,1,5,11}){
        Native scalar,bulk;Observer a{&scalar},b{&bulk};a.fail=b.fail=failure;
        auto bindings=binding(b,true);
        if(direct==1)bindings.constructDirectSpan=bindings.constructSpan;
        if(direct==2)bindings.constructDirectSpan=[](void* p,const Native::Identity&,Native::PreparedCells,int,
            unsigned&,std::uint32_t&,std::uint32_t*,downwell::RunnerRetainedLayerState&){
            ++static_cast<Observer*>(p)->directMisses;return Native::SpanResult::unsupported;
        };
        require(scalar.bind(binding(a,false))&&bulk.bind(bindings));
        bool af=true,bf=true;
        unsigned char source[24]{};
        for(unsigned i=0;i<12;++i)source[i*2]=32+(i<6?i:11-i)+(i%3==1?128:0);
        const bool expected=scalar.constructPrepared(51,af,{source,12,32});
        const bool actual=bulk.constructPrepared(51,bf,{source,12,32,retained});
        require(expected==actual&&scalar.size()==bulk.size()&&scalar.lastLifetime()==bulk.lastLifetime());
        require(af==bf&&a.next==b.next&&a.clock.low==b.clock.low&&a.clock.high==b.clock.high);
        require(b.spanCalls==1&&b.spanCells==(failure<0?12u:unsigned(failure)));
        require(a.begins==1&&a.ends==1&&b.begins==(retained&&direct==1?0u:1u)&&b.ends==b.begins);
        require(b.directMisses==(retained&&direct==2?1u:0u));
        if(actual)for(unsigned i=0;i<scalar.size();++i){
            const auto h=scalar.handle(i);std::uint32_t ap=0,bp=0;int as=0,bs=0;unsigned ai=0,bi=0;bool ac=false,bc=false;
            require(scalar.registrationOrder(h)==bulk.registrationOrder(h));
            require(scalar.layerState(h)->same(*bulk.layerState(h)));
            require(scalar.spatialFlags(h,ap)&&bulk.spatialFlags(h,bp)&&ap==bp);
            require(scalar.appearance(h,as,ai,ac)&&bulk.appearance(h,bs,bi,bc)&&as==bs&&ai==bi&&ac==bc);
        }
    }
    Native terminal;Observer observer{&terminal};observer.clearDuringPublication=true;
    require(terminal.bind(binding(observer,true)));
    const unsigned char one[]={32,0};bool effects=true;
    require(!terminal.constructPrepared(51,effects,{one,1,0,true})&&!terminal.valid());
    std::puts("Prepared span construction: publication clocks, final fields and failed prefixes agree");
}
static void reservedIdentitySegments(){
    using Runs=downwell::TerrainOwnershipRuns<64,Publication>;
    unsigned char cells[128]{};
    for(unsigned i=0;i<64;++i)cells[2*i]=32+(i%20)+(i%3==1?128:0);
    const Publication value{{0xfffffff0u,3},0x8208};
    {
        Runs invalid;
        require(!invalid.reserveRetainedCells({0,1},nullptr,0,1));
        require(!invalid.reserveRetainedCells({0,1},cells,0,0));
        require(!invalid.reserveRetainedCells({0,0},cells,0,1));
        require(!invalid.reserveRetainedCells({64,1},cells,0,1));
        require(!invalid.reserveRetainedCells({63,1},cells,0,2));
        require(!invalid.reserveRetainedCells({0,0xffffffffu},cells,0,2));
        require(!invalid.reservationPending()&&invalid.size()==0);
    }
    for(unsigned completed=0;completed<=56;++completed){
        Runs reference,reserved;
        require(reference.appendRetainedCells({0,1},cells,0,8,value));
        require(reserved.appendRetainedCells({0,1},cells,0,8,value));
        require(!reserved.reserveRetainedCells({4,9},cells,32,8));
        auto* writer=reserved.reserveRetainedCells({8,9},cells+16,32,56);
        require(writer&&writer->same(Publication{}));
        *writer=value.shifted(8);
        require(reserved.size()==8&&reserved.runCount()==1&&!reserved.occupied(8));
        require(!reserved.currentHandle(8).generation);
        require(!reserved.reserveRetainedCells({8,9},cells,32,1));
        require(!reserved.append({63,100},60,0,0));
        require(!reserved.retire({0,1}));
        require(!reserved.changePublication({0,1},value));
        require(!reserved.singletonPublication({0,1}));
        require(!reserved.commitRetainedCells(57));
        // A rejected commit does not expose or destroy the reservation.
        require(reserved.size()==8&&!reserved.occupied(8));
        require(reserved.commitRetainedCells(completed));
        require(!reserved.commitRetainedCells(0));
        require(reference.appendRetainedCells({8,9},cells+16,32,completed,value.shifted(8)));
        require(reserved.size()==reference.size()&&reserved.runCount()==reference.runCount());
        unsigned n=0;
        require(reserved.visit([&](const auto& id){
            const auto h=reference.handle(n++);typename Runs::Identity other;
            Publication a,b;
            require(reference.read(h,other)&&id.handle.slot==other.handle.slot&&
                id.handle.generation==other.handle.generation&&id.object==other.object&&id.x==other.x&&id.y==other.y);
            require(reserved.publication(id.handle,a)&&reference.publication(h,b)&&a.same(b));return true;
        }));
        require(n==8+completed);
        while(reserved.size())require(reserved.retire(reserved.handle(0)));
        // Abort must return the descriptor to the pool and reset its fields
        // before a new writer is borrowed, including after slot reuse.
        for(unsigned attempt=0;attempt<100;++attempt){
            writer=reserved.reserveRetainedCells({0,100+attempt},cells,64,64);
            require(writer&&writer->same(Publication{}));*writer=value;
            require(reserved.commitRetainedCells(0)&&reserved.size()==0&&reserved.runCount()==0);
        }
        writer=reserved.reserveRetainedCells({0,300},cells,64,64);
        require(writer);*writer=value;
        require(reserved.commitRetainedCells(64)&&reserved.size()==64);
        require(!reserved.reserveRetainedCells({0,400},cells,64,1));
    }
    std::puts("Reserved identity segments: hidden reservations, exclusion, prefixes, abort and reuse agree");
}
static void retainedIdentitySegments(){
    using Runs=downwell::TerrainOwnershipRuns<64,Publication>;
    Runs scalar,retained;
    unsigned char cells[128]{};
    const Publication initial{{0xfffffff0u,3},17};
    for(unsigned i=0;i<64;++i){
        cells[2*i]=unsigned((i*17)%64)|(i%3?128:0);
        require(scalar.append({i,i+1},i%3?93:60,(int(cells[2*i]&127)-32)*16,48,0,-1,initial.shifted(i)));
    }
    require(retained.appendRetainedCells({0,1},cells,48,64,initial));
    require(retained.runCount()==1);
    auto compare=[&]{
        require(retained.size()==scalar.size());unsigned n=0;
        require(retained.visit([&](const auto& id){
            const auto h=scalar.handle(n++);Runs::Identity expected;
            require(scalar.read(h,expected));
            require(id.handle.slot==h.slot&&id.handle.generation==h.generation&&
                id.object==expected.object&&id.x==expected.x&&id.y==expected.y&&
                id.source==expected.source&&id.creationCode==expected.creationCode);
            Runs::Identity direct;require(retained.read(h,direct)&&direct.object==id.object&&direct.x==id.x&&
                direct.y==id.y&&direct.source==id.source&&direct.creationCode==id.creationCode);
            require(retained.object(h.slot)==scalar.object(h.slot));
            Publication a,b;require(scalar.publication(h,a)&&retained.publication(h,b)&&a.same(b));return true;
        }));require(n==scalar.size());
        std::vector<unsigned> a,b;
        require(scalar.visitRows(40,50,[&](const auto& id){a.push_back(id.handle.slot);return true;}));
        require(retained.visitRows(40,50,[&](const auto& id){b.push_back(id.handle.slot);return true;}));
        require(a==b);
    };
    compare();
    // Holes, slot reuse and split/trim of borrowed streams must retain source
    // coordinates, generation, chronology and independently mutable order.
    for(unsigned i=0;i<64;i+=3){require(scalar.retire({i,i+1})&&retained.retire({i,i+1}));compare();}
    for(unsigned i=1;i<64;i+=3){
        const Publication changed{{700+i,9},42};
        require(scalar.changePublication({i,i+1},changed)&&retained.changePublication({i,i+1},changed));compare();
    }
    for(unsigned i=0;i<64;i+=3){
        require(scalar.append({i,100+i},60,32,96,55,676,initial));
        require(retained.append({i,100+i},60,32,96,55,676,initial));compare();
    }
    while(scalar.size()){
        const auto h=scalar.handle(scalar.size()/2);
        require(scalar.retire(h)&&retained.retire(h));compare();
    }
    require(!retained.runCount());
    std::puts("Retained immutable identity segments: mutation, reuse, holes and order agree");
}
// Publication splits are not room mutations. In the initial-fall workload,
// tying the room cursor to those splits made skipping scenery cost ~65 ms.
// Require bounded room representation as well as identical visited actors.
static void independentRoomSkipTopology(){
    using Terrain=downwell::TerrainOwnershipRuns<64,Publication>;
    using Room=downwell::RunnerRunRoomMembership<68,2,66>;
    Terrain terrain;Room room;downwell::RunnerRoomMembership<68> reference;
    downwell::RunnerImageValue wallDepth,frontDepth,backDepth;
    require(wallDepth.assignInteger(100)&&frontDepth.assignInteger(0)&&backDepth.assignInteger(200));
    require(room.bind(0,backDepth)&&reference.bind(0,backDepth));
    require(room.bind(67,frontDepth)&&reference.bind(67,frontDepth));
    const Publication basis{{1,0},0};
    for(unsigned i=0;i<64;++i){
        require(terrain.append({i,i+1},60,int(i)*16,128,0,-1,basis.shifted(i)));
        require(reference.bind(i+2,wallDepth));
    }
    require(room.bindTerrainSpan(2,64,wallDepth)&&terrain.runCount()==1);
    auto compare=[&]{
        require(room.runCount()==3);
        std::vector<unsigned> actual,expected;
        Room::AnimationCursor cursor(room,2,66);
        while(cursor.slot()!=Room::End)actual.push_back(cursor.take());
        require(reference.visitAnimationChecked([&](unsigned s){if(s<2||s>=66)expected.push_back(s);return true;}));
        require(actual==expected&&actual.size()==2);
        actual.clear();expected.clear();
        require(room.visitDrawChecked([&](unsigned s){actual.push_back(s);return true;}));
        require(reference.visitDrawChecked([&](unsigned s){expected.push_back(s);return true;}));
        require(actual==expected);
    };
    compare();
    for(unsigned i=0;i<64;++i){
        require(terrain.changePublication({i,i+1},{{1000+i,3},i+1}));compare();
    }
    require(terrain.runCount()==64);
    // Repeated source-order/layer changes cannot silently build a second
    // per-cell room traversal, even after every native descriptor is isolated.
    for(unsigned pass=0;pass<3;++pass)for(unsigned i=0;i<64;++i){
        require(terrain.changePublication({i,i+1},{{2000+pass*64+i,4},pass}));compare();
    }
    std::puts("Terrain publication fragmentation leaves room skip topology and Draw order unchanged");
}
int main(){
    independentRoomSkipTopology();
    retainedIdentitySegments();reservedIdentitySegments();
    bulkPublicationRuns();
    preparedSpanConstruction();
    constructedSegments();
    static_assert(sizeof(downwell::PackedWallState)==4,"No extra per-wall cache allocation");
    for(const auto delta:std::vector<std::pair<int,int>>{{0,0},{0,-16},{16,0},{0,16},{-16,0}}){
        downwell::PackedWallState packed;
        require(packed.storeCachedOffset(delta.first,delta.second));
        for(int frame=0;frame<16;++frame){
            downwell::WallEndStepState state;state.imageIndex=frame;state.neighbors=15-frame;
            state.checked=frame%3;state.pillar=frame%3-1;state.lights=frame;
            require(packed.store(state));int x,y;require(packed.cachedOffset(x,y));
            require(x==delta.first&&y==delta.second&&packed.load().imageIndex==frame&&
                packed.load().neighbors==15-frame&&packed.load().pillar==state.pillar);
        }
        const auto before=packed.bits;
        require(!packed.storeCachedOffset(16,16)&&packed.bits==before);
        downwell::NativeTerrainLifetimes<2> live;
        require(live.append(60,240,160,true,100900,676));const auto h=live.handle(0);
        require(live.publishCachedOffset(h,delta.first,delta.second)&&live.createProperties(h,51)&&live.roomCreation(h));
        int x,y;require(live.cachedOffset(h,x,y)&&x==delta.first&&y==delta.second);
        require(live.setWallDeactivation(h,true)&&live.cachedOffset(h,x,y)&&x==delta.first&&y==delta.second);
        require(live.publishRefreshedBounds(h,0x8000)&&live.cachedOffset(h,x,y)&&!x&&!y);
        require(live.publishCachedOffset(h,delta.first,delta.second)&&live.markDestroyed(h)&&live.retire(h));
        require(live.append(60,240,160)&&!live.cachedOffset(h,x,y));
        require(live.cachedOffset(live.handle(0),x,y)&&!x&&!y);
    }
    for(int code:{-1,676,677,678}){
        downwell::NativeTerrainLifetimes<8> live;
        require(live.append(60,240,160,true,100900,code));
        const auto h=live.handle(0);downwell::WallEndStepState state;
        require(!live.initialWallState(h,state));
        require(live.createProperties(h,51)&&live.initialWallState(h,state)&&state.pillar==0);
        require(live.roomCreation(h)&&live.initialWallState(h,state));
        downwell::WallEndStepState expected;require(downwell::wallRoomCreation(code,expected));
        require(state.pillar==expected.pillar&&!state.checked&&!state.surrounded);
        // Spatial refresh must retain the independent room-script stage.
        require(live.publishRefreshedBounds(h,0x8000)&&live.initialWallState(h,state)&&state.pillar==expected.pillar);
        require(live.markDestroyed(h)&&live.retire(h)&&live.append(60,240,160));
        const auto replacement=live.handle(0);
        require(replacement.slot==h.slot&&replacement.generation!=h.generation&&!live.initialWallState(h,state));
        require(live.createProperties(replacement,51)&&live.initialWallState(replacement,state)&&!state.pillar);
    }
    for(unsigned failure=0;failure<3;++failure){
        downwell::NativeTerrainLifetimes<8> live;
        require(live.append(failure==2?93:60,240,160,true,100900,failure==1?679:676));
        const auto h=live.handle(0);
        if(failure)require(live.createProperties(h,51));
        require(!live.roomCreation(h)&&!live.valid());
    }
    {
        struct Clock {unsigned next=10,births=0,marks=0,retired=0;} clock;
        using Native=downwell::NativeTerrainLifetimes<8>;
        Native live;
        Native::Binding binding{&clock,
            [](void* p,unsigned count){return count<=0xffffffffu-static_cast<Clock*>(p)->next;},
            [](void* p,const Native::Identity&,bool,std::uint32_t& order,std::uint32_t&){auto& c=*static_cast<Clock*>(p);order=c.next++;++c.births;return true;},
            [](void* p,unsigned){++static_cast<Clock*>(p)->retired;return true;},
            [](void* p,unsigned){++static_cast<Clock*>(p)->marks;return true;}};
        require(live.bind(binding)&&live.append(60,240,160)&&live.append(60,256,160));
        require(live.runCount()==1&&live.registrationOrder(live.handle(0))==10&&live.registrationOrder(live.handle(1))==11);
        ++clock.next; // A different family is born between adjacent walls.
        require(live.append(60,272,160)&&live.runCount()==2&&live.registrationOrder(live.handle(2))==13);
        const auto old=live.handle(0);
        require(live.markDestroyed(old)&&live.markDestroyed(old)&&clock.marks==1);
        require(live.retire(old)&&clock.retired==1&&live.clear()&&clock.retired==3);
        require(live.bind(binding)&&live.append(60,240,160)&&live.registrationOrder(live.handle(0))==14);
        require(!live.contains(old)&&clock.births==4);
    }
    {
        downwell::NativeTerrainLifetimes<8> live;
        require(live.append(60,240,160,true,100854)&&live.append(60,240,160,false,100855));
        const auto first=live.handle(0),second=live.handle(1);
        require(live.append(60,256,176)&&live.append(60,272,176)&&live.append(60,288,176));
        require(live.size()==5&&live.runCount()==3&&live.canAppend(3)&&!live.canAppend(4));
        downwell::NativeTerrainLifetimes<8>::Identity id;bool active,destroyed;
        require(live.read(second,id,active,destroyed)&&!active&&!destroyed&&id.source==100855);
        require(live.markDestroyed(first)&&live.markDestroyed(first)&&live.read(first,id,active,destroyed)&&destroyed);
        require(live.retire(first)&&!live.read(first,id,active,destroyed));
        require(live.append(93,240,160)&&live.handle(4).slot==first.slot&&live.handle(4).generation!=first.generation);
        require(live.read(second,id,active,destroyed)&&id.source==100855&&!active);
        const auto latest=live.handle(4);
        require(live.clear()&&!live.size()&&!live.read(latest,id,active,destroyed));
        require(live.append(60,240,160)&&live.handle(0).generation>latest.generation);
        for(unsigned i=1;i<8;++i)require(live.append(60,240+int(i)*16,160));
        require(live.runCount()==1&&!live.canAppend(1)&&!live.append(60,0,0)&&!live.valid());
    }
    publicationRuns();
    Store runs;std::vector<Store::Identity> scalar;
    unsigned comparisons=0;
    auto compare=[&](){
        require(runs.size()==scalar.size());unsigned count=0;
        require(runs.visit([&](const auto& r){require(count<scalar.size()&&same(r,scalar[count++]));return true;}));
        require(count==scalar.size());
        require(runs.handle(count).generation==0);
        // Compare run-level row selection with the scalar predicate after
        // every insertion/removal, including fragmented runs and slot reuse.
        for(int first: {-2147483647-1,-16,16,32,48,64,2048,2147483646}){
            const int end=first==2147483646?2147483647:first+1;
            std::vector<Store::Identity> expected;
            for(const auto& r:scalar)
                if(!((r.y<first&&unsigned(first)-unsigned(r.y)>=16u)||
                    (r.y>=end&&unsigned(r.y)-unsigned(end)>=16u)))expected.push_back(r);
            unsigned selected=0;
            require(runs.visitRows(first,end,[&](const auto& r){
                require(selected<expected.size()&&same(r,expected[selected++]));return true;
            }));
            require(selected==expected.size());
            unsigned stopped=0;
            require(runs.visitRows(first,end,[&](const auto&){++stopped;return false;})==expected.empty());
            require(stopped==(expected.empty()?0u:1u));
        }
        require(runs.visitRows(32,32,[&](const auto&){require(false);return false;}));
        require(runs.visitRows(64,32,[&](const auto&){require(false);return false;}));
        for(unsigned i=0;i<count;++i){const auto h=runs.handle(i);
            require(h.slot==scalar[i].handle.slot&&h.generation==scalar[i].handle.generation);
        }
        for(unsigned s=0;s<64;++s){
            auto found=std::find_if(scalar.begin(),scalar.end(),[&](const auto& r){return r.handle.slot==s;});
            require(runs.occupied(s)==(found!=scalar.end()));
            require(runs.object(s)==(found==scalar.end()?-1:found->object));
            const auto current=runs.currentHandle(s);
            require(current.generation==(found==scalar.end()?0:found->handle.generation));
            if(found!=scalar.end()){
                Store::Identity actual;
                require(runs.contains(found->handle)&&runs.read(found->handle,actual)&&same(actual,*found));
                actual.x=12345;
                require(!runs.read({s,found->handle.generation+1},actual)&&actual.x==12345);
            }
        }
        ++comparisons;
    };
    auto append=[&](unsigned slot,unsigned gen,int object,int x,int y,unsigned source=0,int code=-1){
        const bool present=std::any_of(scalar.begin(),scalar.end(),[&](const auto& r){return r.handle.slot==slot;});
        const bool expected=slot<64&&gen&&!present&&(object==60||object==93||object==99);
        require(runs.append({slot,gen},object,x,y,source,code)==expected);
        if(expected)scalar.push_back({{slot,gen},object,x,y,code,source});compare();
    };
    auto retire=[&](downwell::InstanceHandle h){
        const auto found=std::find_if(scalar.begin(),scalar.end(),[&](const auto& r){return r.handle.slot==h.slot&&r.handle.generation==h.generation;});
        require(runs.retire(h)==(found!=scalar.end()));
        if(found!=scalar.end())scalar.erase(found);compare();
    };
    for(unsigned s=0;s<64;++s)append(s,1+s,60,16*int(s),32);
    require(runs.runCount()==1);
    for(unsigned s=1;s<64;s+=2)retire({s,1+s});
    require(runs.runCount()==1); // Destruction does not split survivor geometry.
    for(unsigned s=1;s<64;s+=2)append(s,100+s,93,-16*int(s),48);
    require(runs.size()==64);
    while(!scalar.empty())retire(scalar.front().handle);
    require(!runs.runCount());
    for(unsigned s=0;s<64;++s)append(s,200+s,60,1024-16*int(s),64);
    require(runs.runCount()==1);
    unsigned stopped=0;require(!runs.visit([&](const auto&){return ++stopped!=3;})&&stopped==3);
    while(!scalar.empty())retire(scalar.back().handle);
    // Authored identities and scripts must never be folded into generated runs.
    for(unsigned s=0;s<64;++s)append(s,300+s,60,16*int(s),32,s+1,676);
    require(runs.runCount()==64);
    unsigned random=71913,next=1000;
    for(unsigned i=0;i<20000;++i){
        random=random*1664525u+1013904223u;const unsigned slot=(random>>9)&63;
        auto found=std::find_if(scalar.begin(),scalar.end(),[&](const auto& r){return r.handle.slot==slot;});
        if((random&1)&&found!=scalar.end())retire(found->handle);
        else append(slot,next++,random&2?60:93,int(slot)*16,int((random>>16)&127)*16);
    }
    while(!scalar.empty())retire(scalar.front().handle);
    append(0,0xffffffffu,60,2147483647,0);
    append(1,1,60,(-2147483647-1),0); // No signed coordinate/generation wrap merge.
    append(64,1,60,0,0);append(2,0,60,0,0);append(2,1,35,0,0);
    std::printf("Terrain identity/geometry/order runs: %u scalar comparisons passed\n",comparisons);
}

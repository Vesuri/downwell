// W1.27: AmigaResultsBackdrop's row patterns against every tile drawn by the
// renderer, for all view phases, title offsets and the bands DeathMenu redraws.
#include "platform/amiga/AmigaResultsBackdrop.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>
int amigaBlitterDrawPlanarMasked(const UBYTE*,const UBYTE*,UWORD,UWORD,UWORD,UBYTE*,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD,int,UWORD){return 0;}
int amigaBlitterClearPlanar(UBYTE*,UWORD,UWORD){return 0;}
int amigaBlitterSolidRect(UBYTE*,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD,UWORD){return 0;}
static void require(bool ok,const char* what){if(!ok){std::fprintf(stderr,"FAIL: %s\n",what);std::exit(1);}}
int main(int argc,char** argv){
    require(argc==2,"usage: amiga-results-backdrop-test generated/amiga-results.dwap");
    std::ifstream f(argv[1],std::ios::binary);
    const std::vector<UBYTE> pack((std::istreambuf_iterator<char>(f)),{});
    require(!pack.empty(),"results pack");
    const UBYTE* begin=pack.data();const UBYTE* end=begin+pack.size();
    std::vector<UBYTE> expected(downwellLayerBytes),actual(downwellLayerBytes);
    AmigaRenderer reference,fast;
    amigaRendererInit(&reference,nullptr,expected.data());
    amigaRendererInit(&fast,nullptr,actual.data());
    AmigaResultsBackdrop backdrop;
    require(backdrop.prepare(&fast,begin,end),"every sprDitherFade frame is an 8x8 tile");
    struct Band{int top,bottom;} const bands[]={{0,284},{186,222},{56,81},{0,1},{283,284},{79,81},{207,210}};
    unsigned cases=0;
    for(int phaseY=0;phaseY<8;++phaseY)for(int phaseX=0;phaseX<8;++phaseX)
    for(int offset=0;offset<=4;++offset)for(const Band& band:bands){
        // Distinct surroundings: pixels outside the band and the well must survive.
        for(unsigned i=0;i<expected.size();++i)expected[i]=actual[i]=UBYTE(i*37+cases*11);
        const int viewX=phaseX-8*13,viewY=phaseY+8*61;
        AmigaResultsBackdrop::draw(&reference,begin,end,offset,viewX,viewY,band.top,band.bottom);
        backdrop.compose(actual.data(),viewX,viewY,band.top,band.bottom);
        AmigaResultsBackdrop::draw(&fast,begin,end,offset,viewX,viewY,band.top,band.bottom,false,true);
        if(actual!=expected){
            for(unsigned i=0;i<actual.size();++i)if(actual[i]!=expected[i]){
                std::fprintf(stderr,"phase %d,%d offset %d band %d-%d: plane %u row %u byte %u: %02x != %02x\n",
                    phaseX,phaseY,offset,band.top,band.bottom,i/downwellPlaneBytes,
                    i%downwellPlaneBytes/downwellBytesPerPlaneLine,i%downwellBytesPerPlaneLine,actual[i],expected[i]);
                break;
            }
            require(false,"row patterns match the tiles drawn by the renderer");
        }
        ++cases;
    }
    std::printf("AmigaResultsBackdrop: %u cases match the renderer\n",cases);
    return 0;
}

#ifndef DOWNWELL_CORE_LASER_COLUMN_SCAN_H
#define DOWNWELL_CORE_LASER_COLUMN_SCAN_H
namespace downwell {
// W3.12: the laser bullet's column test, "is any pixel from the muzzle row
// down to `to` solid", asked once per step of its halving search. Each ask
// used to rescan the column from the muzzle, quadratic in the ray length
// (about 1,700 point tests for a 160-pixel ray). The queries are pure
// during the search, so this remembers the clear prefix and the first
// solid pixel and tests every pixel at most once, with the same answers.
// referenceHits is the per-ask rescan, kept as the oracle.
struct LaserColumnScan {
    int top;              // the muzzle row
    int clearTo;          // every row top..clearTo is clear
    int solidAt=0;        // the first solid row, once found
    bool solidKnown=false;
    explicit LaserColumnScan(int y):top(y),clearTo(y-1){}
    template<class Solid> bool hits(int to,Solid solid){
        if(solidKnown)return solidAt<=to;
        for(int py=clearTo+1;py<=to;++py){
            if(solid(py)){solidAt=py;solidKnown=true;return true;}
            clearTo=py;
        }
        return false;
    }
    // One row, answered from what the column scan already knows.
    template<class Solid> bool point(int py,Solid solid)const{
        if(py>=top&&py<=clearTo)return false;
        if(solidKnown&&py==solidAt)return true;
        return solid(py);
    }
    template<class Solid> static bool referenceHits(int top,int to,Solid solid){
        for(int py=top;py<=to;++py)if(solid(py))return true;
        return false;
    }
};
}
#endif

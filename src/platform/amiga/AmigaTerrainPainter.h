#ifndef DOWNWELL_AMIGA_TERRAIN_PAINTER_H
#define DOWNWELL_AMIGA_TERRAIN_PAINTER_H
#include "AmigaRenderer.h"
#include "AmigaTerrain.h"
class AmigaTerrainRaster;

// Fresh terrain composition in the retained implementation's painter order. No cache ownership,
// allocation, simulation, buffer publication or whole-frame redraw policy.
class AmigaTerrainPainter {
public:
    static bool bindBatch(const UBYTE* pack, const UBYTE* end, UBYTE* scratch, unsigned bytes);
    // C1.1: the current area's wall tile sprite (51 in the caverns, 74 in the catacombs).
    static void setWallSprite(UWORD sprite);
    static bool bindPrepared(const UBYTE* data,unsigned bytes);
    static bool bindPatterns(const UBYTE* data,unsigned bytes);
    static bool borrowPatternRows(AmigaTerrainRaster&,const AmigaTerrainIndex&,
        const AmigaTerrainTiles&,const AmigaTerrainDecoration*,unsigned,const GameplayWorld*,
        int viewX,int first,int height);
    // Resolve a row's source-dependent commands once, then consume its pixels
    // in bounded pieces. Any raster invalidation revokes the pending plan.
    static bool preparePatternPiece(AmigaTerrainRaster&,const AmigaTerrainIndex&,
        const AmigaTerrainTiles&,const AmigaTerrainDecoration*,unsigned,const GameplayWorld*,
        int viewX,int first);
    static bool corridorRows(const AmigaTerrainIndex& index,const AmigaTerrainTiles& tiles,
                             int first,int end);
    // Transactional direct-cache attempt. False means the caller must repaint
    // with the retained compositor; no Chip pixels have been modified.
    static bool paintCached(UWORD* rows, AmigaRenderer* renderer,
        const downwell::RoomPack& rooms, const downwell::PackedRoom& room,
        const AmigaTerrainIndex* terrainIndex, const AmigaTerrainTiles& terrainTiles,
        const AmigaTerrainDecoration* decorations, unsigned decorationCount,
        const GameplayWorld* runtime, const UBYTE* pack, const UBYTE* end,
        int viewX, int viewY, int clipY, int clipHeight);
    static bool paint(AmigaRenderer* renderer,
        const downwell::RoomPack& rooms, const downwell::PackedRoom& room,
        const AmigaTerrainIndex* terrainIndex, const AmigaTerrainTiles& terrainTiles,
        const AmigaTerrainDecoration* decorations, unsigned decorationCount,
        const GameplayWorld* runtime, const UBYTE* pack, const UBYTE* end,
        int viewX, int viewY, int clipX, int clipY, int clipWidth, int clipHeight);
};
#endif

#ifndef DOWNWELL_AMIGA_GARDEN_SCENE_H
#define DOWNWELL_AMIGA_GARDEN_SCENE_H
#include <exec/types.h>
#include "AmigaGardenComposite.h"
#include "core/CompactScenery.h"
class AmigaSceneRuntime;
class Bitmap;
struct AmigaMenuDrawList;
// The garden's prepared one-bit parallax caches and the title's updates in
// them. W1.16: the gameplay display composes them (AmigaGardenComposite);
// the caller retires DMA before prepare()/reuse.
class AmigaGardenScene {
    UBYTE *foreground_, *background_, *entry_;
    const UBYTE *pack_ = nullptr, *end_ = nullptr;
    bool ready_ = false;
    int title_ = -1;
    // W1.30: the sky cache's bytes under bgNightsky's moon (the only box
    // where its frames 0 and 2 differ), kept to restore it.
    enum { moonLeftByte = 15, moonBytes = 5, moonTop = 53, moonRows = 30 };
    UBYTE moon_[moonRows * moonBytes];
    bool moonShown_ = true, moonSaved_ = false;
    // objGrass in draw-list order (it overlaps only earlier items and
    // other grass, so drawing it last in this order is the room's order).
    struct GrassAt { int x, y; };
    GrassAt grass_[downwell::CompactScenery::grassCapacity];
    unsigned grassCount_ = 0;
public:
    AmigaGardenScene(UBYTE* foreground,UBYTE* background,UBYTE* entry)
        : foreground_(foreground),background_(background),entry_(entry) {}
    AmigaGardenScene(const AmigaGardenScene&) = delete;
    AmigaGardenScene& operator=(const AmigaGardenScene&) = delete;
    bool prepare(const AmigaMenuDrawList& list,const UBYTE* pack,const UBYTE* end);
    // sprTitleFade's frame drawn into both foregrounds when it changes.
    bool updateTitle(const AmigaSceneRuntime& scenes);
    // The moon shown or cleared in the sky cache when its phase changes;
    // the caller first retires the blits that read the sky (moonChanges).
    bool moonChanges(const AmigaSceneRuntime& scenes) const;
    void updateMoon(const AmigaSceneRuntime& scenes);
    unsigned grassCount() const { return grassCount_; }
    // The world's grass (its sway frame, or sprGrassLay once laid) drawn
    // into the composed plane at the composite's cache-to-screen mapping.
    bool drawGrass(Bitmap& plane, const downwell::CompactScenery& scenery,
                   const AmigaGardenView& view) const;
};
#endif

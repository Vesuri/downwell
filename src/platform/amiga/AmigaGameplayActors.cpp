#include "AmigaGameplayActors.h"
#include "AmigaGameplayRows.h"
#include "AmigaLaserSight.h"
#include "AmigaProfile.h"
#include "AmigaDamageText.h"
#include "core/DamageNumberText.h"
#include "framework/Bitmap.h"
#include "framework/AmigaHardware.h"
// The CPU pixel oracle: scene builds, or ROUTE_BOB_VERIFY=1 on a live route.
#if defined(DOWNWELL_SCENE_VERIFY) || defined(DOWNWELL_ROUTE_BOB_VERIFY)
#define DOWNWELL_GAMEPLAY_ORACLE 1
#endif
#ifdef DOWNWELL_GAMEPLAY_ORACLE
#include "AmigaVerificationScratch.h"
extern "C" { extern volatile ULONG gDownwellGameplayBobChecks, gDownwellGameplayBobFailures; }
#ifdef DOWNWELL_BOB_VERIFY
extern "C" void downwellGameplayBobsReady();
extern "C" { volatile unsigned gDownwellDamageTextChecks; }
#endif
#endif

namespace {
AmigaDamageGlyphs damageGlyphs; bool damageGlyphsReady; AmigaDamageTextCache damageText;
// Font-2 border glyphs 65100..65113 and 65120..65145, as amigaBorderGlyph maps them.
constexpr unsigned borderGlyphCount=40;
UBYTE borderRows[borderGlyphCount][10]; bool borderReady[borderGlyphCount];
int borderSlot(unsigned id){
    if(id>=65100u&&id<65114u)return int(id-65100u);
    if(id>=65120u&&id<65146u)return int(id-65120u+14u);
    return -1;
}
UWORD borderId(unsigned slot){return UWORD(slot<14u?65100u+slot:65120u+slot-14u);}
}
void AmigaGameplayActors::releaseDamageText(){
    damageGlyphsReady=false;damageText.invalidate();
    for(bool& ready:borderReady)ready=false;
}
bool AmigaGameplayActors::prepareDamageText(const UBYTE* pack, const UBYTE* end) {
    damageText.invalidate();
    for(unsigned slot=0;slot<borderGlyphCount;++slot)
        borderReady[slot]=amigaRendererPrepareGlyphRows(borderRows[slot],pack,end,borderId(slot))!=0;
    damageGlyphsReady=amigaRendererPrepareDamageGlyphs(&damageGlyphs,pack,end)!=0;
    if(damageGlyphsReady)damageText.bindGlyphs(damageGlyphs);
    return damageGlyphsReady;
}

// A3.2: a blue-accent sprite's blue frame (frame+downwellBlueFrameOffset,
// one coverage plane) as one mask word per opaque row, prepared at its first
// draw. Keyed by the prepared Frame and its table generation; a blue frame
// wider than one word, or taller than the rows kept, draws by lookup.
namespace {
struct BlueRows {
    const AmigaActorFrames::Frame* frame=nullptr;
    unsigned generation=0;
    WORD left=0, top=0;
    UBYTE count=0;
    bool words=false;
    UWORD masks[48];
};
BlueRows blueRows[32];
const BlueRows& blueFor(const AmigaActorFrames::Frame* frame, const UBYTE* pack, const UBYTE* packEnd,
                        UWORD sprite, UWORD index) {
    BlueRows& e = blueRows[(sprite * 7u + index) & 31u];
    if (e.frame == frame && e.generation == AmigaActorFrames::Frame::generation()) return e;
    e.frame = frame; e.generation = AmigaActorFrames::Frame::generation();
    int left = 0, top = 0, count = 0;
    e.words = amigaRendererBlueMaskRows(pack, packEnd, sprite, index, e.masks,
        int(sizeof e.masks / sizeof e.masks[0]), &left, &top, &count) != 0;
    e.left = WORD(left); e.top = WORD(top); e.count = UBYTE(count);
    return e;
}
}

// Overflow actors are ordinary masked planar blits into the inactive display,
// never into the pristine terrain backing. Only their touched rows are restored
// before this display buffer is reused.
void AmigaGameplayActors::draw(AmigaRenderer renderer, Bitmap& display,
                             unsigned buffer, unsigned origin, const GameplayBob* bobs,
                             unsigned count, const UBYTE* pack, const UBYTE* packEnd,
                             AmigaGameplayRows& rows, AmigaLaserSight& laser,
                             const downwell::LaserSightLine* ray) {
#ifndef DOWNWELL_GAMEPLAY_ORACLE
    (void)ray; // Only the independent scalar oracle needs the source line.
#endif
    renderer.game = (UBYTE*)display.data;
    renderer.target = renderer.game;
    renderer.gameHasBluePlane = display.bitplanes == 3;
    amigaRendererSetGameOrigin(&renderer, origin);
    amigaRendererSetClipRect(&renderer, downwellPlayfieldX, 0,
                             downwellPlayfieldWidth, downwellDisplayHeight);
#ifdef DOWNWELL_GAMEPLAY_ORACLE
    AmigaVerificationScratch scratch;
    // A3.2: with the Aquifer's third plane the CPU oracle covers it too.
    const unsigned ringBytes = renderer.gameHasBluePlane ? downwellAquiferRingBytes : downwellGameRingBytes;
    UBYTE* expected=scratch.data<downwellAquiferRingBytes>();
    for (unsigned byte = 0; byte < ringBytes; ++byte)
        expected[byte] = renderer.game[byte];
    AmigaRenderer oracle = renderer;
    oracle.game = oracle.target = expected;
    oracle.blitterEnabled = 0;
#endif
    for (unsigned i = 0; i < count; ++i) {
        const GameplayBob& bob = bobs[i];
        if(bob.sprite==gameplayBlackRectMarker||bob.sprite==gameplayWhiteRectMarker){
            const int pen=bob.sprite==gameplayBlackRectMarker?3:1;
            AmigaHardware::blitterDrain();
            amigaRendererFillRect(&renderer,bob.x,bob.y,bob.frame,bob.flip,pen);
#ifdef DOWNWELL_GAMEPLAY_ORACLE
            amigaRendererFillRect(&oracle,bob.x,bob.y,bob.frame,bob.flip,pen);
#endif
            rows.damage(origin,bob.y,bob.flip,(UBYTE)(1u<<buffer));
            continue;
        }
        if(bob.sprite==gameplayCircleMarker){
            // Circles start no blits, so a run of them drains once.
            if(!i||bobs[i-1].sprite!=gameplayCircleMarker)AmigaHardware::blitterDrain();
            const int radius=bob.frame>>4;
            amigaRendererFillCircle(&renderer,bob.x,bob.y,bob.frame,bob.flip);
#ifdef DOWNWELL_GAMEPLAY_ORACLE
            // The oracle keeps one rectangle per row.
            {
                const int limit=int(bob.frame)*bob.frame;
                int span=radius;
                amigaRendererFillRect(&oracle,bob.x-span,bob.y,2*span+1,1,bob.flip);
                for(int dy=1;dy<=radius;++dy){
                    while(256*(span*span+dy*dy)>limit)--span;
                    amigaRendererFillRect(&oracle,bob.x-span,bob.y-dy,2*span+1,1,bob.flip);
                    amigaRendererFillRect(&oracle,bob.x-span,bob.y+dy,2*span+1,1,bob.flip);
                }
            }
#endif
            const int top=bob.y-radius<0?0:bob.y-radius;
            const int bottom=bob.y+radius>=downwellDisplayHeight?downwellDisplayHeight:bob.y+radius+1;
            if(bottom>top)rows.damage(origin,top,bottom-top,(UBYTE)(1u<<buffer));
            continue;
        }
        if(bob.sprite==gameplayGlyphMarker){
            AmigaHardware::blitterDrain();
            AmigaRenderer textRenderer=renderer;textRenderer.blitterEnabled=0;
            static const int dx[]={1,-1,0,0,0},dy[]={0,0,1,-1,0};
            const int slot=borderSlot(bob.frame);
            if(slot>=0&&borderReady[slot])
                amigaRendererDrawBorderGlyph(&textRenderer,borderRows[slot],bob.x,bob.y,unsigned(bob.flip));
            else for(unsigned pass=0;pass<5;++pass)
                amigaRendererDrawAssetPen(&textRenderer,pack,packEnd,bob.frame,0,bob.x+dx[pass],bob.y+dy[pass],0,
                    pass==4?unsigned(bob.flip):0u);
#ifdef DOWNWELL_GAMEPLAY_ORACLE
            for(unsigned pass=0;pass<5;++pass)
                amigaRendererDrawAssetPen(&oracle,pack,packEnd,bob.frame,0,bob.x+dx[pass],bob.y+dy[pass],0,
                    pass==4?unsigned(bob.flip):0u);
#endif
            int top=bob.y-1,bottom=bob.y+11;
            if(top<0)top=0;
            if(bottom>downwellDisplayHeight)bottom=downwellDisplayHeight;
            if(bottom>top)rows.damage(origin,top,bottom-top,(UBYTE)(1u<<buffer));
            continue;
        }
        if(bob.sprite==gameplayDamageTextMarker){
            DW_PROFILE_SCOPE(profileDamageNumberDraw);
            AmigaHardware::blitterDrain();
            AmigaRenderer textRenderer=renderer;textRenderer.blitterEnabled=0;
            downwell::DamageNumberText label;
#ifdef DOWNWELL_GAMEPLAY_ORACLE
            label.formatInteger(bob.flip);
#else
            if(!damageGlyphsReady)label.formatInteger(bob.flip);
#endif
            if (damageGlyphsReady) {
                damageText.draw(textRenderer,damageGlyphs,bob.flip,bob.x,bob.y);
            }
            if (!damageGlyphsReady) label.draw(bob.x,bob.y,[&](unsigned glyph,int x,int y,unsigned pen){
                amigaRendererDrawAssetPen(&textRenderer,pack,packEnd,glyph,0,x,y,0,pen);
            });
#ifdef DOWNWELL_GAMEPLAY_ORACLE
            label.draw(bob.x,bob.y,[&](unsigned glyph,int x,int y,unsigned pen){
                amigaRendererDrawAssetPen(&oracle,pack,packEnd,glyph,0,x,y,0,pen);
            });
#endif
            int top=bob.y-1,bottom=bob.y+11;
            if(top<0)top=0;
            if(bottom>downwellDisplayHeight)bottom=downwellDisplayHeight;
            if(bottom>top)rows.damage(origin,top,bottom-top,(UBYTE)(1u<<buffer));
            continue;
        }
        if (bob.sprite == gameplayRayMarker) {
            DW_PROFILE_SCOPE(profileLaserDraw);
            { DW_PROFILE_SCOPE(profileLaserDrawDrain); AmigaHardware::blitterDrain(); }
            laser.draw();
#ifdef DOWNWELL_GAMEPLAY_ORACLE
            if (ray) ray->draw([&](int x, int y) { amigaRendererFillRect(&oracle, x, y, 1, 1, 2); });
#endif
            continue;
        }
        DW_PROFILE_SCOPE(profileGameplayBobs);
        int x, y, width, height;
        // W1.41: a prepared unflipped frame needs no directory search, and
        // only its opaque rows are composed (the shards' 24x24 canvases
        // hold a few).
        const AmigaActorFrames::Frame* frame = bob.prepared;
        if (frame && !bob.flip && frame->data && frame->pack == pack) {
            // A3.2: a blue-accent sprite composes its prepared frame, then
            // its blue frame in pen 6, as amigaRendererDrawAsset does.
            const bool accent = renderer.gameHasBluePlane && amigaAssetHasBlueAccent(bob.sprite);
            if (!frame->opaque[1]) frame->findOpaque();
            if (frame->opaque[0] == 255 && !accent) continue;
            frame->bounds(bob.x, bob.y, 0, x, y, width, height);
            int top = y + frame->opaque[0];
            int bottom = y + frame->opaque[1];
            if (accent) { top = y; bottom = y + height; }
            if (x >= downwellPlayfieldX + downwellPlayfieldWidth ||
                x + width <= downwellPlayfieldX || top >= downwellDisplayHeight ||
                bottom <= 0) continue;
            if (frame->opaque[0] == 255) {
            } else if (frame->wordRows)
                amigaRendererDrawWordRows(&renderer, frame->wordRows, x + 16 * frame->wordX,
                    y + frame->opaque[0], frame->opaque[1] - frame->opaque[0]);
            else
                amigaRendererDrawAssetRows(&renderer, frame->data, frame->originX, frame->originY,
                width, frame->height, bob.x, bob.y, frame->opaque[0], frame->opaque[1]);
            if (accent) {
                const BlueRows& blue = blueFor(frame, pack, packEnd, bob.sprite, bob.frame);
                if (!blue.words)
                    amigaRendererDrawAssetPen(&renderer, pack, packEnd, bob.sprite,
                        bob.frame + downwellBlueFrameOffset, bob.x, bob.y, 0, 6);
                else if (blue.count)
                    amigaRendererDrawMaskWordRows(&renderer, blue.masks, bob.x + blue.left,
                        bob.y + blue.top, blue.count, 6);
            }
#ifdef DOWNWELL_GAMEPLAY_ORACLE
            amigaRendererDrawAsset(&oracle, pack, packEnd,
                                   bob.sprite, bob.frame, bob.x, bob.y, bob.flip);
            ++gDownwellGameplayBobChecks;
#endif
            y = top < 0 ? 0 : top;
            if (bottom > downwellDisplayHeight) bottom = downwellDisplayHeight;
            rows.damage(origin, y, bottom - y, (UBYTE)(1u << buffer));
            continue;
        }
        if (!amigaRendererAssetBounds(pack, packEnd,
                bob.sprite, bob.frame, bob.x, bob.y, bob.flip,
                &x, &y, &width, &height)) continue;
        if (x >= downwellPlayfieldX + downwellPlayfieldWidth ||
            x + width <= downwellPlayfieldX || y >= downwellDisplayHeight ||
            y + height <= 0) continue;
        amigaRendererDrawAsset(&renderer, pack, packEnd,
                               bob.sprite, bob.frame, bob.x, bob.y, bob.flip);
#ifdef DOWNWELL_GAMEPLAY_ORACLE
        amigaRendererDrawAsset(&oracle, pack, packEnd,
                               bob.sprite, bob.frame, bob.x, bob.y, bob.flip);
        ++gDownwellGameplayBobChecks;
#endif
        int bottom = y + height;
        if (y < 0) y = 0;
        if (bottom > downwellDisplayHeight) bottom = downwellDisplayHeight;
        // Only this display contains the BOB. Preserve pending terrain damage
        // in either buffer, but do not invalidate the untouched other display.
        rows.damage(origin, y, bottom - y, (UBYTE)(1u << buffer));
    }
    AmigaHardware::blitterDrain();
#ifdef DOWNWELL_GAMEPLAY_ORACLE
#ifdef DOWNWELL_BOB_VERIFY
    // The short overflow tape need not cause combat damage. Exercise the
    // prepared text path explicitly without changing simulation or RNG.
    if (damageGlyphsReady && gDownwellDamageTextChecks<32) {
        const unsigned sample=gDownwellDamageTextChecks;
        const int values[]={0,1,8,12,99,123456789,-17,(-2147483647-1)};
        downwell::DamageNumberText label;label.formatInteger(values[sample&7]);
        const int x=(sample<16?104:258)+int(sample&15), y=(sample&1)?278:0;
        const unsigned testOrigin=(sample&2)?319:311;
        AmigaRenderer actualText=renderer,referenceText=oracle;
        amigaRendererSetGameOrigin(&actualText,testOrigin);
        amigaRendererSetGameOrigin(&referenceText,testOrigin);
        damageText.draw(actualText,damageGlyphs,values[sample&7],x,y);
        label.draw(x,y,[&](unsigned glyph,int px,int py,unsigned pen){
            amigaRendererDrawAssetPen(&referenceText,pack,packEnd,glyph,0,px,py,0,pen);
        });
        rows.damage(testOrigin,y?y-1:0,y?7:11,(UBYTE)(1u<<buffer));
        ++gDownwellDamageTextChecks;
    }
#endif
    for (unsigned byte = 0; byte < ringBytes; ++byte)
        if (expected[byte] != renderer.game[byte]) ++gDownwellGameplayBobFailures;
#ifdef DOWNWELL_BOB_VERIFY
    if (gDownwellGameplayBobChecks >= 100 && gDownwellDamageTextChecks>=32) downwellGameplayBobsReady();
#endif
#endif
}

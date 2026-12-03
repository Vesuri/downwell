#ifndef DOWNWELL_AMIGA_SHOP_MENU_H
#define DOWNWELL_AMIGA_SHOP_MENU_H
#include "AmigaHudScratch.h"
#include "AmigaRenderer.h"
#include "core/ShopMenuText.h"

// Retained overlay commands: redraw only the union of changed asset bounds.
// The pristine world/ring is never touched. With a scratch layer the union is
// composed there and copied over the shown HUD (AmigaHudScratch, W1.26). This object belongs in static/Fast
// storage rather than the small Amiga task stack.
struct AmigaShopMenu {
    struct Command {
        int id = 0, frame = 0, x = 0, y = 0, pen = 0;
        bool operator==(const Command& b) const {
            return id == b.id && frame == b.frame && x == b.x && y == b.y && pen == b.pen;
        }
    };
    enum { capacity = 128 };
    struct Rect { int left, top, right, bottom; };
    Command previous[capacity], current[capacity];
    Rect rects[capacity + 1]; // draw()'s dirty rectangles, kept off the task stack
    unsigned previousCount = 0, count = 0;
    bool valid = true;
    bool hudDirty = false;
    int hudLeft=38,hudTop=44,hudRight=126,hudBottom=68;
    // Retires queued blits before the CPU copies a composed scratch over the HUD.
    void (*retireBlits)() = nullptr;
    void reset() { previousCount = count = 0; valid = true; hudDirty = false; }
    bool outlined(unsigned i) const {
        if (i + 4 >= count) return false;
        const Command* c = current + i;
        const int x = c[4].x, y = c[4].y;
        static const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        if (!c[4].pen) return false;
        for (unsigned k = 0; k < 4; ++k)
            if (c[k].id != c[4].id || c[k].frame != c[4].frame || c[k].pen != 3 ||
                c[k].x != x + dx[k] || c[k].y != y + dy[k]) return false;
        return true;
    }
    // Well columns [left, right) of rows [top, bottom) changed under the menu
    // (the overlay's art moved): recompose them on the next draw.
    void invalidate(int left,int top,int right,int bottom) {
        if(!hudDirty||left<hudLeft)hudLeft=left;
        if(!hudDirty||top<hudTop)hudTop=top;
        if(!hudDirty||right>hudRight)hudRight=right;
        if(!hudDirty||bottom>hudBottom)hudBottom=bottom;
        hudDirty=true;
    }
    void invalidateStreak(int oldOffset=0,int newOffset=0) {
        invalidate(38,44+(oldOffset<newOffset?oldOffset:newOffset),
                   126,68+(oldOffset>newOffset?oldOffset:newOffset));
    }
    void append(Command command) {
        if (count == capacity) { valid = false; return; }
        current[count++] = command;
    }
    void asset(int id, unsigned frame, int x, int y) { append({id,int(frame),x,y,0}); }
    void mask(int id, int x, int y, unsigned pen) { append({id,0,x,y,int(pen)}); }
    void arrow(int phase, int x, int y, int angle) {
        // Negative draw_sprite subimages use the counter's image_index (zero).
        asset(484, (phase < 0 ? 0 : phase / 4) + (angle == 270 ? 768 : 0), x, y);
    }
    void text(downwell::ShopMenuText kind, unsigned value, int x, int y, bool red) {
        downwell::drawShopMenuText(*this, kind, value, x, y, red);
    }
    bool draw(AmigaRenderer* renderer, const UBYTE* pack, const UBYTE* end,
              const downwell::ShopWorld::Instance* shop, int viewX, int viewY,
              unsigned currency, void (*overlay)(AmigaRenderer*, void*) = nullptr,
              void* overlayContext = nullptr, UBYTE* scratch = nullptr) {
        count = 0; valid = true;
        if (shop && !downwell::drawShopMenu(*shop, viewX, viewY, 284, currency, *this)) return false;
        if (!valid) return false;
        // W3.12: one rectangle per changed command (its old and new
        // bounds), merged while they touch, each recomposed on its own: the
        // cursor wobble moves the arrow and the text lines, not the box.
        unsigned rectCount = 0;
        if (hudDirty) rects[rectCount++] = {hudLeft, hudTop, hudRight, hudBottom};
        auto bounds = [&](const Command& command, Rect& r) {
            int x, y, w, h;
            if (!amigaRendererAssetBounds(pack, end, command.id, command.frame,
                    command.x, command.y, 0, &x, &y, &w, &h)) { valid = false; return; }
            if (x < r.left) r.left = x;
            if (y < r.top) r.top = y;
            if (x + w > r.right) r.right = x + w;
            if (y + h > r.bottom) r.bottom = y + h;
        };
        const unsigned maximum = count > previousCount ? count : previousCount;
        for (unsigned i = 0; i < maximum; ++i) {
            if (i < count && i < previousCount && current[i] == previous[i]) continue;
            Rect r = {160, 284, 0, 0};
            if (i < count) bounds(current[i], r);
            if (i < previousCount) bounds(previous[i], r);
            if (!valid) return false;
            if (r.left < 0) r.left = 0;
            if (r.top < 0) r.top = 0;
            if (r.right > 160) r.right = 160;
            if (r.bottom > 284) r.bottom = 284;
            if (r.left < r.right && r.top < r.bottom) rects[rectCount++] = r;
        }
        for (bool merged = true; merged;) {
            merged = false;
            for (unsigned a = 0; a < rectCount; ++a)
                for (unsigned b = a + 1; b < rectCount; ++b) {
                    Rect& p = rects[a];
                    const Rect& q = rects[b];
                    if (q.left > p.right || q.right < p.left || q.top > p.bottom || q.bottom < p.top) continue;
                    if (q.left < p.left) p.left = q.left;
                    if (q.top < p.top) p.top = q.top;
                    if (q.right > p.right) p.right = q.right;
                    if (q.bottom > p.bottom) p.bottom = q.bottom;
                    rects[b--] = rects[--rectCount];
                    merged = true;
                }
        }
        if (rectCount && scratch && retireBlits) retireBlits();
        for (unsigned k = 0; k < rectCount; ++k) {
            const int left = rects[k].left, top = rects[k].top, right = rects[k].right, bottom = rects[k].bottom;
            if (left >= right || top >= bottom) continue;
            AmigaRenderer off;
            AmigaRenderer* to = renderer;
            // The rows' whole width: the overlay's art may reach past the
            // rectangle (its publish clears the clip), as on the shown layer.
            const int wellLeft = downwellPlayfieldX, wellRight = downwellPlayfieldX + downwellPlayfieldWidth;
            if (scratch) {
                AmigaHudScratch::copy(renderer->hud, scratch, wellLeft, top, wellRight, bottom);
                off = AmigaHudScratch::offscreen(*renderer, scratch); to = &off;
            }
            UBYTE* saved = to->target;
            amigaRendererSetClipRect(to, downwellPlayfieldX + left, top, right-left, bottom-top);
            to->target = to->hud;
            amigaRendererFillRect(to, downwellPlayfieldX + left, top, right-left, bottom-top, 0);
            for (unsigned i = 0; i < count; ++i) {
                const auto& c = current[i];
                // W3.12: drawShopMenuText's outlined string (pen 3 at x+1,
                // x-1, y+1 and y-1, then the fill at x, y) in one pass.
                if (outlined(i) && amigaRendererDrawAssetOutlined(to, pack, end, current[i+4].id,
                        current[i+4].frame, downwellPlayfieldX+current[i+4].x, current[i+4].y,
                        current[i+4].pen)) { i += 4; continue; }
                if (c.pen) amigaRendererDrawAssetPen(to, pack, end, c.id, c.frame,
                    downwellPlayfieldX+c.x, c.y, 0, c.pen);
                else amigaRendererDrawAsset(to, pack, end, c.id, c.frame,
                    downwellPlayfieldX+c.x, c.y, 0);
            }
            // HUD Draw follows world/shop Draw. Restore intersecting HUD art
            // inside this same clip, without clearing the menu underneath it.
            if (overlay) overlay(to, overlayContext);
            amigaRendererClearClipRect(to);
            to->target = saved;
            if (scratch) AmigaHudScratch::copy(scratch, renderer->hud, wellLeft, top, wellRight, bottom);
        }
        previousCount = count;
        hudDirty = false;
        for (unsigned i = 0; i < count; ++i) previous[i] = current[i];
        return true;
    }
};
#endif

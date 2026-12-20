// W1.40: the pause overlay's cached backdrop and one-pass outlines must
// compose exactly the screens of the plain composition (every tile and
// every outline shift drawn), over a HUD whose side columns stay untouched.
#include "platform/amiga/AmigaPausePlainComposition.h"
#include "downwell-menu-text.h"
#include "downwell-palettes.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

// The overlay never blits; satisfy the renderer's blitter references.
int amigaBlitterDrawPlanarMasked(const UBYTE*, const UBYTE*, UWORD, UWORD, UWORD, UBYTE*, UWORD, UWORD,
                                 UWORD, UWORD, UWORD, UWORD, UWORD, int,UWORD) { return 0; }
int amigaBlitterClearPlanar(UBYTE*, UWORD, UWORD) { return 0; }
int amigaBlitterSolidRect(UBYTE*, UWORD, UWORD, UWORD, UWORD, UWORD, UWORD, UWORD) { return 0; }

using namespace downwell;
using Menu = PauseMenu;

static std::vector<UBYTE> load(const char* path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

int main(int argc, char** argv) {
    assert(argc == 3);
    const auto pause = load(argv[1]), game = load(argv[2]);
    assert(!pause.empty() && !game.empty());
    const AmigaPauseOverlay::Packs packs{pause.data(), pause.data() + pause.size(), game.data(), game.data() + game.size()};
    for (unsigned code = 33; code < 127; ++code) { // every glyph takes the one-pass outline
        int ox, oy, w, h, planeBytes;
        if (!amigaRendererAssetPixels(packs.pause, packs.pauseEnd, UWORD(64800 + code), 0, &ox, &oy, &w, &h, &planeBytes))
            continue;
        assert(w <= 14 && h <= 24 && planeBytes == 2);
    }
    PauseMenuText text;
    assert(text.configure(menu_text::entries, menu_text::count, "english"));
    SaveFile save; save.totalGems = 1500; save.shader = 2;
    Menu::View view{&text, palettes::entries, palettes::count, &save, UnlockProgress::from(5000), 1, 2, false};

    std::vector<UBYTE> world(downwellGameRingBytes), hud(downwellLayerBytes), plainHud, plainScratch(downwellLayerBytes);
    for (size_t i = 0; i < hud.size(); ++i) hud[i] = UBYTE(i * 131u + 7u);
    plainHud = hud;
    std::vector<UBYTE> scratch(AmigaPauseOverlay::scratchBytes);
    AmigaRenderer fast{}, plain{};
    amigaRendererInit(&fast, world.data(), hud.data());
    amigaRendererInit(&plain, world.data(), plainHud.data());
    AmigaPauseOverlay::begin(&fast, scratch.data());
    std::memcpy(plainScratch.data(), plainHud.data(), downwellLayerBytes);

    Menu m; m.openPause(false);
    unsigned screens = 0;
    const auto compare = [&](Menu& menu) {
        Menu reference = menu; // draw() advances the palette screen's runner
        AmigaPausePlainComposition::compose(plain, plainScratch.data(), packs, reference, view);
        std::memcpy(plainHud.data(), plainScratch.data(), downwellLayerBytes);
        AmigaPauseOverlay::compose(&fast, scratch.data(), packs, menu, view);
        AmigaPauseOverlay::publish(&fast, scratch.data());
        if (std::memcmp(hud.data(), plainHud.data(), downwellLayerBytes)) {
            for (size_t i = 0; i < hud.size(); ++i)
                if (hud[i] != plainHud[i]) {
                    std::fprintf(stderr, "screen %d cursor %d: byte %zu (plane %zu row %zu byte %zu) %02x != %02x\n",
                                 int(menu.screen), menu.cursor, i, i / downwellPlaneBytes,
                                 i % downwellPlaneBytes / 48, i % 48, hud[i], plainHud[i]);
                    break;
                }
            assert(false);
        }
        ++screens;
    };
    const auto settle = [&](Menu& menu) {
        for (int i = 0; i < 6; ++i) { compare(menu); (void)menu.step({}, save, view.unlock); }
    };
    using S = Menu::Screen;
    for (int cursor = 0; cursor <= 6; ++cursor) { m.enter(S::pause, cursor); settle(m); }
    view.hard = true; m.enter(S::pause, 2); settle(m);
    m.enter(S::confirm, 0); m.confirmType = Menu::Confirm::quit; settle(m);
    m.enter(S::confirm, 1); m.confirmType = Menu::Confirm::retry; settle(m);
    m.enter(S::palette, 0); settle(m);
    for (int i = 0; i < 4; ++i) { Menu::Input right; right.rightPressed = right.right = true; (void)m.step(right, save, view.unlock); settle(m); }
    save.furthestReached = 113; save.bestCombo = 41; save.fastestGame = 75123;
    m.enter(S::stats, 0); settle(m);
    m.enter(S::options, 2); settle(m);
    save.totalGems = 600000; view.unlock = UnlockProgress::from(600000);
    m.enter(S::pause, 0); settle(m);
    // The SKIP_TO_GAME run's first pause: 1-1, a fresh save.
    save = SaveFile{}; view.unlock = UnlockProgress::from(0); view.area = 1; view.level = 1; view.hard = false;
    AmigaPauseOverlay::begin(&fast, scratch.data());
    for (int cursor = 0; cursor <= 6; ++cursor) { m.enter(S::pause, cursor); settle(m); }
    std::printf("Pause overlay: %u screens match the plain composition, side columns untouched\n", screens);
    return 0;
}

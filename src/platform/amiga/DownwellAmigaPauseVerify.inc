// DOWNWELL_PAUSE_VERIFY code of DownwellAmiga.cpp (W1.40). Each part is
// included at its place inside that verifier's conditional;
// DOWNWELL_VERIFY_PART selects it. No include guard.
//
// Once the run can pause, every pause screen is composed on the target by
// the plain composition (AmigaPausePlainComposition, before W1.40: every
// tile and outline shift, then the whole rows copied over the shown HUD)
// and by AmigaPauseOverlay (cached backdrop, one-pass outlines, the well's
// copy), timed in beam ticks (313 x 256 per PAL field). The two composed
// layers must be byte-identical. Each screen's composition time is kept
// (the first of a screen draws its backdrop).
#if DOWNWELL_VERIFY_PART == 1
volatile ULONG gDownwellPauseVerifyScreens, gDownwellPauseVerifyFailures;
volatile ULONG gDownwellPauseVerifyPlainTicks, gDownwellPauseVerifyPlainMax;
volatile ULONG gDownwellPauseVerifyFastTicks, gDownwellPauseVerifyFastMax;
volatile ULONG gDownwellPauseVerifyPublishMax, gDownwellPauseVerifyScreenTicks[80];
UBYTE* volatile gDownwellPauseVerifyPlain; UBYTE* volatile gDownwellPauseVerifyFast;
volatile ULONG gDownwellPauseVerifyFirstDiff = ~0UL, gDownwellPauseVerifyDiffValues, gDownwellPauseVerifyDiffScreen;
__attribute__((noinline, used)) void downwellPauseVerifyReady() { __asm__ volatile("" ::: "memory"); }
static ULONG pauseVerifyTicks() {
    UWORD field, high, low;
    do {
        field = AmigaPlatform::vblankCount();
        high = AmigaHardware::readRegister(vposr);
        low = AmigaHardware::readRegister(vhposr);
    } while (field != AmigaPlatform::vblankCount() || ((high ^ AmigaHardware::readRegister(vposr)) & 1u));
    const ULONG line = ULONG((high & 1u) << 8 | (low >> 8));
    return ULONG(field) * 313UL * 256UL + line * 256UL + (low & 0xffu);
}
#endif
#if DOWNWELL_VERIFY_PART == 2
            {
                static bool pauseVerified = false;
                if (!pauseVerified && port.tick() >= 30 && pausable && !pauseMenu.open()) {
                    pauseVerified = true;
                    fenceDisplay();
                    if (!selectPauseBank().data) { exitCode=downwellGameplayFailed(__LINE__); break; }
                    const auto bank = overlayBank.view(TransientOwner::pause);
                    const AmigaPauseOverlay::Packs packs{bank.data, bank.data + bank.bytes, activeGamePack, activeGamePackEnd};
                    UBYTE* shown = static_cast<UBYTE*>(AllocMem(downwellLayerBytes, MEMF_ANY));
                    UBYTE* fast = static_cast<UBYTE*>(AllocMem(AmigaPauseOverlay::scratchBytes, MEMF_ANY));
                    UBYTE* plain = static_cast<UBYTE*>(AllocMem(downwellLayerBytes, MEMF_ANY));
                    if (!shown || !fast || !plain) { exitCode=downwellGameplayFailed(__LINE__); break; }
                    AmigaHardware::blitterDrain();
                    memcpy(shown, memory.hud(), downwellLayerBytes);
                    AmigaPauseOverlay::begin(&renderer, fast);
                    memcpy(plain, memory.hud(), downwellLayerBytes);
                    using Menu = downwell::PauseMenu;
                    using S = Menu::Screen;
                    const auto unlock = downwell::UnlockProgress::from(saveState.totalGems);
                    Menu::View view;
                    view.text = &pauseText; view.palettes = downwell::palettes::entries;
                    view.paletteCount = downwell::palettes::count; view.save = &saveState; view.unlock = unlock;
                    view.area = port.runStage().area; view.level = port.runStage().level; view.hard = port.hardMode();
                    const auto measure = [&](Menu& menu) {
                        Menu reference = menu; // draw() advances the palette screen's runner
                        const ULONG t0 = pauseVerifyTicks();
                        AmigaPausePlainComposition::compose(renderer, plain, packs, reference, view);
                        {
                            const ULONG* from = reinterpret_cast<const ULONG*>(plain);
                            ULONG* to = reinterpret_cast<ULONG*>(memory.hud());
                            for (unsigned i = 0; i < downwellLayerBytes / 4; ++i) to[i] = from[i];
                        }
                        const ULONG t1 = pauseVerifyTicks();
                        AmigaPauseOverlay::compose(&renderer, fast, packs, menu, view);
                        const ULONG t2 = pauseVerifyTicks();
                        AmigaPauseOverlay::publish(&renderer, fast);
                        const ULONG t3 = pauseVerifyTicks();
                        for (unsigned i = 0; i < downwellLayerBytes; ++i)
                            if (plain[i] != fast[i] || plain[i] != memory.hud()[i]) {
                                if (!gDownwellPauseVerifyFailures) {
                                    gDownwellPauseVerifyFirstDiff = i; gDownwellPauseVerifyDiffScreen = gDownwellPauseVerifyScreens;
                                    gDownwellPauseVerifyDiffValues = ULONG(plain[i]) << 16 | ULONG(fast[i]) << 8 | memory.hud()[i];
                                    gDownwellPauseVerifyPlain = static_cast<UBYTE*>(AllocMem(downwellLayerBytes, MEMF_ANY));
                                    gDownwellPauseVerifyFast = static_cast<UBYTE*>(AllocMem(downwellLayerBytes, MEMF_ANY));
                                    if (gDownwellPauseVerifyPlain && gDownwellPauseVerifyFast) {
                                        memcpy(gDownwellPauseVerifyPlain, plain, downwellLayerBytes);
                                        memcpy(gDownwellPauseVerifyFast, fast, downwellLayerBytes);
                                    }
                                }
                                ++gDownwellPauseVerifyFailures; break;
                            }
                        const ULONG plainTicks = t1 - t0, composed = t3 - t1;
                        gDownwellPauseVerifyPlainTicks += plainTicks;
                        if (plainTicks > gDownwellPauseVerifyPlainMax) gDownwellPauseVerifyPlainMax = plainTicks;
                        gDownwellPauseVerifyFastTicks += composed;
                        if (composed > gDownwellPauseVerifyFastMax) gDownwellPauseVerifyFastMax = composed;
                        if (t3 - t2 > gDownwellPauseVerifyPublishMax) gDownwellPauseVerifyPublishMax = t3 - t2;
                        if (gDownwellPauseVerifyScreens < 80) gDownwellPauseVerifyScreenTicks[gDownwellPauseVerifyScreens] = t2 - t1;
                        ++gDownwellPauseVerifyScreens;
                    };
                    const auto settle = [&](Menu& menu) {
                        for (int i = 0; i < 6; ++i) { measure(menu); (void)menu.step({}, saveState, unlock); }
                    };
                    Menu menu; menu.openPause(false);
                    for (int cursor = 0; cursor <= 6; ++cursor) { menu.enter(S::pause, cursor); settle(menu); }
                    menu.enter(S::confirm, 0); menu.confirmType = Menu::Confirm::quit; settle(menu);
                    menu.enter(S::palette, 0); settle(menu);
                    menu.enter(S::stats, 0); settle(menu);
                    menu.enter(S::options, 2); settle(menu);
                    memcpy(memory.hud(), shown, downwellLayerBytes);
                    FreeMem(plain, downwellLayerBytes);
                    FreeMem(fast, AmigaPauseOverlay::scratchBytes);
                    FreeMem(shown, downwellLayerBytes);
                    overlayBank.release();
                    downwellPauseVerifyReady();
                }
            }
#endif

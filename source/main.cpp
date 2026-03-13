/**
 * @file main.cpp
 * @brief noled-toggle — Screen-off overlay with active input passthrough.
 *
 * Turns off the screen backlight while keeping all controller input active
 * for the running application. Primary use case: Moonlight / streaming apps
 * where you want to play with the screen off.
 *
 * Activation:   Hold A for 2.5 seconds from the overlay menu.
 * Deactivation: Hold L+R+B for 5s (silent) + 1.5s (visual confirmation).
 * Escape:       Tesla combo or power button always work as backup exits.
 *
 * Stay-awake is always active via idle:sys keepAlive pings.
 *
 * @author  kemalsanli
 * @license GPL-2.0
 * @see     https://github.com/kemalsanli/noled-toggle
 */

#define TESLA_INIT_IMPL
#include <tesla.hpp>
#include <memory>

// ---------------------------------------------------------------------------
// Configuration
// ---------------------------------------------------------------------------

static constexpr const char *APP_VERSION = "1.0.0";

static constexpr u64 ACTIVATE_DURATION_MS  = 2500;
static constexpr u64 EXIT_SILENT_MS        = 5000;
static constexpr u64 EXIT_VISUAL_MS        = 1500;
static constexpr u64 KEEPALIVE_INTERVAL_MS = 30'000;

/// Any frame gap >500ms while active means we were interrupted (Tesla combo
/// hid the overlay, device slept, etc.). Restore and exit cleanly.
static constexpr u64 INTERRUPT_GAP_MS = 500;

static constexpr s32 BAR_HEIGHT = 8;
static constexpr s32 BAR_MARGIN = 40;

static constexpr u64 EXIT_COMBO =
    HidNpadButton_L | HidNpadButton_R | HidNpadButton_B;

// ---------------------------------------------------------------------------
// State machine
// ---------------------------------------------------------------------------

enum class AppState {
    Activating,  ///< User holding A, progress bar visible.
    Blackout,    ///< Screen off, input passes through to the game.
    Exiting,     ///< Screen on, visual confirmation bar filling.
    Done         ///< Cleanup and exit.
};

// ---------------------------------------------------------------------------
// Globals
// ---------------------------------------------------------------------------

static bool    g_lblAvailable  = false;
static bool    g_backlightOff  = false;
static Service g_idleSrv;
static bool    g_idleAvailable = false;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static void keepAlive() {
    if (g_idleAvailable)
        serviceDispatch(&g_idleSrv, 5);
}

static void backlightOff() {
    if (g_lblAvailable) {
        lblSwitchBacklightOff(0);
        g_backlightOff = true;
    }
}

static void backlightOn() {
    if (g_backlightOff && g_lblAvailable) {
        lblSwitchBacklightOn(0);
        g_backlightOff = false;
    }
}

static void restoreAll() {
    tsl::hlp::requestForeground(true);
    backlightOn();
}

// ===========================================================================
// ToggleElement
// ===========================================================================

class ToggleElement : public tsl::elm::Element {
public:
    AppState state() const { return m_state; }

    void processInput(u64 keysHeld) {
        switch (m_state) {
        case AppState::Activating: processActivating(keysHeld); break;
        case AppState::Blackout:   processBlackout(keysHeld);   break;
        case AppState::Exiting:    processExiting(keysHeld);    break;
        case AppState::Done:       break;
        }
    }

    void draw(tsl::gfx::Renderer *renderer) override {
        renderer->fillScreen(tsl::Color{0x0, 0x0, 0x0, 0xF});

        switch (m_state) {
        case AppState::Activating:
            drawActivating(renderer);
            break;

        case AppState::Blackout:
            backlightOff();
            tickKeepAlive();
            break;

        case AppState::Exiting:
            backlightOn();
            drawExiting(renderer);
            break;

        case AppState::Done:
            break;
        }
    }

    void layout(u16, u16, u16, u16) override {
        setBoundaries(0, 0, tsl::cfg::FramebufferWidth, tsl::cfg::FramebufferHeight);
    }

private:
    AppState m_state = AppState::Activating;

    u64  m_activateStartTick = 0;
    bool m_activateStarted   = false;
    int  m_activatePct       = 0;

    u64  m_comboStartTick    = 0;
    bool m_comboActive       = false;
    u64  m_lastKeepAliveTick = 0;

    u64  m_exitVisualStart   = 0;
    int  m_exitPct           = 0;

    // -- State processors ---------------------------------------------------

    void processActivating(u64 keysHeld) {
        const bool aHeld = (keysHeld & HidNpadButton_A) != 0;

        if (!m_activateStarted) {
            m_activateStarted  = true;
            m_activateStartTick = armGetSystemTick();
            return;
        }

        if (!aHeld) {
            m_state = AppState::Done;
            return;
        }

        const u64 elapsedMs =
            armTicksToNs(armGetSystemTick() - m_activateStartTick) / 1'000'000;
        m_activatePct = std::min(100,
            static_cast<int>((elapsedMs * 100) / ACTIVATE_DURATION_MS));

        if (m_activatePct >= 100) {
            tsl::hlp::requestForeground(false);
            m_state = AppState::Blackout;
        }
    }

    void processBlackout(u64 keysHeld) {
        const bool comboHeld = (keysHeld & EXIT_COMBO) == EXIT_COMBO;

        if (!comboHeld) {
            m_comboActive    = false;
            m_comboStartTick = 0;
            return;
        }

        if (!m_comboActive) {
            m_comboActive    = true;
            m_comboStartTick = armGetSystemTick();
            return;
        }

        const u64 elapsedMs =
            armTicksToNs(armGetSystemTick() - m_comboStartTick) / 1'000'000;

        if (elapsedMs >= EXIT_SILENT_MS) {
            tsl::hlp::requestForeground(true);
            m_exitVisualStart = armGetSystemTick();
            m_exitPct         = 0;
            m_state           = AppState::Exiting;
        }
    }

    void processExiting(u64 keysHeld) {
        const bool comboHeld = (keysHeld & EXIT_COMBO) == EXIT_COMBO;

        if (!comboHeld) {
            tsl::hlp::requestForeground(false);
            backlightOff();
            m_comboActive    = false;
            m_comboStartTick = 0;
            m_state          = AppState::Blackout;
            return;
        }

        const u64 elapsedMs =
            armTicksToNs(armGetSystemTick() - m_exitVisualStart) / 1'000'000;
        m_exitPct = std::min(100,
            static_cast<int>((elapsedMs * 100) / EXIT_VISUAL_MS));

        if (m_exitPct >= 100)
            m_state = AppState::Done;
    }

    void tickKeepAlive() {
        const u64 now       = armGetSystemTick();
        const u64 elapsedMs =
            armTicksToNs(now - m_lastKeepAliveTick) / 1'000'000;

        if (m_lastKeepAliveTick == 0 || elapsedMs >= KEEPALIVE_INTERVAL_MS) {
            keepAlive();
            m_lastKeepAliveTick = now;
        }
    }

    // -- Drawing ------------------------------------------------------------

    s32 drawHeader(tsl::gfx::Renderer *renderer) {
        const s32 fbW = tsl::cfg::FramebufferWidth;
        s32 cursorX = 20;
        constexpr s32 titleY    = 50;
        constexpr s32 titleSize = 26;

        auto [noW, noH] = renderer->drawString("no", false, cursorX, titleY,
            titleSize, tsl::Color{0xF, 0x2, 0x2, 0xF});
        cursorX += noW;

        auto [ledW, ledH] = renderer->drawString("led-", false, cursorX, titleY,
            titleSize, tsl::Color{0xF, 0xF, 0xF, 0xF});
        cursorX += ledW;

        auto [togW, togH] = renderer->drawString("toggle", false, cursorX, titleY,
            titleSize, tsl::Color{0x2, 0xE, 0x5, 0xF});
        cursorX += togW;

        char ver[16];
        snprintf(ver, sizeof(ver), "v%s", APP_VERSION);
        renderer->drawString(ver, false, cursorX + 10, titleY + 5, 15,
            tsl::Color{0x5, 0x5, 0x5, 0xF});

        renderer->drawString("github.com/kemalsanli", false, 20, 72, 13,
            tsl::Color{0x5, 0x5, 0x5, 0xF});

        constexpr s32 sepY = 90;
        renderer->drawRect(20, sepY, fbW - 40, 1,
            tsl::Color{0x3, 0x3, 0x3, 0xF});

        return sepY;
    }

    void drawProgressBar(tsl::gfx::Renderer *renderer, s32 y, int pct) {
        const s32 fbW = tsl::cfg::FramebufferWidth;
        const s32 cx  = fbW / 2;
        const s32 barX = BAR_MARGIN;
        const s32 barW = fbW - BAR_MARGIN * 2;

        renderer->drawRect(barX, y, barW, BAR_HEIGHT,
            tsl::Color{0x2, 0x2, 0x2, 0xF});

        const s32 fillW = (barW * pct) / 100;
        if (fillW > 0)
            renderer->drawRect(barX, y, fillW, BAR_HEIGHT,
                tsl::Color{0x0, 0xD, 0x8, 0xF});

        char pctText[8];
        snprintf(pctText, sizeof(pctText), "%d%%", pct);
        auto [pw, ph] = renderer->drawString(pctText, false, 0, 0, 16,
            tsl::Color{0x0, 0x0, 0x0, 0x0});
        renderer->drawString(pctText, false, cx - pw / 2,
            y + BAR_HEIGHT + 22, 16, tsl::Color{0x8, 0x8, 0x8, 0xF});
    }

    void drawActivating(tsl::gfx::Renderer *renderer) {
        const s32 fbW = tsl::cfg::FramebufferWidth;
        const s32 fbH = tsl::cfg::FramebufferHeight;
        const s32 cx  = fbW / 2;

        drawHeader(renderer);

        auto [tw, th] = renderer->drawString("Screen Off", false, 0, 0, 22,
            tsl::Color{0x0, 0x0, 0x0, 0x0});
        renderer->drawString("Screen Off", false, cx - tw / 2, fbH / 2 - 60, 22,
            tsl::Color{0xF, 0xF, 0xF, 0xF});

        auto [iw, ih] = renderer->drawString("Hold to activate", false,
            0, 0, 16, tsl::Color{0x0, 0x0, 0x0, 0x0});
        renderer->drawString("Hold to activate", false,
            cx - iw / 2, fbH / 2 - 10, 16, tsl::Color{0x8, 0x8, 0x8, 0xF});

        drawProgressBar(renderer, fbH / 2 + 30, m_activatePct);

        auto [ew, eh] = renderer->drawString("Exit: hold L+R+B", false,
            0, 0, 13, tsl::Color{0x0, 0x0, 0x0, 0x0});
        renderer->drawString("Exit: hold L+R+B", false,
            cx - ew / 2, fbH - 60, 13, tsl::Color{0x5, 0x5, 0x5, 0xF});
    }

    void drawExiting(tsl::gfx::Renderer *renderer) {
        const s32 fbW = tsl::cfg::FramebufferWidth;
        const s32 fbH = tsl::cfg::FramebufferHeight;
        const s32 cx  = fbW / 2;

        drawHeader(renderer);

        auto [tw, th] = renderer->drawString("Keep pressing...", false, 0, 0, 22,
            tsl::Color{0x0, 0x0, 0x0, 0x0});
        renderer->drawString("Keep pressing...", false, cx - tw / 2, fbH / 2 - 60, 22,
            tsl::Color{0xF, 0xF, 0xF, 0xF});

        auto [iw, ih] = renderer->drawString("L + R + B", false,
            0, 0, 16, tsl::Color{0x0, 0x0, 0x0, 0x0});
        renderer->drawString("L + R + B", false,
            cx - iw / 2, fbH / 2 - 10, 16, tsl::Color{0x8, 0x8, 0x8, 0xF});

        drawProgressBar(renderer, fbH / 2 + 30, m_exitPct);
    }
};

// ===========================================================================
// ToggleGui — input routing and sleep/wake detection
// ===========================================================================

class ToggleGui : public tsl::Gui {
public:
    tsl::elm::Element *createUI() override {
        m_element = new ToggleElement();
        return m_element;
    }

    void update() override {}

    bool handleInput(u64 keysDown, u64 keysHeld, const HidTouchState &touchPos,
                     HidAnalogStickState joyStickPosLeft,
                     HidAnalogStickState joyStickPosRight) override {
        if (!m_element) return false;

        const u64 now = armGetSystemTick();

        const auto st = m_element->state();
        if (m_lastFrameTick != 0 &&
            (st == AppState::Blackout || st == AppState::Exiting)) {
            const u64 gapMs =
                armTicksToNs(now - m_lastFrameTick) / 1'000'000;
            if (gapMs > INTERRUPT_GAP_MS) {
                restoreAll();
                tsl::Overlay::get()->close();
                return true;
            }
        }
        m_lastFrameTick = now;

        m_element->processInput(keysHeld);

        if (m_element->state() == AppState::Done) {
            restoreAll();
            tsl::goBack();
            return true;
        }

        return true;
    }

private:
    ToggleElement *m_element       = nullptr;
    u64            m_lastFrameTick = 0;
};

// ===========================================================================
// ToggleOverlay — service lifecycle and GUI creation
// ===========================================================================

class ToggleOverlay : public tsl::Overlay {
public:
    void initServices() override {
        g_lblAvailable  = R_SUCCEEDED(lblInitialize());
        g_idleAvailable = R_SUCCEEDED(smGetService(&g_idleSrv, "idle:sys"));
    }

    void exitServices() override {
        restoreAll();

        if (g_idleAvailable) {
            serviceClose(&g_idleSrv);
            g_idleAvailable = false;
        }
        if (g_lblAvailable)
            lblExit();
    }

    std::unique_ptr<tsl::Gui> loadInitialGui() override {
        restoreAll();
        return std::make_unique<ToggleGui>();
    }
};

// ---------------------------------------------------------------------------

int main(int argc, char **argv) {
    return tsl::loop<ToggleOverlay>(argc, argv);
}

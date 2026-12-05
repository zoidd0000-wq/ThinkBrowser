#pragma once

#include "gfx.h"
#include "wv.h"
#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

inline constexpr UINT WM_APP_FAVICON = WM_APP + 1;
inline constexpr UINT WM_APP_SUGGESTIONS = WM_APP + 2;

inline constexpr float kTopbarH = 38.0f;
inline constexpr float kCaptionBtnW = 46.0f;
inline constexpr float kDefaultSidebarW = 236.0f;
inline constexpr float kMinSidebarW = 180.0f;
inline constexpr float kMaxSidebarW = 400.0f;
inline constexpr float kMinCardW = 360.0f;
inline constexpr float kSidebarCollapsedW = 10.0f;
inline constexpr float kSidebarPad = 12.0f;
inline constexpr float kOuterMargin = 10.0f;
inline constexpr float kSidebarAnimDur = 0.16f;
inline constexpr float kMinWinW = 680.0f;
inline constexpr float kMinWinH = 440.0f;

inline constexpr float kTabStartY = kTopbarH + 10.0f;
inline constexpr float kTabH = 32.0f;
inline constexpr float kTabStep = 36.0f;
inline constexpr float kTopAppH = 42.0f;
inline constexpr float kTopAppGap = 6.0f;
inline constexpr float kSidebarBottomPad = 50.0f;

inline constexpr const char* kSvgSidebar =
    "M3 5 H21 A2 2 0 0 1 23 7 V17 A2 2 0 0 1 21 19 H3 A2 2 0 0 1 1 17 V7 A2 2 0 0 1 3 5 Z "
    "M8.5 5 V19 M4.2 9 H6.2 M4.2 12 H6.2";
inline constexpr const char* kSvgBack = "M19 12 H5 M11 6 L5 12 L11 18";
inline constexpr const char* kSvgForward = "M5 12 H19 M13 6 L19 12 L13 18";
inline constexpr const char* kSvgReload = "M19.52 9.26 A8 8 0 1 0 17.66 17.66 M19.52 4.2 V9.26 H14.4";
inline constexpr const char* kSvgPlus = "M12 5 V19 M5 12 H19";
inline constexpr const char* kSvgClose = "M7 7 L17 17 M17 7 L7 17";
inline constexpr const char* kSvgBookmark = "M7 4 H17 A1 1 0 0 1 18 5 V20 L12 16 L6 20 V5 A1 1 0 0 1 7 4 Z";
inline constexpr const char* kSvgClear =
    "M12 5 V19 M6.5 13.5 L12 19 L17.5 13.5";
inline constexpr const char* kSvgGlobe =
    "M12 2 A10 10 0 1 0 12 22 A10 10 0 1 0 12 2 Z "
    "M2 12 H22 M12 2 A4.5 10 0 0 1 12 22 A4.5 10 0 0 1 12 2 Z";
inline constexpr const char* kSvgSearch =
    "M11 4 A7 7 0 1 0 11 18 A7 7 0 1 0 11 4 Z M16.2 16.2 L20.5 20.5";

template <typename Fn>
inline Fn LoadProc(HMODULE mod, const char* name) {
    return reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(mod, name)));
}

struct RectF {
    float x, y, w, h;
    bool Contains(float px, float py) const {
        return px >= x && py >= y && px <= x + w && py <= y + h;
    }
};

struct Keybind {
    UINT vk = 0;
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
    bool Matches(UINT key, bool c, bool sh, bool a) const {
        return vk != 0 && vk == key && ctrl == c && shift == sh && alt == a;
    }
};

struct CachedFavicon {
    uint64_t id = 0;
    int w = 0;
    int h = 0;
    std::vector<uint8_t> rgba;
};

struct FaviconResult {
    std::wstring cacheKey;
    int w = 0;
    int h = 0;
    std::vector<uint8_t> rgba;
};

struct SuggestionItem {
    std::wstring text;
    bool isUrl = false;
};

struct SuggestionResult {
    std::wstring query;
    uint64_t gen = 0;
    std::vector<SuggestionItem> items;
};

struct SuggestionEngine {
    std::mutex mtx;
    std::condition_variable cv;
    std::thread worker;
    std::wstring pendingQuery;
    uint64_t pendingGen = 0;
    bool hasWork = false;
    bool stop = false;
    HWND targetHwnd = nullptr;
};

struct TabVis {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vw = 0.0f;
    float scale = 1.0f;
    float vscale = 0.0f;
    float glow = 0.0f;
    bool init = false;
};

struct TabDragState {
    bool candidate = false;
    bool active = false;
    bool dropping = false;
    uint64_t tabId = 0;
    bool startedAsTop = false;
    bool inDock = false;
    int targetSlot = 0;

    float startX = 0.0f;
    float startY = 0.0f;
    float grabOffX = 0.0f;
    float grabOffY = 0.0f;

    float floatX = 0.0f;
    float floatY = 0.0f;
    float floatW = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    float vw = 0.0f;
    float morph = 0.0f;
    float vmorph = 0.0f;
    float lift = 0.0f;
    float vlift = 0.0f;
    float dropScale = 1.0f;
    float vdropScale = 0.0f;
    float dropGlow = 0.0f;
};

struct DockLayout {
    float dockX = 0.0f;
    float dockY = 0.0f;
    float dockW = 0.0f;
    int cols = 1;
    float tileW = 48.0f;
    float tileH = kTopAppH;
    float gap = kTopAppGap;
    int rows = 0;
    float targetDockH = 0.0f;
    float regStartY = kTabStartY;
};

struct BrowserTab {
    uint64_t id = 0;
    std::wstring title = L"New Tab";
    std::wstring url;
    std::wstring draft;
    std::wstring pendingUrl;
    std::wstring faviconKey;
    uint64_t faviconId = 0;
    int faviconW = 0;
    int faviconH = 0;
    std::vector<uint8_t> faviconRgba;
    ICoreWebView2Controller* controller = nullptr;
    ICoreWebView2* webview = nullptr;
    RECT lastBounds = {};
    int lastVisible = -1;
    bool canGoBack = false;
    bool canGoForward = false;
    bool creatingWebView = false;
    bool isSuspended = false;
    bool loaded = false;
    bool isTopApp = false;
};

enum class PillAnimMode {
    None,
    Slide,
    FarJump
};

struct AppState {
    GfxContext gfx;
    HWND hwnd = nullptr;
    HWND cornerHwnds[4] = {};
    int cornerSizePx = 0;
    float dpiScale = 1.0f;
    bool running = true;
    bool active = true;
    bool needsRedraw = true;

    HMODULE wvLoaderMod = nullptr;
    ICoreWebView2Environment* wvEnv = nullptr;
    uint64_t nextTabId = 1;
    uint64_t nextFaviconId = 1;
    std::unordered_map<std::wstring, CachedFavicon> faviconCache;

    SuggestionEngine suggestEngine;
    std::unordered_map<std::wstring, std::vector<SuggestionItem>> suggestCache;
    std::vector<SuggestionItem> suggestions;
    std::vector<RectF> suggestionRects;
    std::wstring typedQuery;
    uint64_t suggestGen = 0;
    int selectedSuggestion = -1;
    int hoverSuggestion = -1;

    LRESULT hoverCaption = 0;
    LRESULT pressedCaption = 0;

    float mouseX = -1000.0f;
    float mouseY = -1000.0f;

    bool sidebarOpen = true;
    bool sidebarAnimating = false;
    float sidebarExpandedW = kDefaultSidebarW;
    float sidebarW = kDefaultSidebarW;
    float sidebarAnimStart = kDefaultSidebarW;
    float sidebarAnimTarget = kDefaultSidebarW;
    float sidebarAnimT = 1.0f;
    float sidebarScrollY = 0.0f;
    float sidebarScrollTarget = 0.0f;
    bool scrollAnimActive = false;
    float scrollbarAlpha = 0.0f;
    float scrollIdle = 10.0f;
    bool draggingScrollbar = false;
    float scrollbarGrabOff = 0.0f;
    float listClipTop = 0.0f;
    RectF scrollThumb = {};
    RectF scrollTrack = {};

    bool draggingSplitter = false;
    float splitterGrabOffset = 0.0f;

    std::vector<BrowserTab> tabs;
    int activeTab = 0;

    std::unordered_map<uint64_t, TabVis> tabVis;
    TabDragState drag;
    float dockAnimH = 0.0f;
    float dockAnimVH = 0.0f;
    float tabPillAlpha = 1.0f;
    bool tabAnimActive = false;

    PillAnimMode tabPillMode = PillAnimMode::None;
    float tabPillY = 0.0f;
    float tabPillStartY = 0.0f;
    float tabPillTargetY = 0.0f;
    float tabPillGhostY = 0.0f;
    float tabPillGhostDir = 1.0f;
    float tabPillAnimT = 1.0f;
    float tabPillAnimDur = 0.15f;

    std::wstring addressInput;
    size_t caretPos = 0;
    size_t selAnchor = 0;
    float textScrollX = 0.0f;
    float textOriginX = 0.0f;
    bool addressFocused = true;
    bool draggingText = false;
    double caretBlinkTime = 0.0;

    RectF btnSidebar = {};
    RectF btnBack = {};
    RectF btnForward = {};
    RectF btnReload = {};
    RectF btnNewTab = {};
    RectF btnClear = {};
    RectF clearZone = {};
    float clearHoverT = 0.0f;
    bool clearHoverTarget = false;
    bool clearing = false;
    float clearT = 0.0f;
    bool clearAnimActive = false;
    bool clearRevealed = false;
    bool clearInZone = false;
    float clearIntent = 0.0f;
    float clearDwell = 0.0f;
    float clearLeaveT = 0.0f;
    float clearSpeed = 0.0f;
    double clearLastMoveT = 0.0;
    RectF btnBookmark = {};
    RectF urlBox = {};
    std::vector<RectF> tabRects;
    std::vector<RectF> tabCloseRects;

    bool quickSearchOpen = false;
    uint64_t quickSearchBgId = 0;
    uint64_t nextQuickSearchBgId = 0x80000000ULL;
    int quickSearchBgW = 0;
    int quickSearchBgH = 0;
    std::vector<uint8_t> quickSearchBgRgba;
    bool suppressNextSysChar = false;

    Keybind keybindNewTab{'T', true, false, false};
    Keybind keybindQuickSearch{VK_SPACE, false, false, true};
};

inline void StepSpring(float& x, float& v, float target, float omega, float zeta, float dt) {
    float f = 1.0f + 2.0f * dt * zeta * omega;
    float oo = omega * omega;
    float hoo = dt * oo;
    float hhoo = dt * hoo;
    float detInv = 1.0f / (f + hhoo);
    float detX = f * x + dt * v + hhoo * target;
    float detV = v + hoo * (target - x);
    x = detX * detInv;
    v = detV * detInv;
}

inline int CountTopApps(const AppState& s, uint64_t excludeId = 0) {
    int c = 0;
    for (const auto& t : s.tabs) {
        if (t.id == excludeId) continue;
        if (t.isTopApp) ++c;
    }
    return c;
}

inline int CountRegularTabs(const AppState& s, uint64_t excludeId = 0) {
    int c = 0;
    for (const auto& t : s.tabs) {
        if (t.id == excludeId) continue;
        if (!t.isTopApp) ++c;
    }
    return c;
}

inline DockLayout ComputeDockLayout(const AppState& s, int dockSlotCount) {
    DockLayout dl;
    float sideOriginX = s.sidebarW - s.sidebarExpandedW;
    dl.dockX = sideOriginX + kSidebarPad;
    dl.dockY = kTopbarH + 8.0f;
    dl.dockW = std::max(40.0f, s.sidebarExpandedW - kSidebarPad * 2.0f);
    dl.gap = kTopAppGap;
    dl.cols = (dockSlotCount > 0) ? std::max(1, std::min(3, dockSlotCount)) : 1;
    dl.tileW = (dl.dockW - float(dl.cols - 1) * dl.gap) / float(dl.cols);
    dl.tileH = kTopAppH;
    dl.rows = (dockSlotCount > 0) ? ((dockSlotCount + dl.cols - 1) / dl.cols) : 0;
    float tilesH = (dl.rows > 0) ? (float(dl.rows) * dl.tileH + float(dl.rows - 1) * dl.gap) : 0.0f;
    dl.targetDockH = (dl.rows > 0) ? (tilesH + 19.0f) : 0.0f;
    dl.regStartY = kTabStartY + s.dockAnimH;
    return dl;
}

inline RectF GetTopAppSlotRect(const DockLayout& dl, int slot) {
    int r = slot / dl.cols;
    int c = slot % dl.cols;
    return {
        dl.dockX + float(c) * (dl.tileW + dl.gap),
        dl.dockY + float(r) * (dl.tileH + dl.gap),
        dl.tileW,
        dl.tileH
    };
}

inline std::wstring TrimWhitespace(const std::wstring& in) {
    size_t a = 0;
    while (a < in.size() && in[a] <= L' ') ++a;
    size_t b = in.size();
    while (b > a && in[b - 1] <= L' ') --b;
    return in.substr(a, b - a);
}

inline std::wstring SanitizeSingleLine(std::wstring s) {
    for (wchar_t& c : s) {
        if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
    }
    return s;
}

inline bool IsLikelyUrl(const std::wstring& raw) {
    std::wstring s = TrimWhitespace(raw);
    if (s.empty()) return false;
    if (s.find(L"://") != std::wstring::npos ||
        s.rfind(L"about:", 0) == 0 ||
        s.rfind(L"file:", 0) == 0) {
        return true;
    }
    bool hasSpace = (s.find(L' ') != std::wstring::npos);
    bool hasDot = (s.find(L'.') != std::wstring::npos);
    bool isLocal = (s.rfind(L"localhost", 0) == 0) &&
                   (s.size() == 9 || s[9] == L':' || s[9] == L'/');
    return !hasSpace && (hasDot || isLocal);
}

inline BrowserTab* FindTabById(AppState& s, uint64_t id) {
    for (auto& t : s.tabs) {
        if (t.id == id) return &t;
    }
    return nullptr;
}

inline int FindTabIndexById(const AppState& s, uint64_t id) {
    for (int i = 0; i < int(s.tabs.size()); ++i) {
        if (s.tabs[i].id == id) return i;
    }
    return -1;
}

inline RectF GetCardRect(const AppState& s) {
    float w = s.gfx.WidthDip();
    float h = s.gfx.HeightDip();
    float cardX = s.sidebarW;
    float cardY = kTopbarH;
    float cardW = std::max(140.0f, w - cardX - kOuterMargin);
    float cardH = std::max(140.0f, h - cardY - kOuterMargin);
    return {cardX, cardY, cardW, cardH};
}

inline uint32_t LerpColor(uint32_t c0, uint32_t c1, float t) {
    auto ch = [&](int shift) {
        float a = float((c0 >> shift) & 0xFF);
        float b = float((c1 >> shift) & 0xFF);
        return uint8_t(std::roundf(a + (b - a) * t));
    };
    return RGBA(ch(0), ch(8), ch(16), ch(24));
}
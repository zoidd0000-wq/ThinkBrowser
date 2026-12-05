#include "window.h"
#include <chrono>
#include "net.h"
#include "tabs.h"
#include "ui.h"
#include <windowsx.h>
#include <cstring>

namespace {

HRGN CreateSquircleRgn(int w, int h, float radiusPx, float power) {
    if (w <= 0 || h <= 0) return nullptr;
    float r = std::min(radiusPx, std::min(float(w), float(h)) * 0.5f);
    if (r <= 1.0f) return CreateRectRgn(0, 0, w, h);

    constexpr int kSegs = 24;
    POINT pts[(kSegs + 1) * 4];
    int idx = 0;
    float expP = 2.0f / power;
    constexpr float kHalfPi = 1.5707963268f;

    for (int i = 0; i <= kSegs; ++i) {
        float t = kHalfPi * (float(i) / kSegs);
        float cx = std::pow(std::cosf(t), expP);
        float sy = std::pow(std::sinf(t), expP);
        pts[idx++] = {LONG(std::roundf(r * (1.0f - cx))), LONG(std::roundf(r * (1.0f - sy)))};
    }
    for (int i = 0; i <= kSegs; ++i) {
        float t = kHalfPi * (float(i) / kSegs);
        float sx = std::pow(std::sinf(t), expP);
        float cy = std::pow(std::cosf(t), expP);
        pts[idx++] = {LONG(std::roundf((w - r) + r * sx)), LONG(std::roundf(r * (1.0f - cy)))};
    }
    for (int i = 0; i <= kSegs; ++i) {
        float t = kHalfPi * (float(i) / kSegs);
        float cx = std::pow(std::cosf(t), expP);
        float sy = std::pow(std::sinf(t), expP);
        pts[idx++] = {LONG(std::roundf((w - r) + r * cx)), LONG(std::roundf((h - r) + r * sy))};
    }
    for (int i = 0; i <= kSegs; ++i) {
        float t = kHalfPi * (float(i) / kSegs);
        float sx = std::pow(std::sinf(t), expP);
        float cy = std::pow(std::cosf(t), expP);
        pts[idx++] = {LONG(std::roundf(r * (1.0f - sx))), LONG(std::roundf((h - r) + r * cy))};
    }
    return CreatePolygonRgn(pts, idx, WINDING);
}

struct RgnEnumCtx {
    HWND parent;
    float radiusPx;
};

BOOL CALLBACK ApplyChildRgnProc(HWND child, LPARAM lp) {
    auto* ctx = reinterpret_cast<RgnEnumCtx*>(lp);
    if (GetParent(child) == ctx->parent && IsWindowVisible(child)) {
        bool isCorner = false;
        wchar_t cls[32] = {};
        if (GetClassNameW(child, cls, 32) > 0 && std::wcscmp(cls, L"ThinkCornerMask") == 0) {
            isCorner = true;
        }
        if (!isCorner) {
            RECT rc = {};
            GetClientRect(child, &rc);
            int w = rc.right - rc.left;
            int h = rc.bottom - rc.top;
            if (w > 0 && h > 0) {
                HRGN rgn = CreateSquircleRgn(w, h, ctx->radiusPx, 4.2f);
                if (rgn && !SetWindowRgn(child, rgn, TRUE)) {
                    DeleteObject(rgn);
                }
            }
        }
    }
    return TRUE;
}

}

float GetWindowDpiScale(HWND hwnd) {
    using PFN_GetDpiForWindow = UINT(WINAPI*)(HWND);
    static auto fn = LoadProc<PFN_GetDpiForWindow>(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (fn) {
        UINT dpi = fn(hwnd);
        if (dpi > 0) return dpi / 96.0f;
    }
    HDC hdc = GetDC(hwnd);
    int dpi = GetDeviceCaps(hdc, LOGPIXELSX);
    ReleaseDC(hwnd, hdc);
    return dpi > 0 ? dpi / 96.0f : 1.0f;
}

void EnableDpiAwareness() {
    using PFN_SetProcessDpiAwarenessContext = BOOL(WINAPI*)(HANDLE);
    auto fn = LoadProc<PFN_SetProcessDpiAwarenessContext>(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext");
    if (fn) {
        if (!fn(HANDLE(-4))) fn(HANDLE(-3));
    }
}

void ApplyDwmDarkFrame(HWND hwnd, bool active) {
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (!dwm) return;
    using PFN_DwmSetWindowAttribute = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    using PFN_DwmExtendFrameIntoClientArea = HRESULT(WINAPI*)(HWND, const void*);
    auto setAttr = LoadProc<PFN_DwmSetWindowAttribute>(dwm, "DwmSetWindowAttribute");
    auto extend = LoadProc<PFN_DwmExtendFrameIntoClientArea>(dwm, "DwmExtendFrameIntoClientArea");
    if (setAttr) {
        BOOL dark = TRUE;
        setAttr(hwnd, 20, &dark, sizeof(dark));
        DWORD corner = 1;
        setAttr(hwnd, 33, &corner, sizeof(corner));
        DWORD borderCol = active ? 0x00302D2D : 0x00222020;
        setAttr(hwnd, 34, &borderCol, sizeof(borderCol));
    }
    if (extend) {
        struct Margins { int l, r, t, b; } m = {0, 0, 0, 1};
        extend(hwnd, &m);
    }
}

std::wstring GetAppDataDir() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    std::wstring base;
    if (n > 0 && n < MAX_PATH) {
        base = buf;
    } else {
        GetTempPathW(MAX_PATH, buf);
        base = buf;
    }
    if (!base.empty() && base.back() != L'\\') base.push_back(L'\\');
    std::wstring dir = base + L"ThinkBrowser";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

void ApplyRoundedWebViewRegion(HWND parent, float dpiScale) {
    RgnEnumCtx ctx{parent, 12.4f * dpiScale * 1.24f};
    EnumChildWindows(parent, ApplyChildRgnProc, reinterpret_cast<LPARAM>(&ctx));
}

void RebuildCornerBitmaps(AppState& s) {
    float rPx = 13.0f * s.dpiScale * 1.24f;
    float bw = std::max(1.0f, std::roundf(1.0f * s.dpiScale));
    int sz = std::max(8, int(std::ceilf(rPx)) + 2);
    s.cornerSizePx = sz;

    auto srgbToLin = [](float c) {
        return (c <= 0.04045f) ? (c / 12.92f) : std::pow((c + 0.055f) / 1.055f, 2.4f);
    };
    auto linToSrgb = [](float c) {
        return (c <= 0.0031308f) ? (c * 12.92f) : (1.055f * std::pow(std::max(c, 0.0f), 1.0f / 2.4f) - 0.055f);
    };
    float linBg = srgbToLin(0x11 / 255.0f);
    float linBorder = srgbToLin(0x24 / 255.0f);

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sz;
    bmi.bmiHeader.biHeight = -sz;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    constexpr float kPower = 4.2f;
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    SIZE wndSz = {sz, sz};
    POINT ptSrc = {0, 0};

    for (int c = 0; c < 4; ++c) {
        if (!s.cornerHwnds[c]) continue;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp && bits) {
            auto* px = static_cast<uint32_t*>(bits);
            for (int y = 0; y < sz; ++y) {
                for (int x = 0; x < sz; ++x) {
                    float dx = (c == 1 || c == 3) ? (float(sz - 1 - x) + 0.5f) : (float(x) + 0.5f);
                    float dy = (c == 2 || c == 3) ? (float(sz - 1 - y) + 0.5f) : (float(y) + 0.5f);
                    float qx = rPx - dx;
                    float qy = rPx - dy;
                    float dist = 0.0f;
                    if (qx > 0.0f && qy > 0.0f) {
                        float m = std::max(qx, qy);
                        float ux = qx / m;
                        float uy = qy / m;
                        float dp = m * std::pow(std::pow(ux, kPower) + std::pow(uy, kPower), 1.0f / kPower);
                        float gx = std::pow(std::max(qx / std::max(dp, 1e-6f), 0.0f), kPower - 1.0f);
                        float gy = std::pow(std::max(qy / std::max(dp, 1e-6f), 0.0f), kPower - 1.0f);
                        dist = (dp - rPx) / std::max(std::sqrtf(gx * gx + gy * gy), 1e-5f);
                    } else {
                        dist = std::max(qx, qy) - rPx;
                    }

                    float outerMask = std::clamp(0.5f - dist, 0.0f, 1.0f);
                    float innerMask = std::clamp(0.5f - (dist + bw), 0.0f, 1.0f);
                    float a = 1.0f - innerMask;
                    float linCol = linBg + (linBorder - linBg) * outerMask;
                    float srgb = linToSrgb(linCol);
                    uint8_t ab = uint8_t(std::roundf(a * 255.0f));
                    uint8_t cb = uint8_t(std::roundf(srgb * a * 255.0f));
                    px[y * sz + x] = (uint32_t(ab) << 24) | (uint32_t(cb) << 16) | (uint32_t(cb) << 8) | uint32_t(cb);
                }
            }
            HGDIOBJ old = SelectObject(memDC, bmp);
            UpdateLayeredWindow(s.cornerHwnds[c], screenDC, nullptr, &wndSz, memDC, &ptSrc, 0, &blend, ULW_ALPHA);
            SelectObject(memDC, old);
            DeleteObject(bmp);
        }
    }

    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);
}

void InitCornerOverlays(AppState& s, HINSTANCE hInst) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = hInst;
    wc.lpszClassName = L"ThinkCornerMask";
    RegisterClassExW(&wc);

    for (int i = 0; i < 4; ++i) {
        s.cornerHwnds[i] = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
            L"ThinkCornerMask", L"",
            WS_CHILD,
            0, 0, 16, 16,
            s.hwnd, nullptr, hInst, nullptr);
    }
    RebuildCornerBitmaps(s);
}

void UpdateCornerOverlays(AppState& s, bool show, int cx0, int cy0, int cx1, int cy1) {
    int sz = s.cornerSizePx;
    if (!show || sz <= 0) {
        for (int i = 0; i < 4; ++i) {
            if (s.cornerHwnds[i]) ShowWindow(s.cornerHwnds[i], SW_HIDE);
        }
        return;
    }
    int xs[4] = {cx0, cx1 - sz, cx0, cx1 - sz};
    int ys[4] = {cy0, cy0, cy1 - sz, cy1 - sz};
    for (int i = 0; i < 4; ++i) {
        if (s.cornerHwnds[i]) {
            SetWindowPos(s.cornerHwnds[i], HWND_TOP, xs[i], ys[i], sz, sz,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* s = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_NCCREATE: {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    case WM_NCCALCSIZE: {
        if (wParam == TRUE) {
            if (IsZoomed(hwnd)) {
                auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
                int fx = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                int fy = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                p->rgrc[0].left += fx;
                p->rgrc[0].right -= fx;
                p->rgrc[0].top += fy;
                p->rgrc[0].bottom -= fy;
            }
            return 0;
        }
        break;
    }
    case WM_GETMINMAXINFO: {
        if (s) {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            mmi->ptMinTrackSize.x = int(std::roundf(kMinWinW * s->dpiScale));
            mmi->ptMinTrackSize.y = int(std::roundf(kMinWinH * s->dpiScale));
        }
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        if (s) s->needsRedraw = true;
        return 0;
    }
    case WM_APP_FAVICON: {
        auto* res = reinterpret_cast<FaviconResult*>(lParam);
        if (res) {
            if (s && s->running && !res->rgba.empty() && res->w > 0 && res->h > 0) {
                auto& entry = s->faviconCache[res->cacheKey];
                if (entry.id == 0) entry.id = s->nextFaviconId++;
                entry.w = res->w;
                entry.h = res->h;
                entry.rgba = std::move(res->rgba);
                for (auto& t : s->tabs) {
                    if (t.faviconKey == res->cacheKey) {
                        t.faviconId = entry.id;
                        t.faviconW = entry.w;
                        t.faviconH = entry.h;
                        t.faviconRgba = entry.rgba;
                    }
                }
                s->needsRedraw = true;
            }
            delete res;
        }
        return 0;
    }
    case WM_APP_SUGGESTIONS: {
        auto* res = reinterpret_cast<SuggestionResult*>(lParam);
        if (res) {
            if (s && s->running) {
                if (s->suggestCache.size() > 256) s->suggestCache.clear();
                s->suggestCache[res->query] = res->items;
                const auto& cur = s->tabs[s->activeTab];
                if (res->gen == s->suggestGen &&
                    (!cur.loaded || s->quickSearchOpen) &&
                    s->addressFocused &&
                    TrimWhitespace(s->typedQuery) == res->query) {
                    s->suggestions = std::move(res->items);
                    s->selectedSuggestion = -1;
                    s->needsRedraw = true;
                }
            }
            delete res;
        }
        return 0;
    }
    case WM_ACTIVATE:
        if (s) {
            s->active = (LOWORD(wParam) != WA_INACTIVE);
            ApplyDwmDarkFrame(hwnd, s->active);
            s->needsRedraw = true;
        }
        return 0;
    case WM_MOVE:
        if (s) NotifyWebViewsMoved(*s);
        return 0;
    case WM_SETCURSOR: {
        if (s && LOWORD(lParam) == HTCLIENT) {
            if (s->draggingSplitter || IsOnSplitter(*s, s->mouseX, s->mouseY)) {
                SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
                return TRUE;
            }
            const auto& cur = s->tabs[s->activeTab];
            if (!cur.loaded || s->quickSearchOpen) {
                for (const auto& rr : s->suggestionRects) {
                    if (rr.Contains(s->mouseX, s->mouseY)) {
                        SetCursor(LoadCursorW(nullptr, IDC_HAND));
                        return TRUE;
                    }
                }
                if (s->urlBox.Contains(s->mouseX, s->mouseY) || s->draggingText) {
                    SetCursor(LoadCursorW(nullptr, IDC_IBEAM));
                    return TRUE;
                }
            }
            SetCursor(LoadCursorW(nullptr, IDC_ARROW));
            return TRUE;
        }
        break;
    }
    case WM_NCHITTEST: {
        if (!s) break;
        POINT pt = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd, &pt);
        RECT rc;
        GetClientRect(hwnd, &rc);

        if (!IsZoomed(hwnd)) {
            int b = int(std::roundf(6.0f * s->dpiScale));
            bool l = pt.x < b;
            bool r = pt.x >= rc.right - b;
            bool t = pt.y < b;
            bool bt = pt.y >= rc.bottom - b;
            if (t && l) return HTTOPLEFT;
            if (t && r) return HTTOPRIGHT;
            if (bt && l) return HTBOTTOMLEFT;
            if (bt && r) return HTBOTTOMRIGHT;
            if (l) return HTLEFT;
            if (r) return HTRIGHT;
            if (t) return HTTOP;
            if (bt) return HTBOTTOM;
        }

        int topH = int(std::roundf(kTopbarH * s->dpiScale));
        if (pt.y >= 0 && pt.y < topH) {
            int btnW = int(std::roundf(kCaptionBtnW * s->dpiScale));
            if (pt.x >= rc.right - btnW) return HTCLOSE;
            if (pt.x >= rc.right - btnW * 2) return HTMAXBUTTON;
            if (pt.x >= rc.right - btnW * 3) return HTMINBUTTON;

            float mx = pt.x / s->dpiScale;
            float my = pt.y / s->dpiScale;
            if (s->btnSidebar.Contains(mx, my) || s->btnBack.Contains(mx, my) ||
                s->btnForward.Contains(mx, my) || s->btnReload.Contains(mx, my)) {
                return HTCLIENT;
            }
            return HTCAPTION;
        }
        return HTCLIENT;
    }
    case WM_NCMOUSEMOVE: {
        if (!s) break;
        LRESULT hit = LRESULT(wParam);
        LRESULT next = (hit == HTMINBUTTON || hit == HTMAXBUTTON || hit == HTCLOSE) ? hit : 0;
        if (s->hoverCaption != next) {
            s->hoverCaption = next;
            s->needsRedraw = true;
        }
        if (next) {
            TRACKMOUSEEVENT tme = {sizeof(tme), TME_NONCLIENT | TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
        }
        return 0;
    }
    case WM_NCMOUSELEAVE:
        if (s) {
            s->hoverCaption = 0;
            s->pressedCaption = 0;
            s->needsRedraw = true;
        }
        return 0;
    case WM_MOUSELEAVE:
        if (s && !s->draggingSplitter && !s->draggingScrollbar && !s->drag.active && !s->draggingText) {
            s->mouseX = -1000.0f;
            s->mouseY = -1000.0f;
            s->needsRedraw = true;
        }
        return 0;
    case WM_NCLBUTTONDOWN:
        if (s && (wParam == HTMINBUTTON || wParam == HTMAXBUTTON || wParam == HTCLOSE)) {
            s->pressedCaption = LRESULT(wParam);
            s->needsRedraw = true;
            return 0;
        }
        break;
    case WM_NCLBUTTONUP:
        if (s && s->pressedCaption != 0) {
            LRESULT target = s->pressedCaption;
            s->pressedCaption = 0;
            s->needsRedraw = true;
            if (LRESULT(wParam) == target) {
                if (target == HTMINBUTTON) PostMessageW(hwnd, WM_SYSCOMMAND, SC_MINIMIZE, 0);
                else if (target == HTMAXBUTTON) PostMessageW(hwnd, WM_SYSCOMMAND, IsZoomed(hwnd) ? SC_RESTORE : SC_MAXIMIZE, 0);
                else if (target == HTCLOSE) PostMessageW(hwnd, WM_SYSCOMMAND, SC_CLOSE, 0);
            }
            return 0;
        }
        break;
    case WM_SYSCHAR:
        if (s && s->suppressNextSysChar) {
            s->suppressNextSysChar = false;
            return 0;
        }
        if (wParam == VK_SPACE) return 0;
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0) == SC_KEYMENU && lParam == VK_SPACE) return 0;
        break;
    case WM_TIMER:
        if (s && wParam == kQuickSearchBlinkTimer && s->quickSearchOpen && s->addressFocused) {
            bool prevOn = std::fmod(s->caretBlinkTime, 1.06) < 0.53;
            s->caretBlinkTime += 0.05;
            bool curOn = std::fmod(s->caretBlinkTime, 1.06) < 0.53;
            if (curOn != prevOn) s->needsRedraw = true;
            return 0;
        }
        break;
    case WM_MOUSEWHEEL:
        if (s && s->sidebarOpen && s->mouseX < s->sidebarW && s->mouseY >= kTopbarH) {
            short delta = GET_WHEEL_DELTA_WPARAM(wParam);
            s->sidebarScrollTarget -= (delta / 120.0f) * 64.0f;
            s->scrollIdle = 0.0f;
            ClampSidebarScroll(*s);
            s->scrollAnimActive = true;
            s->needsRedraw = true;
        }
        return 0;
    case WM_MOUSEMOVE:
        if (s) {
            s->hoverCaption = 0;
            {
                float nx = GET_X_LPARAM(lParam) / s->dpiScale;
                float ny = GET_Y_LPARAM(lParam) / s->dpiScale;
                double nowT = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                double gap = nowT - s->clearLastMoveT;
                if (s->mouseX > -500.0f && gap > 0.0005) {
                    float dist = std::hypot(nx - s->mouseX, ny - s->mouseY);
                    float inst = float(dist / gap);
                    float k = 1.0f - std::exp(-float(std::min(gap, 0.1)) * 18.0f);
                    s->clearSpeed += (inst - s->clearSpeed) * k;
                }
                s->clearLastMoveT = nowT;
            }
            s->mouseX = GET_X_LPARAM(lParam) / s->dpiScale;
            s->mouseY = GET_Y_LPARAM(lParam) / s->dpiScale;
            s->needsRedraw = true;
            if (!s->draggingSplitter && !s->draggingScrollbar && !s->drag.active && !s->draggingText) {
                TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
            }
            if (s->draggingScrollbar) {
                SetScrollFromThumbY(*s, s->mouseY - s->scrollbarGrabOff);
                s->scrollAnimActive = true;
            }
            if (s->draggingSplitter) {
                float maxW = MaxSidebarW(s->gfx.WidthDip());
                float newW = std::clamp(s->mouseX - s->splitterGrabOffset, kMinSidebarW, maxW);
                s->sidebarExpandedW = newW;
                s->sidebarW = newW;
                UpdateActiveWebViewBounds(*s);
            } else if (s->drag.candidate && !s->drag.active) {
                if (std::hypot(s->mouseX - s->drag.startX, s->mouseY - s->drag.startY) > 5.0f) {
                    int idx = FindTabIndexById(*s, s->drag.tabId);
                    if (idx >= 0) {
                        s->drag.active = true;
                        s->drag.dropping = false;
                        s->drag.inDock = s->tabs[idx].isTopApp;
                        s->drag.morph = s->tabs[idx].isTopApp ? 1.0f : 0.0f;
                        s->drag.vmorph = 0.0f;
                        s->drag.lift = 0.0f;
                        s->drag.vlift = 0.0f;
                        s->drag.vx = s->drag.vy = s->drag.vw = 0.0f;
                        s->drag.floatX = s->tabRects[idx].x;
                        s->drag.floatY = s->tabRects[idx].y;
                        s->drag.floatW = s->tabRects[idx].w;
                        UpdateDragTarget(*s);
                        s->tabAnimActive = true;
                    } else {
                        s->drag.candidate = false;
                    }
                }
            } else if (s->drag.active) {
                UpdateDragTarget(*s);
                s->tabAnimActive = true;
            } else if (s->draggingText && s->addressFocused) {
                s->caretPos = HitTestAddressCaret(*s, s->mouseX, 15.0f);
                s->caretBlinkTime = 0.0;
            }
        }
        return 0;
    case WM_MBUTTONDOWN:
        if (s) {
            s->mouseX = GET_X_LPARAM(lParam) / s->dpiScale;
            s->mouseY = GET_Y_LPARAM(lParam) / s->dpiScale;
            if (s->mouseX < s->sidebarW && s->mouseY >= kTopbarH && s->mouseY <= s->gfx.HeightDip() - kSidebarBottomPad) {
                for (int i = 0; i < int(s->tabRects.size()); ++i) {
                    if (s->tabRects[i].Contains(s->mouseX, s->mouseY)) {
                        CloseTab(*s, i);
                        return 0;
                    }
                }
            }
        }
        return 0;
    case WM_LBUTTONDBLCLK:
        if (s) {
            s->mouseX = GET_X_LPARAM(lParam) / s->dpiScale;
            s->mouseY = GET_Y_LPARAM(lParam) / s->dpiScale;
            s->needsRedraw = true;
            if (IsOnSplitter(*s, s->mouseX, s->mouseY)) {
                s->sidebarExpandedW = std::clamp(kDefaultSidebarW, kMinSidebarW, MaxSidebarW(s->gfx.WidthDip()));
                s->sidebarW = s->sidebarExpandedW;
                UpdateActiveWebViewBounds(*s);
                return 0;
            }
            const auto& cur = s->tabs[s->activeTab];
            if ((!cur.loaded || s->quickSearchOpen) && s->urlBox.Contains(s->mouseX, s->mouseY)) {
                s->addressFocused = true;
                s->selAnchor = 0;
                s->caretPos = s->addressInput.size();
                s->caretBlinkTime = 0.0;
            }
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (s) {
            s->mouseX = GET_X_LPARAM(lParam) / s->dpiScale;
            s->mouseY = GET_Y_LPARAM(lParam) / s->dpiScale;
            s->needsRedraw = true;

            if (IsOnSplitter(*s, s->mouseX, s->mouseY)) {
                s->draggingSplitter = true;
                s->splitterGrabOffset = s->mouseX - s->sidebarW;
                SetCapture(hwnd);
                return 0;
            }

            if (s->scrollbarAlpha > 0.3f && s->scrollTrack.h > 0.0f &&
                s->scrollTrack.Contains(s->mouseX, s->mouseY)) {
                if (!s->scrollThumb.Contains(s->mouseX, s->mouseY)) {
                    SetScrollFromThumbY(*s, s->mouseY - s->scrollThumb.h * 0.5f);
                    s->scrollbarGrabOff = s->scrollThumb.h * 0.5f;
                } else {
                    s->scrollbarGrabOff = s->mouseY - s->scrollThumb.y;
                }
                s->draggingScrollbar = true;
                s->scrollIdle = 0.0f;
                s->scrollAnimActive = true;
                SetCapture(hwnd);
                return 0;
            }

            if (s->btnSidebar.Contains(s->mouseX, s->mouseY)) {
                ToggleSidebar(*s);
                return 0;
            }
            if (s->btnBack.Contains(s->mouseX, s->mouseY)) {
                GoBack(*s);
                return 0;
            }
            if (s->btnForward.Contains(s->mouseX, s->mouseY)) {
                GoForward(*s);
                return 0;
            }
            if (s->btnReload.Contains(s->mouseX, s->mouseY)) {
                ReloadActiveTab(*s);
                return 0;
            }

            if (s->mouseX < s->sidebarW && s->mouseY >= kTopbarH && s->mouseY <= s->gfx.HeightDip() - kSidebarBottomPad) {
                for (int i = 0; i < int(s->tabRects.size()); ++i) {
                    if (!s->tabs[i].isTopApp && s->mouseY < s->listClipTop) continue;
                    if (!s->tabs[i].isTopApp && s->tabCloseRects[i].Contains(s->mouseX, s->mouseY)) {
                        CloseTab(*s, i);
                        return 0;
                    }
                    if (s->tabRects[i].Contains(s->mouseX, s->mouseY)) {
                        s->drag = TabDragState{};
                        s->drag.candidate = true;
                        s->drag.tabId = s->tabs[i].id;
                        s->drag.startedAsTop = s->tabs[i].isTopApp;
                        s->drag.startX = s->mouseX;
                        s->drag.startY = s->mouseY;
                        s->drag.grabOffX = s->mouseX - s->tabRects[i].x;
                        s->drag.grabOffY = s->mouseY - s->tabRects[i].y;
                        SwitchTab(*s, i);
                        SetCapture(hwnd);
                        return 0;
                    }
                }
                if (!s->clearing && s->btnClear.Contains(s->mouseX, s->mouseY)) {
                    s->clearing = true;
                    s->clearT = 0.0f;
                    s->clearHoverTarget = true;
                    s->clearAnimActive = true;
                    return 0;
                }
                if (s->btnNewTab.Contains(s->mouseX, s->mouseY)) {
                    CreateNewTab(*s);
                    return 0;
                }
            }

            const auto& cur = s->tabs[s->activeTab];
            if (!cur.loaded || s->quickSearchOpen) {
                for (int i = 0; i < int(s->suggestionRects.size()) && i < int(s->suggestions.size()); ++i) {
                    if (s->suggestionRects[i].Contains(s->mouseX, s->mouseY)) {
                        if (s->quickSearchOpen) SubmitQuickSearch(*s, s->suggestions[i].text);
                        else NavigateCurrentTab(*s, s->suggestions[i].text);
                        return 0;
                    }
                }
                if (s->urlBox.Contains(s->mouseX, s->mouseY)) {
                    s->addressFocused = true;
                    s->caretBlinkTime = 0.0;
                    size_t pos = HitTestAddressCaret(*s, s->mouseX, 15.0f);
                    if ((GetKeyState(VK_SHIFT) & 0x8000) != 0) {
                        s->caretPos = pos;
                    } else {
                        s->caretPos = pos;
                        s->selAnchor = pos;
                    }
                    s->draggingText = true;
                    SetCapture(hwnd);
                    return 0;
                }
                if (s->quickSearchOpen) {
                    CloseQuickSearch(*s, true);
                    return 0;
                }
            }
            s->addressFocused = false;
            s->selAnchor = s->caretPos;
        }
        return 0;
    case WM_LBUTTONUP:
        if (s) {
            if (s->draggingSplitter) {
                s->draggingSplitter = false;
                ReleaseCapture();
            }
            if (s->draggingScrollbar) {
                s->draggingScrollbar = false;
                s->scrollIdle = 0.0f;
                s->scrollAnimActive = true;
                ReleaseCapture();
            }
            if (s->drag.candidate || s->drag.active) {
                if (s->drag.active) {
                    CommitTabDrop(*s);
                } else {
                    s->drag.candidate = false;
                }
                ReleaseCapture();
            }
            if (s->draggingText) {
                s->draggingText = false;
                ReleaseCapture();
            }
            s->needsRedraw = true;
        }
        return 0;
    case WM_CAPTURECHANGED:
        if (s) {
            s->draggingSplitter = false;
            s->draggingScrollbar = false;
            s->draggingText = false;
            if (s->drag.active) CommitTabDrop(*s);
            else s->drag.candidate = false;
            s->needsRedraw = true;
        }
        return 0;
    case WM_SYSKEYDOWN:
    case WM_KEYDOWN: {
        if (!s) break;
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
        bool isSys = (msg == WM_SYSKEYDOWN);
        bool isRepeat = (lParam & (1 << 30)) != 0;
        UINT key = UINT(wParam);

        if (!isRepeat && s->keybindNewTab.Matches(key, ctrl, shift, alt)) {
            CreateNewTab(*s);
            if (isSys) s->suppressNextSysChar = true;
            return 0;
        }
        if (!isRepeat && s->keybindQuickSearch.Matches(key, ctrl, shift, alt)) {
            ToggleQuickSearch(*s);
            if (isSys) s->suppressNextSysChar = true;
            return 0;
        }
        if (isSys) {
            if (key == VK_SPACE) return 0;
            break;
        }

        if (ctrl && wParam == 'W') {
            CloseTab(*s, s->activeTab);
            return 0;
        }
        if (ctrl && (wParam == 'B' || wParam == VK_OEM_5)) {
            ToggleSidebar(*s);
            return 0;
        }
        if (ctrl && wParam == 'R') {
            ReloadActiveTab(*s);
            return 0;
        }
        if (wParam == VK_F5) {
            ReloadActiveTab(*s);
            return 0;
        }
        if (alt && wParam == VK_LEFT) {
            GoBack(*s);
            return 0;
        }
        if (alt && wParam == VK_RIGHT) {
            GoForward(*s);
            return 0;
        }
        const auto& cur = s->tabs[s->activeTab];
        if (ctrl && (wParam == 'L' || wParam == 'K') && (!cur.loaded || s->quickSearchOpen)) {
            s->addressFocused = true;
            s->selAnchor = 0;
            s->caretPos = s->addressInput.size();
            s->caretBlinkTime = 0.0;
            s->needsRedraw = true;
            return 0;
        }
        if ((!cur.loaded || s->quickSearchOpen) && s->addressFocused) {
            s->caretBlinkTime = 0.0;
            s->needsRedraw = true;
            int visibleCount = int(s->suggestionRects.size());
            if (wParam == VK_DOWN && visibleCount > 0) {
                if (s->selectedSuggestion < 0) s->typedQuery = s->addressInput;
                s->selectedSuggestion = (s->selectedSuggestion + 1 >= visibleCount) ? -1 : (s->selectedSuggestion + 1);
                s->addressInput = (s->selectedSuggestion >= 0) ? s->suggestions[s->selectedSuggestion].text : s->typedQuery;
                s->caretPos = s->addressInput.size();
                s->selAnchor = s->caretPos;
            } else if (wParam == VK_UP && visibleCount > 0) {
                if (s->selectedSuggestion < 0) s->typedQuery = s->addressInput;
                s->selectedSuggestion = (s->selectedSuggestion <= -1) ? (visibleCount - 1) : (s->selectedSuggestion - 1);
                s->addressInput = (s->selectedSuggestion >= 0) ? s->suggestions[s->selectedSuggestion].text : s->typedQuery;
                s->caretPos = s->addressInput.size();
                s->selAnchor = s->caretPos;
            } else if (wParam == VK_TAB && visibleCount > 0) {
                int pick = (s->selectedSuggestion >= 0) ? s->selectedSuggestion : 0;
                s->addressInput = s->suggestions[pick].text;
                s->caretPos = s->addressInput.size();
                s->selAnchor = s->caretPos;
                UpdateSearchSuggestions(*s);
            } else if (wParam == VK_ESCAPE) {
                if (s->selectedSuggestion >= 0) {
                    s->selectedSuggestion = -1;
                    s->addressInput = s->typedQuery;
                    s->caretPos = s->addressInput.size();
                    s->selAnchor = s->caretPos;
                } else if (s->quickSearchOpen) {
                    CloseQuickSearch(*s, true);
                } else if (HasSelection(*s)) {
                    s->selAnchor = s->caretPos;
                } else if (!s->suggestions.empty()) {
                    s->suggestions.clear();
                    s->suggestionRects.clear();
                } else {
                    s->addressFocused = false;
                }
            } else if (ctrl && wParam == 'A') {
                s->selAnchor = 0;
                s->caretPos = s->addressInput.size();
            } else if (ctrl && wParam == 'C') {
                CopySelectionToClipboard(*s);
            } else if (ctrl && wParam == 'X') {
                CopySelectionToClipboard(*s);
                DeleteSelection(*s);
                UpdateSearchSuggestions(*s);
            } else if (ctrl && wParam == 'V') {
                if (OpenClipboard(hwnd)) {
                    HANDLE hData = GetClipboardData(CF_UNICODETEXT);
                    if (hData) {
                        const wchar_t* clipTxt = static_cast<const wchar_t*>(GlobalLock(hData));
                        if (clipTxt) {
                            std::wstring ins(clipTxt);
                            ins.erase(std::remove_if(ins.begin(), ins.end(), [](wchar_t c) { return c == L'\r' || c == L'\n'; }), ins.end());
                            DeleteSelection(*s);
                            s->addressInput.insert(s->caretPos, ins);
                            s->caretPos += ins.size();
                            s->selAnchor = s->caretPos;
                            GlobalUnlock(hData);
                        }
                    }
                    CloseClipboard();
                    UpdateSearchSuggestions(*s);
                }
            } else if (wParam == VK_LEFT) {
                if (!shift && HasSelection(*s)) {
                    s->caretPos = std::min(s->caretPos, s->selAnchor);
                    s->selAnchor = s->caretPos;
                } else {
                    s->caretPos = ctrl ? PrevWordBoundary(s->addressInput, s->caretPos)
                                       : (s->caretPos > 0 ? s->caretPos - 1 : 0);
                    if (!shift) s->selAnchor = s->caretPos;
                }
            } else if (wParam == VK_RIGHT) {
                if (!shift && HasSelection(*s)) {
                    s->caretPos = std::max(s->caretPos, s->selAnchor);
                    s->selAnchor = s->caretPos;
                } else {
                    s->caretPos = ctrl ? NextWordBoundary(s->addressInput, s->caretPos)
                                       : (s->caretPos < s->addressInput.size() ? s->caretPos + 1 : s->addressInput.size());
                    if (!shift) s->selAnchor = s->caretPos;
                }
            } else if (wParam == VK_HOME) {
                s->caretPos = 0;
                if (!shift) s->selAnchor = 0;
            } else if (wParam == VK_END) {
                s->caretPos = s->addressInput.size();
                if (!shift) s->selAnchor = s->caretPos;
            } else if (wParam == VK_DELETE) {
                if (HasSelection(*s)) {
                    DeleteSelection(*s);
                } else if (s->caretPos < s->addressInput.size()) {
                    size_t end = ctrl ? NextWordBoundary(s->addressInput, s->caretPos) : s->caretPos + 1;
                    s->addressInput.erase(s->caretPos, end - s->caretPos);
                    s->selAnchor = s->caretPos;
                }
                UpdateSearchSuggestions(*s);
            } else if (wParam == VK_BACK && ctrl) {
                if (HasSelection(*s)) {
                    DeleteSelection(*s);
                } else if (s->caretPos > 0) {
                    size_t start = PrevWordBoundary(s->addressInput, s->caretPos);
                    s->addressInput.erase(start, s->caretPos - start);
                    s->caretPos = start;
                    s->selAnchor = start;
                }
                UpdateSearchSuggestions(*s);
            }
        }
        return 0;
    }
    case WM_CHAR: {
        if (!s) break;
        const auto& cur = s->tabs[s->activeTab];
        if ((cur.loaded && !s->quickSearchOpen) || !s->addressFocused) break;
        if ((GetKeyState(VK_CONTROL) & 0x8000) != 0) return 0;
        wchar_t ch = wchar_t(wParam);
        s->caretBlinkTime = 0.0;
        s->needsRedraw = true;
        if (ch == L'\r') {
            std::wstring q = (s->selectedSuggestion >= 0 && s->selectedSuggestion < int(s->suggestions.size()))
                ? s->suggestions[s->selectedSuggestion].text
                : s->addressInput;
            if (s->quickSearchOpen) SubmitQuickSearch(*s, q);
            else NavigateCurrentTab(*s, q);
        } else if (ch == L'\t') {
            return 0;
        } else if (ch == L'\b') {
            if (HasSelection(*s)) {
                DeleteSelection(*s);
            } else if (s->caretPos > 0 && !s->addressInput.empty()) {
                s->addressInput.erase(s->caretPos - 1, 1);
                --s->caretPos;
                s->selAnchor = s->caretPos;
            }
            UpdateSearchSuggestions(*s);
        } else if (ch >= 32 && ch != 127) {
            DeleteSelection(*s);
            s->addressInput.insert(s->caretPos, 1, ch);
            ++s->caretPos;
            s->selAnchor = s->caretPos;
            UpdateSearchSuggestions(*s);
        }
        return 0;
    }
    case WM_DPICHANGED: {
        if (s) {
            UINT newDpi = HIWORD(wParam);
            s->dpiScale = newDpi > 0 ? newDpi / 96.0f : GetWindowDpiScale(hwnd);
            s->gfx.SetDpiScale(s->dpiScale);
            auto* prc = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd, nullptr, prc->left, prc->top,
                         prc->right - prc->left, prc->bottom - prc->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            RebuildCornerBitmaps(*s);
            UpdateActiveWebViewBounds(*s);
            s->needsRedraw = true;
        }
        return 0;
    }
    case WM_SIZE:
        if (s && s->gfx.IsReady()) {
            if (wParam != SIZE_MINIMIZED) {
                UINT cw = LOWORD(lParam);
                UINT ch = HIWORD(lParam);
                s->gfx.Resize(cw, ch);
                UpdateActiveWebViewBounds(*s);
                RenderUI(*s);
                s->needsRedraw = false;
            } else {
                UpdateActiveWebViewBounds(*s);
            }
        }
        return 0;
    case WM_DESTROY:
        if (s) {
            s->running = false;
            StopSuggestionEngine(*s);
            for (auto& t : s->tabs) ReleaseTabWebView(t);
            rel(s->wvEnv);
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}
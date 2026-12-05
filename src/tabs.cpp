#include "tabs.h"
#include "net.h"
#include "ui.h"
#include "window.h"
#include <cstring>

namespace {

constexpr const wchar_t* kForceH264Script = LR"(
(() => {
    if (window.__thinkH264) return;
    window.__thinkH264 = true;
    const blocked = /vp0?[89]|av01/i;
    const origCanPlay = HTMLMediaElement.prototype.canPlayType;
    HTMLMediaElement.prototype.canPlayType = function(type) {
        if (typeof type === 'string' && blocked.test(type)) return '';
        return origCanPlay.call(this, type);
    };
    const wrapMS = (MS) => {
        if (!MS || !MS.isTypeSupported) return;
        const orig = MS.isTypeSupported.bind(MS);
        MS.isTypeSupported = (type) => {
            if (typeof type === 'string' && blocked.test(type)) return false;
            return orig(type);
        };
    };
    wrapMS(window.MediaSource);
    wrapMS(window.ManagedMediaSource);
    if (navigator.mediaCapabilities && navigator.mediaCapabilities.decodingInfo) {
        const origDecode = navigator.mediaCapabilities.decodingInfo.bind(navigator.mediaCapabilities);
        navigator.mediaCapabilities.decodingInfo = (cfg) => {
            const ct = cfg && cfg.video && cfg.video.contentType;
            if (typeof ct === 'string' && blocked.test(ct)) {
                return Promise.resolve({ supported: false, smooth: false, powerEfficient: false });
            }
            return origDecode(cfg);
        };
    }
})();
)";

EnvFn LoadEmbeddedWebView2Loader(HMODULE* outMod) {
    HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(102), RT_RCDATA);
    if (!res) return nullptr;
    HGLOBAL hg = LoadResource(nullptr, res);
    if (!hg) return nullptr;
    DWORD size = SizeofResource(nullptr, res);
    const void* data = LockResource(hg);
    if (!data || size == 0) return nullptr;

    std::wstring dllPath = GetAppDataDir() + L"\\WebView2Loader.dll";
    bool needWrite = true;
    HANDLE rh = CreateFileW(dllPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (rh != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER fs = {};
        if (GetFileSizeEx(rh, &fs) && fs.QuadPart == LONGLONG(size)) {
            std::vector<uint8_t> existing(size);
            DWORD rd = 0;
            if (ReadFile(rh, existing.data(), size, &rd, nullptr) && rd == size) {
                needWrite = (std::memcmp(existing.data(), data, size) != 0);
            }
        }
        CloseHandle(rh);
    }

    if (needWrite) {
        HANDLE wh = CreateFileW(dllPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (wh != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(wh, data, size, &written, nullptr);
            CloseHandle(wh);
        }
    }

    HMODULE mod = LoadLibraryW(dllPath.c_str());
    if (!mod) return nullptr;
    if (outMod) *outMod = mod;
    return LoadProc<EnvFn>(mod, "CreateCoreWebView2EnvironmentWithOptions");
}

void SyncNavCapabilities(BrowserTab& tab) {
    if (!tab.webview) return;
    BOOL b = FALSE;
    BOOL f = FALSE;
    if (SUCCEEDED(tab.webview->get_CanGoBack(&b))) tab.canGoBack = (b != FALSE);
    if (SUCCEEDED(tab.webview->get_CanGoForward(&f))) tab.canGoForward = (f != FALSE);
}

void SuspendTab(AppState& s, uint64_t tabId) {
    BrowserTab* t = FindTabById(s, tabId);
    if (!t || !t->webview || t->isSuspended) return;
    auto* wv3 = qi<ICoreWebView2_3>(t->webview);
    if (!wv3) return;
    auto* handler = mk<ICoreWebView2TrySuspendCompletedHandler>(
        [&s, tabId](HRESULT hr, BOOL isSuccessful) -> HRESULT {
            if (!s.running) return S_OK;
            int idx = FindTabIndexById(s, tabId);
            if (idx < 0) return S_OK;
            if (SUCCEEDED(hr) && isSuccessful) {
                if (idx == s.activeTab) {
                    if (auto* w3 = qi<ICoreWebView2_3>(s.tabs[idx].webview)) {
                        w3->Resume();
                        w3->Release();
                    }
                    s.tabs[idx].isSuspended = false;
                } else {
                    s.tabs[idx].isSuspended = true;
                }
            }
            return S_OK;
        });
    wv3->TrySuspend(handler);
    handler->Release();
    wv3->Release();
}

void ResumeTab(BrowserTab& tab) {
    if (!tab.isSuspended || !tab.webview) return;
    if (auto* wv3 = qi<ICoreWebView2_3>(tab.webview)) {
        wv3->Resume();
        wv3->Release();
    }
    tab.isSuspended = false;
}

std::wstring NormalizeInputUrl(const std::wstring& raw) {
    std::wstring s = TrimWhitespace(raw);
    if (s.empty()) return {};
    if (s.find(L"://") != std::wstring::npos ||
        s.rfind(L"about:", 0) == 0 ||
        s.rfind(L"file:", 0) == 0) {
        return s;
    }

    bool hasSpace = (s.find(L' ') != std::wstring::npos);
    bool hasDot = (s.find(L'.') != std::wstring::npos);
    bool isLocal = (s.rfind(L"localhost", 0) == 0) &&
                   (s.size() == 9 || s[9] == L':' || s[9] == L'/');

    if (!hasSpace && (hasDot || isLocal)) {
        if (isLocal || s.rfind(L"127.0.0.1", 0) == 0) {
            return L"http://" + s;
        }
        return L"https://" + s;
    }

    std::wstring query;
    for (wchar_t c : s) {
        if (c == L' ') query += L'+';
        else if (c == L'&') query += L"%26";
        else if (c == L'#') query += L"%23";
        else if (c == L'+') query += L"%2B";
        else query += c;
    }
    return L"https://www.google.com/search?q=" + query;
}

std::wstring ExtractDisplayTitle(const std::wstring& raw) {
    std::wstring s = raw;
    size_t pos = s.find(L"://");
    if (pos != std::wstring::npos) s = s.substr(pos + 3);
    if (s.rfind(L"www.", 0) == 0) s = s.substr(4);
    size_t slash = s.find(L'/');
    if (slash != std::wstring::npos) s = s.substr(0, slash);
    s = SanitizeSingleLine(s);
    return s.empty() ? L"New Tab" : s;
}

void CaptureAndBlurCard(AppState& s) {
    RectF card = GetCardRect(s);
    int bw = std::max(1, int(std::roundf(1.0f * s.dpiScale)));
    int cx0 = int(std::roundf(card.x * s.dpiScale)) + bw;
    int cy0 = int(std::roundf(card.y * s.dpiScale)) + bw;
    int cx1 = int(std::roundf((card.x + card.w) * s.dpiScale)) - bw;
    int cy1 = int(std::roundf((card.y + card.h) * s.dpiScale)) - bw;
    int srcW = std::max(1, cx1 - cx0);
    int srcH = std::max(1, cy1 - cy0);

    float scale = std::min(1.0f, 220.0f / float(std::max(srcW, srcH)));
    int dstW = std::max(16, int(std::roundf(srcW * scale)));
    int dstH = std::max(16, int(std::roundf(srcH * scale)));

    POINT pt = {cx0, cy0};
    ClientToScreen(s.hwnd, &pt);

    HDC screenDC = GetDC(nullptr);
    HDC memDC = CreateCompatibleDC(screenDC);
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = dstW;
    bmi.bmiHeader.biHeight = -dstH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    std::vector<uint8_t> rgba(size_t(dstW) * dstH * 4, 255);
    bool captured = false;
    if (bmp && bits) {
        HGDIOBJ old = SelectObject(memDC, bmp);
        SetStretchBltMode(memDC, HALFTONE);
        SetBrushOrgEx(memDC, 0, 0, nullptr);
        if (StretchBlt(memDC, 0, 0, dstW, dstH, screenDC, pt.x, pt.y, srcW, srcH, SRCCOPY)) {
            GdiFlush();
            const auto* srcPx = static_cast<const uint8_t*>(bits);
            for (int i = 0; i < dstW * dstH; ++i) {
                rgba[i * 4 + 0] = srcPx[i * 4 + 2];
                rgba[i * 4 + 1] = srcPx[i * 4 + 1];
                rgba[i * 4 + 2] = srcPx[i * 4 + 0];
                rgba[i * 4 + 3] = 255;
            }
            captured = true;
        }
        SelectObject(memDC, old);
        DeleteObject(bmp);
    }
    DeleteDC(memDC);
    ReleaseDC(nullptr, screenDC);

    if (!captured) {
        s.quickSearchBgId = 0;
        s.quickSearchBgRgba.clear();
        return;
    }

    constexpr int kRadius = 6;
    constexpr int kDiv = kRadius * 2 + 1;
    std::vector<uint8_t> tmp(rgba.size());
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < dstH; ++y) {
            int rSum = 0, gSum = 0, bSum = 0;
            for (int k = -kRadius; k <= kRadius; ++k) {
                int sx = std::clamp(k, 0, dstW - 1);
                size_t idx = (size_t(y) * dstW + sx) * 4;
                rSum += rgba[idx + 0];
                gSum += rgba[idx + 1];
                bSum += rgba[idx + 2];
            }
            for (int x = 0; x < dstW; ++x) {
                size_t dstIdx = (size_t(y) * dstW + x) * 4;
                tmp[dstIdx + 0] = uint8_t(rSum / kDiv);
                tmp[dstIdx + 1] = uint8_t(gSum / kDiv);
                tmp[dstIdx + 2] = uint8_t(bSum / kDiv);
                tmp[dstIdx + 3] = 255;

                int remX = std::clamp(x - kRadius, 0, dstW - 1);
                int addX = std::clamp(x + kRadius + 1, 0, dstW - 1);
                size_t remIdx = (size_t(y) * dstW + remX) * 4;
                size_t addIdx = (size_t(y) * dstW + addX) * 4;
                rSum += rgba[addIdx + 0] - rgba[remIdx + 0];
                gSum += rgba[addIdx + 1] - rgba[remIdx + 1];
                bSum += rgba[addIdx + 2] - rgba[remIdx + 2];
            }
        }
        for (int x = 0; x < dstW; ++x) {
            int rSum = 0, gSum = 0, bSum = 0;
            for (int k = -kRadius; k <= kRadius; ++k) {
                int sy = std::clamp(k, 0, dstH - 1);
                size_t idx = (size_t(sy) * dstW + x) * 4;
                rSum += tmp[idx + 0];
                gSum += tmp[idx + 1];
                bSum += tmp[idx + 2];
            }
            for (int y = 0; y < dstH; ++y) {
                size_t dstIdx = (size_t(y) * dstW + x) * 4;
                rgba[dstIdx + 0] = uint8_t(rSum / kDiv);
                rgba[dstIdx + 1] = uint8_t(gSum / kDiv);
                rgba[dstIdx + 2] = uint8_t(bSum / kDiv);
                rgba[dstIdx + 3] = 255;

                int remY = std::clamp(y - kRadius, 0, dstH - 1);
                int addY = std::clamp(y + kRadius + 1, 0, dstH - 1);
                size_t remIdx = (size_t(remY) * dstW + x) * 4;
                size_t addIdx = (size_t(addY) * dstW + x) * 4;
                rSum += tmp[addIdx + 0] - tmp[remIdx + 0];
                gSum += tmp[addIdx + 1] - tmp[remIdx + 1];
                bSum += tmp[addIdx + 2] - tmp[remIdx + 2];
            }
        }
    }

    s.quickSearchBgId = s.nextQuickSearchBgId++;
    s.quickSearchBgW = dstW;
    s.quickSearchBgH = dstH;
    s.quickSearchBgRgba = std::move(rgba);
}

void OpenQuickSearch(AppState& s) {
    if (s.quickSearchOpen || s.activeTab < 0 || s.activeTab >= int(s.tabs.size())) return;
    if (!s.tabs[s.activeTab].loaded || IsIconic(s.hwnd)) return;

    CaptureAndBlurCard(s);
    s.quickSearchOpen = true;
    s.addressInput.clear();
    s.typedQuery.clear();
    s.suggestions.clear();
    s.suggestionRects.clear();
    s.selectedSuggestion = -1;
    s.hoverSuggestion = -1;
    s.caretPos = 0;
    s.selAnchor = 0;
    s.textScrollX = 0.0f;
    s.addressFocused = true;
    s.draggingText = false;
    s.caretBlinkTime = 0.0;
    SetTimer(s.hwnd, kQuickSearchBlinkTimer, 50, nullptr);
    UpdateActiveWebViewBounds(s);
    SetFocus(s.hwnd);
    s.needsRedraw = true;
}

}

void ReleaseTabWebView(BrowserTab& t) {
    if (t.controller) {
        t.controller->Close();
        rel(t.controller);
    }
    rel(t.webview);
    t.lastBounds = {};
    t.lastVisible = -1;
    t.canGoBack = false;
    t.canGoForward = false;
    t.creatingWebView = false;
    t.isSuspended = false;
    t.pendingUrl.clear();
}

void UpdateActiveWebViewBounds(AppState& s) {
    bool needRgn = false;
    bool showActiveWeb = false;
    RectF card = GetCardRect(s);
    int cx0 = int(std::roundf(card.x * s.dpiScale));
    int cy0 = int(std::roundf(card.y * s.dpiScale));
    int cx1 = int(std::roundf((card.x + card.w) * s.dpiScale));
    int cy1 = int(std::roundf((card.y + card.h) * s.dpiScale));

    for (int i = 0; i < int(s.tabs.size()); ++i) {
        auto& tab = s.tabs[i];
        if (!tab.controller) continue;
        int show = (i == s.activeTab && tab.loaded && !s.quickSearchOpen && !IsIconic(s.hwnd)) ? 1 : 0;
        if (tab.lastVisible != show) {
            tab.lastVisible = show;
            tab.controller->put_IsVisible(show ? TRUE : FALSE);
            if (show) needRgn = true;
        }
        if (!show) continue;
        showActiveWeb = true;
        int bw = std::max(1, int(std::roundf(1.0f * s.dpiScale)));
        RECT r = {cx0 + bw, cy0 + bw, cx1 - bw, cy1 - bw};
        if (r.right <= r.left) r.right = r.left + 1;
        if (r.bottom <= r.top) r.bottom = r.top + 1;
        if (r.left != tab.lastBounds.left || r.top != tab.lastBounds.top ||
            r.right != tab.lastBounds.right || r.bottom != tab.lastBounds.bottom) {
            tab.lastBounds = r;
            tab.controller->put_Bounds(r);
            needRgn = true;
        }
    }
    if (needRgn) {
        ApplyRoundedWebViewRegion(s.hwnd, s.dpiScale);
    }
    UpdateCornerOverlays(s, showActiveWeb, cx0, cy0, cx1, cy1);
}

void NotifyWebViewsMoved(AppState& s) {
    for (auto& tab : s.tabs) {
        if (tab.controller) tab.controller->NotifyParentWindowPositionChanged();
    }
}

void CloseQuickSearch(AppState& s, bool refocusWebView) {
    if (!s.quickSearchOpen) return;
    KillTimer(s.hwnd, kQuickSearchBlinkTimer);
    s.quickSearchOpen = false;
    s.quickSearchBgRgba.clear();
    const auto& t = s.tabs[s.activeTab];
    s.addressInput = t.loaded ? t.url : t.draft;
    s.caretPos = s.addressInput.size();
    s.selAnchor = s.caretPos;
    s.textScrollX = 0.0f;
    s.typedQuery.clear();
    s.suggestions.clear();
    s.suggestionRects.clear();
    s.selectedSuggestion = -1;
    s.hoverSuggestion = -1;
    s.addressFocused = !t.loaded;
    s.draggingText = false;
    s.urlBox = {};
    s.needsRedraw = true;
    if (refocusWebView) {
        UpdateActiveWebViewBounds(s);
        if (t.loaded && t.controller) {
            t.controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        }
    }
}

void ToggleQuickSearch(AppState& s) {
    if (s.quickSearchOpen) CloseQuickSearch(s, true);
    else OpenQuickSearch(s);
}

void SubmitQuickSearch(AppState& s, const std::wstring& raw) {
    std::wstring target = NormalizeInputUrl(raw);
    if (target.empty()) return;
    CloseQuickSearch(s, false);
    OpenUrlInNewTab(s, target);
}

void SwitchTab(AppState& s, int idx) {
    if (idx < 0 || idx >= int(s.tabs.size())) return;
    if (s.quickSearchOpen) CloseQuickSearch(s, false);
    int prevIdx = s.activeTab;
    int topCount = CountTopApps(s);
    if (idx != prevIdx) {
        SyncCurrentDraft(s);
        float oldY = s.tabPillY;
        s.activeTab = idx;
        if (!s.tabs[idx].isTopApp) {
            float targetY = float(std::max(0, idx - topCount)) * kTabStep;
            if (prevIdx >= 0 && prevIdx < int(s.tabs.size()) && s.tabs[prevIdx].isTopApp) {
                s.tabPillMode = PillAnimMode::None;
                s.tabPillY = targetY;
                s.tabPillAnimT = 1.0f;
            } else {
                StartTabPillAnim(s, oldY, targetY);
            }
        }
        if (prevIdx >= 0 && prevIdx < int(s.tabs.size()) && s.tabs[prevIdx].loaded) {
            SuspendTab(s, s.tabs[prevIdx].id);
        }
    }
    ResumeTab(s.tabs[idx]);
    const auto& t = s.tabs[idx];
    s.addressInput = t.loaded ? t.url : t.draft;
    s.caretPos = s.addressInput.size();
    s.selAnchor = s.caretPos;
    s.textScrollX = 0.0f;
    s.addressFocused = !t.loaded;
    s.caretBlinkTime = 0.0;
    s.suggestions.clear();
    s.suggestionRects.clear();
    s.selectedSuggestion = -1;
    s.hoverSuggestion = -1;
    if (!t.loaded) UpdateSearchSuggestions(s);
    s.tabAnimActive = true;
    s.needsRedraw = true;
    EnsureActiveTabVisible(s);
    UpdateActiveWebViewBounds(s);
    if (!t.loaded) SetFocus(s.hwnd);
}

void CreateNewTab(AppState& s) {
    for (int i = 0; i < int(s.tabs.size()); ++i) {
        if (!s.tabs[i].loaded) {
            SwitchTab(s, i);
            s.addressFocused = true;
            s.caretBlinkTime = 0.0;
            s.needsRedraw = true;
            return;
        }
    }
    if (s.quickSearchOpen) CloseQuickSearch(s, false);
    SyncCurrentDraft(s);
    BrowserTab t;
    t.id = s.nextTabId++;
    s.tabs.push_back(t);
    SwitchTab(s, int(s.tabs.size()) - 1);
}

void CloseTab(AppState& s, int idx) {
    if (idx < 0 || idx >= int(s.tabs.size())) return;
    if (s.quickSearchOpen) CloseQuickSearch(s, false);
    if (s.drag.tabId == s.tabs[idx].id) {
        s.drag = TabDragState{};
    }
    s.tabVis.erase(s.tabs[idx].id);

    if (s.tabs.size() == 1) {
        ReleaseTabWebView(s.tabs[0]);
        s.tabs[0] = BrowserTab{};
        s.tabs[0].id = s.nextTabId++;
        s.activeTab = 0;
        s.tabPillMode = PillAnimMode::None;
        s.tabPillY = 0.0f;
        s.addressInput.clear();
        s.typedQuery.clear();
        s.suggestions.clear();
        s.suggestionRects.clear();
        s.selectedSuggestion = -1;
        s.hoverSuggestion = -1;
        s.caretPos = 0;
        s.selAnchor = 0;
        s.textScrollX = 0.0f;
        s.addressFocused = true;
        s.caretBlinkTime = 0.0;
        s.tabAnimActive = true;
        s.needsRedraw = true;
        UpdateActiveWebViewBounds(s);
        SetFocus(s.hwnd);
        return;
    }

    bool wasRegular = !s.tabs[idx].isTopApp;
    ReleaseTabWebView(s.tabs[idx]);
    float oldY = s.tabPillY;
    s.tabs.erase(s.tabs.begin() + idx);
    if (s.activeTab >= int(s.tabs.size())) s.activeTab = int(s.tabs.size()) - 1;
    else if (s.activeTab > idx) --s.activeTab;

    int topCount = CountTopApps(s);
    if (!s.tabs[s.activeTab].isTopApp) {
        float targetY = float(std::max(0, s.activeTab - topCount)) * kTabStep;
        if (wasRegular) StartTabPillAnim(s, oldY, targetY);
        else {
            s.tabPillMode = PillAnimMode::None;
            s.tabPillY = targetY;
            s.tabPillAnimT = 1.0f;
        }
    }
    ClampSidebarScroll(s);

    ResumeTab(s.tabs[s.activeTab]);
    const auto& t = s.tabs[s.activeTab];
    s.addressInput = t.loaded ? t.url : t.draft;
    s.caretPos = s.addressInput.size();
    s.selAnchor = s.caretPos;
    s.textScrollX = 0.0f;
    s.addressFocused = !t.loaded;
    s.caretBlinkTime = 0.0;
    s.suggestions.clear();
    s.suggestionRects.clear();
    s.selectedSuggestion = -1;
    s.hoverSuggestion = -1;
    if (!t.loaded) UpdateSearchSuggestions(s);
    s.tabAnimActive = true;
    s.needsRedraw = true;
    EnsureActiveTabVisible(s);
    UpdateActiveWebViewBounds(s);
    if (!t.loaded) SetFocus(s.hwnd);
}

void GoBack(AppState& s) {
    auto& t = s.tabs[s.activeTab];
    if (t.loaded && t.webview && t.canGoBack) {
        t.webview->GoBack();
    }
}

void GoForward(AppState& s) {
    auto& t = s.tabs[s.activeTab];
    if (t.loaded && t.webview && t.canGoForward) {
        t.webview->GoForward();
    }
}

void ReloadActiveTab(AppState& s) {
    auto& t = s.tabs[s.activeTab];
    if (t.loaded && t.webview) {
        t.webview->Reload();
    }
}

void OpenUrlInNewTab(AppState& s, const std::wstring& target) {
    if (target.empty()) return;
    SyncCurrentDraft(s);
    BrowserTab nt;
    nt.id = s.nextTabId++;
    nt.url = target;
    nt.draft = target;
    nt.title = ExtractDisplayTitle(target);
    nt.loaded = true;
    nt.pendingUrl = target;
    s.tabs.push_back(nt);
    RequestTabFavicon(s, s.tabs.back(), target);
    SwitchTab(s, int(s.tabs.size()) - 1);
    CreateWebViewForTab(s, nt.id);
}

void CreateWebViewForTab(AppState& s, uint64_t tabId) {
    if (!s.wvEnv) return;
    BrowserTab* tab = FindTabById(s, tabId);
    if (!tab || tab->controller || tab->creatingWebView) return;
    tab->creatingWebView = true;

    auto* handler = mk<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
        [&s, tabId](HRESULT hr, ICoreWebView2Controller* ctrl) -> HRESULT {
            BrowserTab* t = FindTabById(s, tabId);
            if (!s.running || !t) {
                if (ctrl) ctrl->Close();
                return S_OK;
            }
            t->creatingWebView = false;
            if (FAILED(hr) || !ctrl) return S_OK;

            ctrl->AddRef();
            t->controller = ctrl;

            static const IID kIidController2 = {
                0xc979903e, 0xd4ca, 0x4228, {0x92, 0xeb, 0x47, 0xee, 0x3f, 0xa9, 0x6e, 0xab}
            };
            ICoreWebView2Controller2* ctrl2 = nullptr;
            if (SUCCEEDED(ctrl->QueryInterface(kIidController2, reinterpret_cast<void**>(&ctrl2))) && ctrl2) {
                ctrl2->put_DefaultBackgroundColor({255, 0x1B, 0x1B, 0x1B});
                ctrl2->Release();
            }

            if (FAILED(ctrl->get_CoreWebView2(&t->webview)) || !t->webview) {
                ReleaseTabWebView(*t);
                return S_OK;
            }

#ifdef __ICoreWebView2_13_INTERFACE_DEFINED__
            static const IID kIidWebView2_13 = {
                0xf75f09a8, 0x667e, 0x4983, {0x88, 0xd6, 0xc8, 0x77, 0x3f, 0x31, 0x5e, 0x84}
            };
            ICoreWebView2_13* wv13 = nullptr;
            if (SUCCEEDED(t->webview->QueryInterface(kIidWebView2_13, reinterpret_cast<void**>(&wv13))) && wv13) {
                ICoreWebView2Profile* profile = nullptr;
                if (SUCCEEDED(wv13->get_Profile(&profile)) && profile) {
                    profile->put_PreferredColorScheme(COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK);
                    profile->Release();
                }
                wv13->Release();
            }
#endif

            t->webview->AddScriptToExecuteOnDocumentCreated(kForceH264Script, nullptr);

            SUB(t->webview, SourceChanged, ICoreWebView2SourceChangedEventHandler,
                [&s, tabId](ICoreWebView2* sender, ICoreWebView2SourceChangedEventArgs*) -> HRESULT {
                    BrowserTab* cur = FindTabById(s, tabId);
                    if (!cur) return S_OK;
                    LPWSTR uri = nullptr;
                    if (SUCCEEDED(sender->get_Source(&uri)) && uri) {
                        cur->url = uri;
                        cur->draft = uri;
                        if (cur->title.empty() || cur->title == L"New Tab") {
                            cur->title = ExtractDisplayTitle(cur->url);
                        }
                        RequestTabFavicon(s, *cur, cur->url);
                        CoTaskMemFree(uri);
                    }
                    SyncNavCapabilities(*cur);
                    s.needsRedraw = true;
                    return S_OK;
                });

            SUB(t->webview, DocumentTitleChanged, ICoreWebView2DocumentTitleChangedEventHandler,
                [&s, tabId](ICoreWebView2* sender, IUnknown*) -> HRESULT {
                    BrowserTab* cur = FindTabById(s, tabId);
                    if (!cur) return S_OK;
                    LPWSTR title = nullptr;
                    if (SUCCEEDED(sender->get_DocumentTitle(&title)) && title) {
                        std::wstring clean = SanitizeSingleLine(TrimWhitespace(title));
                        if (!clean.empty()) cur->title = clean;
                        else if (!cur->url.empty()) cur->title = ExtractDisplayTitle(cur->url);
                        CoTaskMemFree(title);
                    }
                    s.needsRedraw = true;
                    return S_OK;
                });

            SUB(t->webview, HistoryChanged, ICoreWebView2HistoryChangedEventHandler,
                [&s, tabId](ICoreWebView2*, IUnknown*) -> HRESULT {
                    BrowserTab* cur = FindTabById(s, tabId);
                    if (cur) {
                        SyncNavCapabilities(*cur);
                        s.needsRedraw = true;
                    }
                    return S_OK;
                });

            SUB(t->webview, NavigationCompleted, ICoreWebView2NavigationCompletedEventHandler,
                [&s, tabId](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                    BrowserTab* cur = FindTabById(s, tabId);
                    if (cur) {
                        SyncNavCapabilities(*cur);
                        if (FindTabIndexById(s, tabId) == s.activeTab) {
                            ApplyRoundedWebViewRegion(s.hwnd, s.dpiScale);
                            UpdateActiveWebViewBounds(s);
                        }
                        s.needsRedraw = true;
                    }
                    return S_OK;
                });

            SUB(t->webview, NewWindowRequested, ICoreWebView2NewWindowRequestedEventHandler,
                [&s](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                    if (!args) return S_OK;
                    LPWSTR uri = nullptr;
                    if (SUCCEEDED(args->get_Uri(&uri)) && uri) {
                        std::wstring target = uri;
                        CoTaskMemFree(uri);
                        if (!target.empty()) {
                            args->put_Handled(TRUE);
                            OpenUrlInNewTab(s, target);
                        }
                    }
                    return S_OK;
                });

            SUB(t->webview, WindowCloseRequested, ICoreWebView2WindowCloseRequestedEventHandler,
                [&s, tabId](ICoreWebView2*, IUnknown*) -> HRESULT {
                    int idx = FindTabIndexById(s, tabId);
                    if (idx >= 0) CloseTab(s, idx);
                    return S_OK;
                });

            SUB(t->controller, AcceleratorKeyPressed, ICoreWebView2AcceleratorKeyPressedEventHandler,
                [&s](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT {
                    if (!args) return S_OK;
                    COREWEBVIEW2_KEY_EVENT_KIND kind = COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN;
                    if (FAILED(args->get_KeyEventKind(&kind))) return S_OK;
                    if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN &&
                        kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN) {
                        return S_OK;
                    }
                    UINT key = 0;
                    args->get_VirtualKey(&key);
                    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    bool alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
                    COREWEBVIEW2_PHYSICAL_KEY_STATUS status = {};
                    bool freshPress = SUCCEEDED(args->get_PhysicalKeyStatus(&status)) && !status.WasKeyDown;
                    if (alt && key == VK_SPACE) {
                        args->put_Handled(TRUE);
                    }
                    if (s.keybindQuickSearch.Matches(key, ctrl, shift, alt)) {
                        args->put_Handled(TRUE);
                        if (freshPress) ToggleQuickSearch(s);
                    } else if (s.keybindNewTab.Matches(key, ctrl, shift, alt)) {
                        args->put_Handled(TRUE);
                        if (freshPress) CreateNewTab(s);
                    } else if (ctrl && key == 'W') {
                        args->put_Handled(TRUE);
                        CloseTab(s, s.activeTab);
                    } else if (ctrl && (key == 'B' || key == VK_OEM_5)) {
                        args->put_Handled(TRUE);
                        ToggleSidebar(s);
                    } else if (ctrl && key == 'R') {
                        args->put_Handled(TRUE);
                        ReloadActiveTab(s);
                    } else if (key == VK_F5) {
                        args->put_Handled(TRUE);
                        ReloadActiveTab(s);
                    } else if (alt && key == VK_LEFT) {
                        args->put_Handled(TRUE);
                        GoBack(s);
                    } else if (alt && key == VK_RIGHT) {
                        args->put_Handled(TRUE);
                        GoForward(s);
                    }
                    return S_OK;
                });

            UpdateActiveWebViewBounds(s);
            if (!t->pendingUrl.empty()) {
                std::wstring nav = t->pendingUrl;
                t->pendingUrl.clear();
                t->webview->Navigate(nav.c_str());
                if (FindTabIndexById(s, tabId) == s.activeTab && t->loaded) {
                    t->controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
                }
            }
            s.needsRedraw = true;
            return S_OK;
        });

    s.wvEnv->CreateCoreWebView2Controller(s.hwnd, handler);
    handler->Release();
}

void InitWebViewEnvironment(AppState& s) {
    EnvFn envFn = LoadEmbeddedWebView2Loader(&s.wvLoaderMod);
    if (!envFn) return;
    SetEnvironmentVariableW(
        L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS",
        L"--enable-gpu-rasterization --enable-zero-copy --disable-smooth-scrolling "
        L"--ignore-gpu-blocklist --enable-accelerated-video-decode "
        L"--force-dark-mode --enable-features=WebContentsForceDark:inversion_method/cielab_based/image_behavior/none");
    std::wstring userData = GetAppDataDir() + L"\\UserData";
    auto* handler = mk<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [&s](HRESULT hr, ICoreWebView2Environment* env) -> HRESULT {
            if (!s.running || FAILED(hr) || !env) return S_OK;
            env->AddRef();
            s.wvEnv = env;
            for (size_t i = 0; i < s.tabs.size(); ++i) {
                if (s.tabs[i].loaded && !s.tabs[i].controller && !s.tabs[i].creatingWebView) {
                    CreateWebViewForTab(s, s.tabs[i].id);
                }
            }
            return S_OK;
        });
    envFn(nullptr, userData.c_str(), nullptr, handler);
    handler->Release();
}

void NavigateCurrentTab(AppState& s, const std::wstring& raw) {
    std::wstring target = NormalizeInputUrl(raw);
    if (target.empty()) return;
    auto& t = s.tabs[s.activeTab];
    t.url = target;
    t.draft = target;
    t.title = ExtractDisplayTitle(target);
    t.loaded = true;
    RequestTabFavicon(s, t, target);
    s.addressInput = target;
    s.typedQuery.clear();
    s.suggestions.clear();
    s.suggestionRects.clear();
    s.selectedSuggestion = -1;
    s.hoverSuggestion = -1;
    s.caretPos = s.addressInput.size();
    s.selAnchor = s.caretPos;
    s.textScrollX = 0.0f;
    s.addressFocused = false;
    s.urlBox = {};
    s.needsRedraw = true;

    if (t.webview) {
        ResumeTab(t);
        UpdateActiveWebViewBounds(s);
        t.webview->Navigate(target.c_str());
        if (t.controller) t.controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
    } else {
        t.pendingUrl = target;
        CreateWebViewForTab(s, t.id);
    }
}

void ClearRegularTabs(AppState& s) {
    if (CountTopApps(s) == 0) return;
    for (int i = int(s.tabs.size()) - 1; i >= 0; --i) {
        if (i < int(s.tabs.size()) && !s.tabs[i].isTopApp) CloseTab(s, i);
    }
    s.needsRedraw = true;
}
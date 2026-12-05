#include "app.h"
#include "net.h"
#include "tabs.h"
#include "ui.h"
#include "window.h"
#include <chrono>

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    EnableDpiAwareness();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"ThinkBrowserWindow";
    RegisterClassExW(&wc);

    AppState state;
    BrowserTab initialTab;
    initialTab.id = state.nextTabId++;
    state.tabs.push_back(initialTab);

    int initW = 1120;
    int initH = 720;
    state.hwnd = CreateWindowExW(
        0, wc.lpszClassName, L"Think",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, initW, initH,
        nullptr, nullptr, hInst, &state);
    if (!state.hwnd) {
        CoUninitialize();
        return 1;
    }

    ApplyDwmDarkFrame(state.hwnd, true);
    state.dpiScale = GetWindowDpiScale(state.hwnd);
    int scaledW = int(std::roundf(initW * state.dpiScale));
    int scaledH = int(std::roundf(initH * state.dpiScale));
    SetWindowPos(state.hwnd, nullptr, 0, 0, scaledW, scaledH, SWP_NOMOVE | SWP_NOZORDER | SWP_FRAMECHANGED);

    InitCornerOverlays(state, hInst);

    RECT rc;
    GetClientRect(state.hwnd, &rc);
    if (!state.gfx.Init(state.hwnd, rc.right - rc.left, rc.bottom - rc.top, state.dpiScale)) {
        MessageBoxW(state.hwnd, L"Direct3D 11 initialization failed.", L"Error", MB_ICONERROR);
        CoUninitialize();
        return 1;
    }

    InitWebViewEnvironment(state);
    StartSuggestionEngine(state);

    ShowWindow(state.hwnd, nCmdShow);
    UpdateWindow(state.hwnd);

    using clock = std::chrono::high_resolution_clock;
    auto prevTime = clock::now();

    while (state.running) {
        bool animating = state.sidebarAnimating || state.tabPillMode != PillAnimMode::None ||
                         state.tabAnimActive || state.clearAnimActive || state.scrollAnimActive || state.drag.active || state.drag.dropping;
        bool blinking = !IsIconic(state.hwnd) &&
                        !state.tabs[state.activeTab].loaded &&
                        state.addressFocused;

        if (!state.needsRedraw && !animating) {
            if (blinking) {
                double phase = std::fmod(state.caretBlinkTime, 1.06);
                double toNext = (phase < 0.53) ? (0.53 - phase) : (1.06 - phase);
                DWORD waitMs = std::max<DWORD>(16, DWORD(std::ceil(toNext * 1000.0)));
                MsgWaitForMultipleObjects(0, nullptr, FALSE, waitMs, QS_ALLINPUT);
            } else {
                WaitMessage();
            }
        }

        MSG msg = {};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) state.running = false;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!state.running) break;

        if (!IsIconic(state.hwnd)) {
            auto now = clock::now();
            double rawDt = std::chrono::duration<double>(now - prevTime).count();
            double dt = std::min(0.05, rawDt);
            prevTime = now;

            if (blinking) {
                bool prevOn = std::fmod(state.caretBlinkTime, 1.06) < 0.53;
                state.caretBlinkTime += rawDt;
                bool curOn = std::fmod(state.caretBlinkTime, 1.06) < 0.53;
                if (prevOn != curOn) state.needsRedraw = true;
            }

            if (state.sidebarAnimating) {
                state.sidebarAnimT += float(dt) / kSidebarAnimDur;
                if (state.sidebarAnimT >= 1.0f) {
                    state.sidebarAnimT = 1.0f;
                    state.sidebarW = state.sidebarAnimTarget;
                    state.sidebarAnimating = false;
                } else {
                    float u = 1.0f - state.sidebarAnimT;
                    float ease = 1.0f - u * u * u;
                    state.sidebarW = state.sidebarAnimStart + (state.sidebarAnimTarget - state.sidebarAnimStart) * ease;
                }
                UpdateActiveWebViewBounds(state);
                state.needsRedraw = true;
            }

            if (state.tabPillMode != PillAnimMode::None) {
                state.tabPillAnimT += float(dt) / state.tabPillAnimDur;
                if (state.tabPillAnimT >= 1.0f) {
                    state.tabPillAnimT = 1.0f;
                    state.tabPillY = state.tabPillTargetY;
                    state.tabPillMode = PillAnimMode::None;
                } else {
                    float u = 1.0f - state.tabPillAnimT;
                    float ease = 1.0f - u * u * u * u;
                    state.tabPillY = state.tabPillStartY + (state.tabPillTargetY - state.tabPillStartY) * ease;
                }
                state.needsRedraw = true;
            }

            if (state.tabAnimActive || state.sidebarAnimating || state.draggingSplitter || state.drag.active || state.drag.dropping) {
                StepTabAnimations(state, float(dt));
                state.needsRedraw = true;
            }

            if (state.clearAnimActive) {
                StepClearAnim(state, float(dt));
            }

            if (state.scrollAnimActive) {
                StepScrollAnim(state, float(dt));
            }

            if (state.needsRedraw) {
                RenderUI(state);
                state.needsRedraw = false;
            }
        } else {
            WaitMessage();
        }
    }

    StopSuggestionEngine(state);
    state.gfx.Shutdown();
    if (state.wvLoaderMod) FreeLibrary(state.wvLoaderMod);
    CoUninitialize();
    return 0;
}
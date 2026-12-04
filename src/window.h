#pragma once

#include "app.h"

float GetWindowDpiScale(HWND hwnd);
void EnableDpiAwareness();
void ApplyDwmDarkFrame(HWND hwnd, bool active = true);
std::wstring GetAppDataDir();

void ApplyRoundedWebViewRegion(HWND parent, float dpiScale);
void InitCornerOverlays(AppState& s, HINSTANCE hInst);
void RebuildCornerBitmaps(AppState& s);
void UpdateCornerOverlays(AppState& s, bool show, int cx0, int cy0, int cx1, int cy1);

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
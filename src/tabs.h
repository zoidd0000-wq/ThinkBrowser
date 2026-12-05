#pragma once

#include "app.h"

inline constexpr UINT_PTR kQuickSearchBlinkTimer = 0x5153;

void InitWebViewEnvironment(AppState& s);
void CreateWebViewForTab(AppState& s, uint64_t tabId);
void ReleaseTabWebView(BrowserTab& t);
void UpdateActiveWebViewBounds(AppState& s);
void NotifyWebViewsMoved(AppState& s);

void SwitchTab(AppState& s, int idx);
void CreateNewTab(AppState& s);
void CloseTab(AppState& s, int idx);
void ClearRegularTabs(AppState& s);
void NavigateCurrentTab(AppState& s, const std::wstring& raw);
void OpenUrlInNewTab(AppState& s, const std::wstring& target);
void GoBack(AppState& s);
void GoForward(AppState& s);
void ReloadActiveTab(AppState& s);

void ToggleQuickSearch(AppState& s);
void CloseQuickSearch(AppState& s, bool refocusWebView = true);
void SubmitQuickSearch(AppState& s, const std::wstring& raw);
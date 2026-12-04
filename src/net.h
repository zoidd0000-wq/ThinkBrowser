#pragma once

#include "app.h"

void StartSuggestionEngine(AppState& s);
void StopSuggestionEngine(AppState& s);
void UpdateSearchSuggestions(AppState& s);
void RequestTabFavicon(AppState& s, BrowserTab& tab, const std::wstring& url);
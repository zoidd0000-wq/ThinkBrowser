#pragma once

#include "app.h"

float MaxSidebarW(float winW);
float MaxSidebarScroll(const AppState& s);
void ClampSidebarScroll(AppState& s);
void EnsureActiveTabVisible(AppState& s);
void StartTabPillAnim(AppState& s, float fromY, float toY);
bool IsOnSplitter(const AppState& s, float mx, float my);
void ToggleSidebar(AppState& s);

bool HasSelection(const AppState& s);
void DeleteSelection(AppState& s);
void CopySelectionToClipboard(AppState& s);
size_t HitTestAddressCaret(AppState& s, float mx, float fontSize);
size_t PrevWordBoundary(const std::wstring& txt, size_t pos);
size_t NextWordBoundary(const std::wstring& txt, size_t pos);
void SyncCurrentDraft(AppState& s);

void UpdateDragTarget(AppState& s);
void CommitTabDrop(AppState& s);
void StepTabAnimations(AppState& s, float dt);
void StepClearAnim(AppState& s, float dt);
void StepScrollAnim(AppState& s, float dt);
void SetScrollFromThumbY(AppState& s, float thumbTopY);

void RenderUI(AppState& s);
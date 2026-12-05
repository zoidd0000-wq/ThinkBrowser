#include "ui.h"
#include "tabs.h"
#include <cstring>

namespace {

bool IsWordChar(wchar_t c) {
    return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'_';
}

void DrawNativeCaptionButtons(GfxContext& gfx, float winW, bool maximized, bool active,
                              LRESULT hoverBtn, LRESULT pressedBtn) {
    float xClose = winW - kCaptionBtnW;
    float xMax = xClose - kCaptionBtnW;
    float xMin = xMax - kCaptionBtnW;

    auto drawBtn = [&](float bx, LRESULT id, bool isClose, const wchar_t* glyph) {
        uint32_t bg = 0;
        if (pressedBtn == id) bg = isClose ? HexRGBA(0xB3271A, 255) : HexRGBA(0x202022, 255);
        else if (hoverBtn == id) bg = isClose ? HexRGBA(0xC42B1C, 255) : HexRGBA(0x272729, 255);
        if (bg) gfx.DrawSquircle(bx, 0.0f, kCaptionBtnW, kTopbarH, 0.0f, bg, 0, 0.0f, 2.0f);

        uint32_t fg = (isClose && (hoverBtn == id || pressedBtn == id))
            ? HexRGBA(0xFFFFFF, 255)
            : (active ? HexRGBA(0xE8E8EC, 255) : HexRGBA(0x707075, 255));

        gfx.DrawText(glyph, bx, 0.0f, kCaptionBtnW, kTopbarH, 10.0f, fg,
                     FontWeight::Regular, TextAlign::Center, FontKind::Icon);
    };

    drawBtn(xMin, HTMINBUTTON, false, L"\uE921");
    drawBtn(xMax, HTMAXBUTTON, false, maximized ? L"\uE923" : L"\uE922");
    drawBtn(xClose, HTCLOSE, true, L"\uE8BB");
}

void DrawTopNavButton(GfxContext& gfx, RectF r, const char* svgPath, float iconSize,
                      float strokeW, bool enabled, bool hovered, bool active = false) {
    if ((hovered && enabled) || active) {
        gfx.DrawSquircle(r.x, r.y, r.w, r.h, 9.0f, active ? HexRGBA(0x262626, 255) : HexRGBA(0x1E1E1E, 255));
    }
    uint32_t col = !enabled ? HexRGBA(0x3E3E3E, 255)
                 : (hovered || active) ? HexRGBA(0xEAEAEA, 255)
                                       : HexRGBA(0x888888, 255);
    float ix = r.x + (r.w - iconSize) * 0.5f;
    float iy = r.y + (r.h - iconSize) * 0.5f;
    gfx.DrawSvg(svgPath, 24.0f, ix, iy, iconSize, strokeW, col);
}

void DrawAddressSelection(AppState& s, float boxY, float boxH, float clipX, float clipW,
                          float padY, float radius, float fontSize) {
    if (!s.addressFocused || !HasSelection(s) || s.addressInput.empty()) return;
    size_t a = std::min(s.caretPos, s.selAnchor);
    size_t b = std::max(s.caretPos, s.selAnchor);
    float x0 = (a == 0) ? 0.0f : s.gfx.MeasureTextWidth(s.addressInput.substr(0, a), fontSize, FontWeight::Regular);
    float x1 = s.gfx.MeasureTextWidth(s.addressInput.substr(0, b), fontSize, FontWeight::Regular);
    float selX = s.textOriginX + x0 - s.textScrollX - 2.0f;
    float selW = std::max(4.0f, x1 - x0 + 4.0f);
    float selH = boxH - padY * 2.0f;
    s.gfx.PushClip(clipX - 3.0f, boxY, clipW + 6.0f, boxH);
    s.gfx.DrawSquircle(selX, boxY + padY, selW, selH,
                       std::min(radius, std::min(selW, selH) * 0.5f),
                       HexRGBA(0x284E7A, 255));
    s.gfx.PopClip();
}

uint32_t FadeColor(uint32_t c, float k) {
    float a = float((c >> 24) & 0xFF) * std::clamp(k, 0.0f, 1.0f);
    return (c & 0x00FFFFFFu) | (uint32_t(std::roundf(a)) << 24);
}

bool ScrollbarWanted(const AppState& s) {
    if (!s.sidebarOpen || s.sidebarW <= kSidebarCollapsedW + 40.0f) return false;
    if (MaxSidebarScroll(s) < 0.5f) return false;
    if (s.draggingScrollbar || s.scrollIdle < 0.9f) return true;
    float h = s.gfx.HeightDip();
    return s.mouseX >= 0.0f && s.mouseX < s.sidebarW &&
           s.mouseY >= s.listClipTop && s.mouseY <= h - kSidebarBottomPad;
}

constexpr float kClearDur = 0.36f;

float ClearExitProgress(const AppState& s, int regIdx, int regTotal) {
    if (!s.clearing) return 0.0f;
    float stagger = std::min(0.03f, 0.12f / float(std::max(1, regTotal - 1)));
    float local = (s.clearT * kClearDur - float(regIdx) * stagger) / 0.22f;
    local = std::clamp(local, 0.0f, 1.0f);
    float u = 1.0f - local;
    return 1.0f - u * u * u;
}

void DrawTabFaviconOrFallback(AppState& s, const BrowserTab& tab, float x, float y, float size,
                              float radius, uint32_t fallbackCol, uint8_t alpha = 255) {
    if (alpha == 0) return;
    if (tab.faviconId != 0 && !tab.faviconRgba.empty()) {
        s.gfx.DrawImage(tab.faviconId, tab.faviconRgba.data(),
                        tab.faviconW, tab.faviconH,
                        x, y, size, size, radius, RGBA(255, 255, 255, alpha));
    } else {
        uint32_t col = (fallbackCol & 0x00FFFFFFu) | (uint32_t(alpha) << 24);
        s.gfx.DrawSvg(kSvgGlobe, 24.0f, x + 0.5f, y + 0.5f, std::max(10.0f, size - 1.0f), 1.5f, col);
    }
}

}

void StepClearAnim(AppState& s, float dt) {
    s.clearSpeed *= std::exp(-dt * 10.0f);
    if (s.clearInZone) {
        s.clearLeaveT = 0.0f;
        s.clearDwell += dt;
        if (!s.clearRevealed) {
            float rel = s.clearZone.w > 1.0f
                ? std::clamp((s.mouseX - s.clearZone.x) / s.clearZone.w, 0.0f, 1.0f)
                : 0.0f;
            float sm = std::clamp((rel - 0.45f) / 0.45f, 0.0f, 1.0f);
            sm = sm * sm * (3.0f - 2.0f * sm);
            float weight = 1.0f + 1.5f * sm;
            float v = s.clearSpeed / 160.0f;
            float gain = 1.0f / (1.0f + v * v);
            s.clearIntent += dt * gain * weight;
            if (s.clearIntent >= 0.16f || s.clearDwell >= 0.45f) s.clearRevealed = true;
        }
    } else {
        s.clearDwell = 0.0f;
        if (s.clearRevealed) {
            s.clearLeaveT += dt;
            if (s.clearLeaveT > 0.10f && !s.clearing) {
                s.clearRevealed = false;
                s.clearIntent = 0.0f;
                s.clearLeaveT = 0.0f;
            }
        } else {
            s.clearIntent = std::max(0.0f, s.clearIntent - dt * 3.0f);
        }
    }
    float target = (s.clearRevealed || s.clearing) ? 1.0f : 0.0f;
    float k = 1.0f - std::exp(-dt * 20.0f);
    s.clearHoverT += (target - s.clearHoverT) * k;
    if (std::fabs(target - s.clearHoverT) < 0.004f) s.clearHoverT = target;
    bool active = (s.clearHoverT != target);
    if (s.clearing) {
        s.clearT += dt / kClearDur;
        if (s.clearT >= 1.0f) {
            s.clearing = false;
            s.clearT = 0.0f;
            ClearRegularTabs(s);
        } else {
            active = true;
        }
    }
    s.clearAnimActive = active;
    s.needsRedraw = true;
}

float MaxSidebarW(float winW) {
    return std::max(kMinSidebarW, std::min(kMaxSidebarW, winW - kMinCardW - kOuterMargin));
}

float MaxSidebarScroll(const AppState& s) {
    int topCount = CountTopApps(s);
    int regCount = CountRegularTabs(s);
    DockLayout dl = ComputeDockLayout(s, topCount);
    float viewH = std::max(0.0f, s.gfx.HeightDip() - dl.regStartY - kSidebarBottomPad);
    float contentH = float(regCount) * kTabStep + kTabH + 8.0f;
    return std::max(0.0f, contentH - viewH);
}

void ClampSidebarScroll(AppState& s) {
    float mx = MaxSidebarScroll(s);
    s.sidebarScrollTarget = std::clamp(s.sidebarScrollTarget, 0.0f, mx);
    s.sidebarScrollY = std::max(0.0f, s.sidebarScrollY);
    if (s.sidebarScrollY != s.sidebarScrollTarget) s.scrollAnimActive = true;
}

void StepScrollAnim(AppState& s, float dt) {
    s.scrollIdle += dt;
    if (s.draggingScrollbar) {
        s.sidebarScrollY = s.sidebarScrollTarget;
    } else {
        float k = 1.0f - std::exp(-dt * 20.0f);
        s.sidebarScrollY += (s.sidebarScrollTarget - s.sidebarScrollY) * k;
        if (std::fabs(s.sidebarScrollTarget - s.sidebarScrollY) < 0.15f) {
            s.sidebarScrollY = s.sidebarScrollTarget;
        }
    }
    float aT = ScrollbarWanted(s) ? 1.0f : 0.0f;
    float ka = 1.0f - std::exp(-dt * (aT > s.scrollbarAlpha ? 16.0f : 7.0f));
    s.scrollbarAlpha += (aT - s.scrollbarAlpha) * ka;
    if (std::fabs(aT - s.scrollbarAlpha) < 0.01f) s.scrollbarAlpha = aT;
    s.scrollAnimActive = (s.sidebarScrollY != s.sidebarScrollTarget) ||
                         (s.scrollbarAlpha != aT) || (s.scrollIdle < 0.9f);
    s.needsRedraw = true;
}

void SetScrollFromThumbY(AppState& s, float thumbTopY) {
    float mx = MaxSidebarScroll(s);
    float range = s.scrollTrack.h - s.scrollThumb.h;
    if (mx <= 0.0f || range <= 1.0f) return;
    float ratio = std::clamp((thumbTopY - s.scrollTrack.y) / range, 0.0f, 1.0f);
    s.sidebarScrollTarget = ratio * mx;
    s.sidebarScrollY = s.sidebarScrollTarget;
    s.scrollIdle = 0.0f;
    s.needsRedraw = true;
}

void EnsureActiveTabVisible(AppState& s) {
    if (s.activeTab < 0 || s.activeTab >= int(s.tabs.size())) return;
    if (s.tabs[s.activeTab].isTopApp) {
        ClampSidebarScroll(s);
        return;
    }
    int topCount = CountTopApps(s);
    int regIdx = std::max(0, s.activeTab - topCount);
    DockLayout dl = ComputeDockLayout(s, topCount);
    float viewH = std::max(0.0f, s.gfx.HeightDip() - dl.regStartY - kSidebarBottomPad);
    float top = float(regIdx) * kTabStep;
    float bot = top + kTabH;
    if (top < s.sidebarScrollTarget) s.sidebarScrollTarget = top;
    else if (bot > s.sidebarScrollTarget + viewH) s.sidebarScrollTarget = bot - viewH;
    s.scrollIdle = 0.0f;
    ClampSidebarScroll(s);
}

void StartTabPillAnim(AppState& s, float fromY, float toY) {
    float dist = std::fabs(toY - fromY);
    if (dist < 0.5f) {
        s.tabPillMode = PillAnimMode::None;
        s.tabPillY = toY;
        s.tabPillAnimT = 1.0f;
        return;
    }

    float tabDist = dist / kTabStep;
    if (tabDist <= 4.2f) {
        s.tabPillMode = PillAnimMode::Slide;
        s.tabPillStartY = fromY;
        s.tabPillTargetY = toY;
        s.tabPillAnimT = 0.0f;
        s.tabPillAnimDur = std::clamp(0.115f + 0.032f * std::sqrtf(tabDist), 0.125f, 0.19f);
    } else {
        float dir = (toY > fromY) ? 1.0f : -1.0f;
        s.tabPillMode = PillAnimMode::FarJump;
        s.tabPillGhostY = fromY;
        s.tabPillGhostDir = dir;
        s.tabPillStartY = toY - dir * (kTabStep * 1.35f);
        s.tabPillTargetY = toY;
        s.tabPillY = s.tabPillStartY;
        s.tabPillAnimT = 0.0f;
        s.tabPillAnimDur = 0.18f;
    }
}

bool IsOnSplitter(const AppState& s, float mx, float my) {
    if (!s.sidebarOpen || s.sidebarAnimating) return false;
    float h = s.gfx.HeightDip();
    return my >= kTopbarH && my <= h - kOuterMargin && std::fabs(mx - s.sidebarW) <= 5.0f;
}

void ToggleSidebar(AppState& s) {
    if (s.sidebarAnimating || s.draggingSplitter) return;
    s.sidebarOpen = !s.sidebarOpen;
    s.sidebarAnimating = true;
    s.sidebarAnimStart = s.sidebarW;
    s.sidebarAnimTarget = s.sidebarOpen ? s.sidebarExpandedW : kSidebarCollapsedW;
    s.sidebarAnimT = 0.0f;
    s.needsRedraw = true;
}

bool HasSelection(const AppState& s) {
    return s.caretPos != s.selAnchor;
}

void DeleteSelection(AppState& s) {
    size_t a = std::min(s.caretPos, s.selAnchor);
    size_t b = std::max(s.caretPos, s.selAnchor);
    if (a < b && b <= s.addressInput.size()) {
        s.addressInput.erase(a, b - a);
        s.caretPos = a;
        s.selAnchor = a;
    }
}

void CopySelectionToClipboard(AppState& s) {
    size_t a = std::min(s.caretPos, s.selAnchor);
    size_t b = std::max(s.caretPos, s.selAnchor);
    if (a >= b || b > s.addressInput.size()) return;
    std::wstring sub = s.addressInput.substr(a, b - a);
    if (!OpenClipboard(s.hwnd)) return;
    EmptyClipboard();
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (sub.size() + 1) * sizeof(wchar_t));
    if (hg) {
        void* dst = GlobalLock(hg);
        if (dst) {
            std::memcpy(dst, sub.c_str(), (sub.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(hg);
            SetClipboardData(CF_UNICODETEXT, hg);
        } else {
            GlobalFree(hg);
        }
    }
    CloseClipboard();
}

size_t HitTestAddressCaret(AppState& s, float mx, float fontSize) {
    if (s.addressInput.empty()) return 0;
    float relX = mx - (s.textOriginX - s.textScrollX);
    if (relX <= 0.0f) return 0;

    size_t n = s.addressInput.size();
    size_t best = n;
    float bestDist = 1e9f;
    for (size_t i = 0; i <= n; ++i) {
        float w = (i == 0) ? 0.0f : s.gfx.MeasureTextWidth(s.addressInput.substr(0, i), fontSize, FontWeight::Regular);
        float d = std::fabs(relX - w);
        if (d < bestDist) {
            bestDist = d;
            best = i;
        }
        if (w > relX + 10.0f) break;
    }
    return best;
}

size_t PrevWordBoundary(const std::wstring& txt, size_t pos) {
    if (pos == 0) return 0;
    size_t i = pos;
    while (i > 0 && !IsWordChar(txt[i - 1])) --i;
    while (i > 0 && IsWordChar(txt[i - 1])) --i;
    return i;
}

size_t NextWordBoundary(const std::wstring& txt, size_t pos) {
    size_t n = txt.size();
    if (pos >= n) return n;
    size_t i = pos;
    while (i < n && IsWordChar(txt[i])) ++i;
    while (i < n && !IsWordChar(txt[i])) ++i;
    return i;
}

void SyncCurrentDraft(AppState& s) {
    if (s.activeTab >= 0 && s.activeTab < int(s.tabs.size())) {
        s.tabs[s.activeTab].draft = s.addressInput;
    }
}

void UpdateDragTarget(AppState& s) {
    if (!s.drag.active) return;
    uint64_t dragId = s.drag.tabId;
    int otherTop = CountTopApps(s, dragId);
    int otherReg = CountRegularTabs(s, dragId);

    DockLayout probeDl = ComputeDockLayout(s, std::max(1, otherTop + 1));
    float enterThresh = probeDl.dockY + float(std::max(1, probeDl.rows)) * (probeDl.tileH + probeDl.gap) + 12.0f;
    float exitThresh = enterThresh + 14.0f;
    s.drag.inDock = s.drag.inDock ? (s.mouseY < exitThresh) : (s.mouseY < enterThresh);

    if (s.drag.inDock) {
        DockLayout dl = ComputeDockLayout(s, otherTop + 1);
        int bestSlot = otherTop;
        float bestDist = 1e9f;
        for (int slot = 0; slot <= otherTop; ++slot) {
            RectF sr = GetTopAppSlotRect(dl, slot);
            float cx = sr.x + sr.w * 0.5f;
            float cy = sr.y + sr.h * 0.5f;
            float d = std::hypot(s.mouseX - cx, s.mouseY - cy);
            if (d < bestDist) {
                bestDist = d;
                bestSlot = slot;
            }
        }
        s.drag.targetSlot = bestSlot;
    } else {
        DockLayout dl = ComputeDockLayout(s, otherTop);
        float relY = s.mouseY - (dl.regStartY - s.sidebarScrollY);
        int slot = int(std::floor((relY + kTabH * 0.5f) / kTabStep));
        s.drag.targetSlot = std::clamp(slot, 0, otherReg);
    }
}

void CommitTabDrop(AppState& s) {
    if (!s.drag.active) return;
    int fromIdx = FindTabIndexById(s, s.drag.tabId);
    if (fromIdx < 0) {
        s.drag = TabDragState{};
        return;
    }

    UpdateDragTarget(s);
    uint64_t activeId = s.tabs[s.activeTab].id;
    int otherTop = CountTopApps(s, s.drag.tabId);
    bool dropInDock = s.drag.inDock;
    int targetSlot = s.drag.targetSlot;

    BrowserTab moved = std::move(s.tabs[fromIdx]);
    s.tabs.erase(s.tabs.begin() + fromIdx);
    moved.isTopApp = dropInDock;

    int finalIdx = dropInDock ? std::clamp(targetSlot, 0, otherTop)
                              : std::clamp(otherTop + targetSlot, otherTop, int(s.tabs.size()));
    s.tabs.insert(s.tabs.begin() + finalIdx, std::move(moved));
    s.activeTab = FindTabIndexById(s, activeId);

    int newTopCount = CountTopApps(s);
    if (!s.tabs[s.activeTab].isTopApp) {
        s.tabPillMode = PillAnimMode::None;
        s.tabPillY = float(std::max(0, s.activeTab - newTopCount)) * kTabStep;
        s.tabPillAnimT = 1.0f;
    }

    s.drag.candidate = false;
    s.drag.active = false;
    s.drag.dropping = true;
    s.drag.dropScale = 1.03f;
    s.drag.vdropScale = -1.6f;
    s.drag.dropGlow = 1.0f;
    s.tabAnimActive = true;
    s.needsRedraw = true;
}

void StepTabAnimations(AppState& s, float dt) {
    uint64_t dragExclude = s.drag.active ? s.drag.tabId : 0;
    int otherTop = CountTopApps(s, dragExclude);
    int dockSlots = otherTop + ((s.drag.active && s.drag.inDock) ? 1 : 0);

    DockLayout dl = ComputeDockLayout(s, dockSlots);
    bool moving = false;

    StepSpring(s.dockAnimH, s.dockAnimVH, dl.targetDockH, 28.0f, 0.90f, dt);
    if (std::fabs(s.dockAnimH - dl.targetDockH) < 0.05f && std::fabs(s.dockAnimVH) < 0.5f) {
        s.dockAnimH = dl.targetDockH;
        s.dockAnimVH = 0.0f;
    } else {
        moving = true;
    }
    dl.regStartY = kTabStartY + s.dockAnimH;

    float targetPillAlpha = (!s.drag.active && s.activeTab >= 0 && s.activeTab < int(s.tabs.size()) && !s.tabs[s.activeTab].isTopApp) ? 1.0f : 0.0f;
    if (std::fabs(s.tabPillAlpha - targetPillAlpha) > 0.005f) {
        float rate = 1.0f - std::exp(-20.0f * dt);
        s.tabPillAlpha += (targetPillAlpha - s.tabPillAlpha) * rate;
        moving = true;
    } else {
        s.tabPillAlpha = targetPillAlpha;
    }

    float sideOriginX = s.sidebarW - s.sidebarExpandedW;
    float tabX = sideOriginX + kSidebarPad;
    float tabW = std::max(40.0f, s.sidebarExpandedW - kSidebarPad * 2.0f);
    int topSlotIdx = 0;
    int regSlotIdx = 0;
    RectF dropTargetRect = {};
    float dropScrollAdj = 0.0f;

    for (int i = 0; i < int(s.tabs.size()); ++i) {
        const auto& tab = s.tabs[i];
        if (s.drag.active && tab.id == s.drag.tabId) continue;

        float tx = 0.0f, ty = 0.0f, tw = tabW;
        if (tab.isTopApp) {
            if (s.drag.active && s.drag.inDock && topSlotIdx == s.drag.targetSlot) ++topSlotIdx;
            RectF sr = GetTopAppSlotRect(dl, topSlotIdx++);
            tx = sr.x;
            ty = sr.y;
            tw = sr.w;
            if (s.drag.dropping && tab.id == s.drag.tabId) dropTargetRect = sr;
        } else {
            if (s.drag.active && !s.drag.inDock && regSlotIdx == s.drag.targetSlot) ++regSlotIdx;
            tx = tabX;
            ty = dl.regStartY + float(regSlotIdx++) * kTabStep;
            tw = tabW;
            if (s.drag.dropping && tab.id == s.drag.tabId) {
                dropTargetRect = {tx, ty - s.sidebarScrollY, tabW, kTabH};
                dropScrollAdj = s.sidebarScrollY;
            }
        }

        auto& vis = s.tabVis[tab.id];
        if (!vis.init) {
            vis.x = tx;
            vis.y = ty;
            vis.w = tw;
            vis.vx = vis.vy = vis.vw = 0.0f;
            vis.scale = 1.0f;
            vis.vscale = 0.0f;
            vis.glow = 0.0f;
            vis.init = true;
        } else if (!s.drag.dropping || tab.id != s.drag.tabId) {
            if (s.draggingSplitter || s.sidebarAnimating) {
                vis.x = tx;
                vis.w = tw;
                vis.vx = 0.0f;
                vis.vw = 0.0f;
            }
            StepSpring(vis.x, vis.vx, tx, 28.0f, 0.88f, dt);
            StepSpring(vis.y, vis.vy, ty, 28.0f, 0.88f, dt);
            StepSpring(vis.w, vis.vw, tw, 28.0f, 0.88f, dt);
            if (std::fabs(vis.x - tx) > 0.06f || std::fabs(vis.y - ty) > 0.06f ||
                std::fabs(vis.w - tw) > 0.06f ||
                std::fabs(vis.vx) > 0.8f || std::fabs(vis.vy) > 0.8f || std::fabs(vis.vw) > 0.8f) {
                moving = true;
            } else {
                vis.x = tx;
                vis.y = ty;
                vis.w = tw;
                vis.vx = vis.vy = vis.vw = 0.0f;
            }
            if (vis.glow > 0.005f) {
                vis.glow = std::max(0.0f, vis.glow - dt * 5.2f);
                moving = true;
            } else {
                vis.glow = 0.0f;
            }
        }
    }

    if (s.drag.active) {
        moving = true;
        UpdateDragTarget(s);
        if (!s.drag.inDock) {
            float listTop = std::max(kTopbarH, dl.regStartY - 2.0f);
            float listBot = s.gfx.HeightDip() - kSidebarBottomPad;
            const float edge = 44.0f;
            float dir = 0.0f;
            float k = 0.0f;
            if (s.mouseY < listTop + edge) {
                k = std::clamp((listTop + edge - s.mouseY) / edge, 0.0f, 1.0f);
                dir = -1.0f;
            } else if (s.mouseY > listBot - edge) {
                k = std::clamp((s.mouseY - (listBot - edge)) / edge, 0.0f, 1.0f);
                dir = 1.0f;
            }
            if (dir != 0.0f && MaxSidebarScroll(s) > 0.5f) {
                float speed = 90.0f * k + 620.0f * k * k;
                s.sidebarScrollTarget = std::clamp(s.sidebarScrollTarget + dir * speed * dt, 0.0f, MaxSidebarScroll(s));
                s.sidebarScrollY = s.sidebarScrollTarget;
                s.scrollIdle = 0.0f;
            }
        }
        float targetMorph = s.drag.inDock ? 1.0f : 0.0f;
        StepSpring(s.drag.morph, s.drag.vmorph, targetMorph, 30.0f, 0.88f, dt);
        StepSpring(s.drag.lift, s.drag.vlift, 1.0f, 30.0f, 0.85f, dt);

        float targetW = s.drag.inDock ? dl.tileW : tabW;
        StepSpring(s.drag.floatW, s.drag.vw, targetW, 30.0f, 0.88f, dt);

        float curW = s.drag.floatW;
        float curH = kTabH + (dl.tileH - kTabH) * s.drag.morph;
        float rowTargetX = std::clamp(s.mouseX - s.drag.grabOffX, tabX - 10.0f, tabX + 10.0f);
        float dockTargetX = s.mouseX - curW * 0.5f;
        float targetX = rowTargetX + (dockTargetX - rowTargetX) * s.drag.morph;
        float targetY = s.mouseY - (s.drag.grabOffY + (curH * 0.5f - s.drag.grabOffY) * s.drag.morph);

        StepSpring(s.drag.floatX, s.drag.vx, targetX, 38.0f, 0.92f, dt);
        StepSpring(s.drag.floatY, s.drag.vy, targetY, 38.0f, 0.92f, dt);
    } else if (s.drag.dropping) {
        int idx = FindTabIndexById(s, s.drag.tabId);
        if (idx < 0) {
            s.drag.dropping = false;
        } else {
            moving = true;
            const auto& tab = s.tabs[idx];
            float targetMorph = tab.isTopApp ? 1.0f : 0.0f;
            StepSpring(s.drag.floatX, s.drag.vx, dropTargetRect.x, 32.0f, 0.84f, dt);
            StepSpring(s.drag.floatY, s.drag.vy, dropTargetRect.y, 32.0f, 0.84f, dt);
            StepSpring(s.drag.floatW, s.drag.vw, dropTargetRect.w, 32.0f, 0.84f, dt);
            StepSpring(s.drag.morph, s.drag.vmorph, targetMorph, 32.0f, 0.86f, dt);
            StepSpring(s.drag.lift, s.drag.vlift, 0.0f, 28.0f, 0.92f, dt);
            StepSpring(s.drag.dropScale, s.drag.vdropScale, 1.0f, 34.0f, 0.72f, dt);
            s.drag.dropGlow = std::max(0.0f, s.drag.dropGlow - dt * 5.0f);

            bool posDone = std::fabs(s.drag.floatX - dropTargetRect.x) < 0.15f &&
                           std::fabs(s.drag.floatY - dropTargetRect.y) < 0.15f &&
                           std::fabs(s.drag.floatW - dropTargetRect.w) < 0.15f &&
                           std::fabs(s.drag.vx) < 1.2f && std::fabs(s.drag.vy) < 1.2f &&
                           std::fabs(s.drag.vw) < 1.2f;
            bool morphDone = std::fabs(s.drag.morph - targetMorph) < 0.01f &&
                             std::fabs(s.drag.dropScale - 1.0f) < 0.004f &&
                             s.drag.dropGlow <= 0.01f;
            if (posDone && morphDone) {
                auto& vis = s.tabVis[tab.id];
                vis.x = dropTargetRect.x;
                vis.y = dropTargetRect.y + dropScrollAdj;
                vis.w = dropTargetRect.w;
                vis.vx = vis.vy = vis.vw = 0.0f;
                vis.glow = 0.0f;
                vis.init = true;
                s.drag = TabDragState{};
            }
        }
    }

    s.tabAnimActive = moving;
}

void RenderUI(AppState& s) {
    if (!s.gfx.IsReady()) return;
    float w = s.gfx.WidthDip();
    float h = s.gfx.HeightDip();
    if (w < 10.0f || h < 10.0f) return;

    float maxSide = MaxSidebarW(w);
    if (s.sidebarExpandedW > maxSide) {
        s.sidebarExpandedW = maxSide;
        if (s.sidebarOpen && !s.sidebarAnimating) s.sidebarW = s.sidebarExpandedW;
    }
    ClampSidebarScroll(s);

    s.gfx.BeginFrame(HexRGBA(0x111111, 255));

    DrawNativeCaptionButtons(s.gfx, w, IsZoomed(s.hwnd) != FALSE, s.active, s.hoverCaption, s.pressedCaption);

    s.btnSidebar = {12.0f, 5.0f, 30.0f, 28.0f};
    DrawTopNavButton(s.gfx, s.btnSidebar, kSvgSidebar, 16.5f, 1.55f, true,
                     s.btnSidebar.Contains(s.mouseX, s.mouseY), !s.sidebarOpen);

    float sideOriginX = s.sidebarW - s.sidebarExpandedW;
    if (s.sidebarW > 52.0f) {
        s.gfx.PushClip(48.0f, 0.0f, std::max(0.0f, s.sidebarW - 48.0f), kTopbarH);
        const auto& cur = s.tabs[s.activeTab];
        bool canBack = cur.loaded && cur.canGoBack;
        bool canFwd = cur.loaded && cur.canGoForward;

        float navRight = sideOriginX + s.sidebarExpandedW - 10.0f;
        s.btnReload = {navRight - 28.0f, 5.0f, 28.0f, 28.0f};
        s.btnForward = {navRight - 58.0f, 5.0f, 28.0f, 28.0f};
        s.btnBack = {navRight - 88.0f, 5.0f, 28.0f, 28.0f};

        DrawTopNavButton(s.gfx, s.btnBack, kSvgBack, 15.5f, 1.7f, canBack, s.btnBack.Contains(s.mouseX, s.mouseY));
        DrawTopNavButton(s.gfx, s.btnForward, kSvgForward, 15.5f, 1.7f, canFwd, s.btnForward.Contains(s.mouseX, s.mouseY));
        DrawTopNavButton(s.gfx, s.btnReload, kSvgReload, 15.0f, 1.65f, cur.loaded, s.btnReload.Contains(s.mouseX, s.mouseY));
        s.gfx.PopClip();
    } else {
        s.btnBack = s.btnForward = s.btnReload = {};
    }

    s.tabRects.assign(s.tabs.size(), {});
    s.tabCloseRects.assign(s.tabs.size(), {});
    s.btnClear = {};
    s.clearZone = {};
    s.scrollTrack = {};
    s.scrollThumb = {};
    s.clearHoverTarget = s.clearing || s.clearRevealed;
    s.clearInZone = false;
    if (s.sidebarW > kSidebarCollapsedW + 2.0f) {
        uint64_t dragExclude = s.drag.active ? s.drag.tabId : 0;
        int otherTop = CountTopApps(s, dragExclude);
        int dockSlots = otherTop + ((s.drag.active && s.drag.inDock) ? 1 : 0);
        DockLayout dl = ComputeDockLayout(s, dockSlots);

        bool allowHover = !s.draggingSplitter && !s.drag.active && !s.clearing &&
                          s.mouseX < s.sidebarW - 5.0f &&
                          s.mouseY >= kTopbarH && s.mouseY <= h - kSidebarBottomPad;

        if (s.dockAnimH > 2.0f) {
            s.gfx.PushClip(0.0f, kTopbarH, s.sidebarW, std::max(0.0f, dl.regStartY - kTopbarH));

            int topSlot = 0;
            for (int i = 0; i < int(s.tabs.size()); ++i) {
                const auto& tab = s.tabs[i];
                if (!tab.isTopApp) continue;
                if ((s.drag.active || s.drag.dropping) && tab.id == s.drag.tabId) {
                    if (s.drag.active) continue;
                    if (s.drag.dropping) {
                        if (s.drag.active && s.drag.inDock && topSlot == s.drag.targetSlot) ++topSlot;
                        s.tabRects[i] = GetTopAppSlotRect(dl, topSlot++);
                        continue;
                    }
                }
                if (s.drag.active && s.drag.inDock && topSlot == s.drag.targetSlot) ++topSlot;
                RectF sr = GetTopAppSlotRect(dl, topSlot++);
                auto vit = s.tabVis.find(tab.id);
                if (vit != s.tabVis.end() && vit->second.init) {
                    sr.x = vit->second.x;
                    sr.y = vit->second.y;
                    sr.w = std::max(24.0f, vit->second.w);
                    RectF want = GetTopAppSlotRect(dl, topSlot - 1);
                    if (!s.drag.dropping &&
                        (std::fabs(vit->second.x - want.x) > 0.06f || std::fabs(vit->second.w - want.w) > 0.06f)) {
                        s.tabAnimActive = true;
                    }
                }
                s.tabRects[i] = sr;

                bool isAct = (i == s.activeTab);
                bool isHov = allowHover && sr.Contains(s.mouseX, s.mouseY);
                uint32_t fill = isAct ? HexRGBA(0x262629, 255)
                              : isHov ? HexRGBA(0x212124, 255)
                                      : HexRGBA(0x1A1A1C, 255);
                uint32_t border = isAct ? HexRGBA(0x38383E, 255)
                                : isHov ? HexRGBA(0x2E2E33, 255)
                                        : HexRGBA(0x242427, 255);
                s.gfx.DrawSquircle(sr.x, sr.y, sr.w, sr.h, 12.0f, fill, border, 1.0f);

                float icoSz = 20.0f;
                float ix = sr.x + (sr.w - icoSz) * 0.5f;
                float iy = sr.y + (sr.h - icoSz) * 0.5f;
                uint32_t fbCol = (isAct || isHov) ? HexRGBA(0xC8C8CE, 255) : HexRGBA(0x76767C, 255);
                DrawTabFaviconOrFallback(s, tab, ix, iy, icoSz, 5.0f, fbCol);
            }

            if (s.dockAnimH > 18.0f) {
                float divY = dl.regStartY - 11.0f;
                float lineX0 = dl.dockX;
                float lineX1 = dl.dockX + dl.dockW;
                bool clearAvail = CountRegularTabs(s) > 0 && !s.drag.active && !s.drag.dropping &&
                                  !s.draggingSplitter && !s.sidebarAnimating &&
                                  s.dockAnimH >= dl.targetDockH - 1.0f;
                float labelSz = 11.5f;
                float iconSz = 12.0f;
                float textW = s.gfx.MeasureTextWidth(L"Clear", labelSz, FontWeight::Regular);
                float iconGap = 4.5f;
                float lineGap = 6.0f;
                float clearW = iconSz + iconGap + textW;
                float hitH = 20.0f;
                if (clearAvail) {
                    s.clearZone = {lineX0, divY - 10.0f, dl.dockW, 20.0f};
                    float zp = s.clearRevealed ? 4.0f : 0.0f;
                    RectF zt = {s.clearZone.x, s.clearZone.y - zp, s.clearZone.w, s.clearZone.h + zp * 2.0f};
                    s.clearInZone = zt.Contains(s.mouseX, s.mouseY) && s.mouseX < s.sidebarW - 5.0f;
                }
                float e = std::clamp(s.clearHoverT, 0.0f, 1.0f);
                RectF pr = {lineX1 - clearW - lineGap, divY - hitH * 0.5f, clearW + lineGap, hitH};
                bool ph = clearAvail && !s.clearing && e > 0.4f &&
                          s.mouseX < s.sidebarW - 5.0f && pr.Contains(s.mouseX, s.mouseY);
                float lineEnd = lineX1 - (clearW + lineGap) * e;
                uint32_t lineCol = ph ? HexRGBA(0x323238, 255) : HexRGBA(0x202023, 255);
                s.gfx.DrawLine(lineX0, divY, lineEnd, divY, 1.0f, lineCol);

                if (s.clearing) {
                    float ct = std::clamp(s.clearT, 0.0f, 1.0f);
                    float te = 1.0f - (1.0f - ct) * (1.0f - ct);
                    float segLen = 46.0f;
                    float pos = lineX1 - (lineX1 - lineX0 + segLen) * te;
                    float sx0 = std::max(lineX0, pos);
                    float sx1 = std::min(lineEnd, pos + segLen);
                    float fade = std::sin(ct * 3.14159265f);
                    if (sx1 > sx0 + 0.5f && fade > 0.01f) {
                        s.gfx.DrawLine(sx0, divY, sx1, divY, 1.0f, HexRGBA(0x56565E, uint8_t(std::roundf(fade * 255.0f))));
                    }
                }

                float contentX = lineEnd + lineGap;
                if (contentX < lineX1 - 0.25f) {
                    uint32_t col = s.clearing ? HexRGBA(0xE8E8EC, 255)
                                 : ph ? HexRGBA(0xC8C8CE, 255)
                                      : HexRGBA(0x626268, 255);
                    float arrowDy = 0.0f;
                    float arrowA = 1.0f;
                    if (s.clearing) {
                        float ct = std::clamp(s.clearT, 0.0f, 1.0f);
                        if (ct < 0.5f) {
                            float u = ct / 0.5f;
                            arrowDy = 11.0f * u * u;
                            arrowA = 1.0f - u;
                        } else {
                            float u = (ct - 0.5f) / 0.5f;
                            float iu = 1.0f - u;
                            arrowDy = -11.0f * iu * iu;
                            arrowA = u;
                        }
                    }
                    s.gfx.PushClip(lineX0, divY - hitH * 0.5f, dl.dockW, hitH);
                    s.gfx.DrawSvg(kSvgClear, 24.0f, contentX, divY - iconSz * 0.5f + arrowDy, iconSz, 1.45f, FadeColor(col, arrowA));
                    s.gfx.DrawText(L"Clear", contentX + iconSz + iconGap, divY - hitH * 0.5f, 10000.0f, hitH,
                                   labelSz, col, FontWeight::Regular);
                    s.gfx.PopClip();
                    if (clearAvail && e > 0.6f) s.btnClear = pr;
                }
            }
            s.gfx.PopClip();
        }

        float regClipTop = std::max(kTopbarH, dl.regStartY - 2.0f);
        s.listClipTop = regClipTop;
        float listClipH = std::max(0.0f, h - regClipTop - kSidebarBottomPad);
        s.gfx.PushClip(0.0f, regClipTop, s.sidebarW, listClipH);

        float tabX = sideOriginX + kSidebarPad;
        float tabW = std::max(40.0f, s.sidebarExpandedW - kSidebarPad * 2.0f);
        float baseTabY = dl.regStartY - s.sidebarScrollY;

        int regCount = CountRegularTabs(s, dragExclude);
        int regSlotsTotal = regCount + ((s.drag.active && !s.drag.inDock) ? 1 : 0);

        int regSlot = 0;
        for (int i = 0; i < int(s.tabs.size()); ++i) {
            const auto& tab = s.tabs[i];
            if (tab.isTopApp) continue;
            if ((s.drag.active || s.drag.dropping) && tab.id == s.drag.tabId) {
                if (s.drag.active) continue;
            }
            if (s.drag.active && !s.drag.inDock && regSlot == s.drag.targetSlot) ++regSlot;

            float ry = baseTabY + float(regSlot++) * kTabStep;
            auto vit = s.tabVis.find(tab.id);
            if (vit != s.tabVis.end() && vit->second.init) {
                ry = vit->second.y - s.sidebarScrollY;
            }
            RectF tr = {tabX, ry, tabW, kTabH};
            s.tabRects[i] = tr;
            s.tabCloseRects[i] = {tr.x + tr.w - 28.0f, tr.y + (tr.h - 22.0f) * 0.5f, 22.0f, 22.0f};

            if ((s.drag.dropping && tab.id == s.drag.tabId)) continue;
            if (tr.y + tr.h < regClipTop || tr.y > h - kSidebarBottomPad) continue;
            bool isHov = allowHover && tr.Contains(s.mouseX, s.mouseY);
            if (isHov && (i != s.activeTab || s.tabPillMode != PillAnimMode::None)) {
                s.gfx.DrawSquircle(tr.x, tr.y, tr.w, tr.h, 11.5f, HexRGBA(0x1C1C1C, 255));
            }
        }

        float pillFx = 1.0f;
        if (s.clearing && s.activeTab >= 0 && s.activeTab < int(s.tabs.size()) && !s.tabs[s.activeTab].isTopApp) {
            pillFx = 1.0f - ClearExitProgress(s, std::max(0, s.activeTab - CountTopApps(s)), regCount);
        }
        float pillX = tabX - 16.0f * (1.0f - pillFx);
        if (s.tabPillAlpha > 0.01f) {
            uint8_t pillA = uint8_t(std::roundf(s.tabPillAlpha * pillFx * 255.0f));
            if (s.tabPillMode == PillAnimMode::FarJump) {
                float t = s.tabPillAnimT;
                float ghostFade = std::clamp(1.0f - t / 0.45f, 0.0f, 1.0f);
                ghostFade *= ghostFade;
                if (ghostFade > 0.01f) {
                    float gy = baseTabY + s.tabPillGhostY + s.tabPillGhostDir * 14.0f * (1.0f - ghostFade);
                    s.gfx.DrawSquircle(pillX, gy, tabW, kTabH, 11.5f,
                                       HexRGBA(0x262626, uint8_t(ghostFade * pillA)));
                }
                float inFade = std::clamp(t / 0.55f, 0.0f, 1.0f);
                float inv = 1.0f - inFade;
                inFade = 1.0f - inv * inv;
                s.gfx.DrawSquircle(pillX, baseTabY + s.tabPillY, tabW, kTabH, 11.5f,
                                   HexRGBA(0x262626, uint8_t(inFade * pillA)));
            } else {
                s.gfx.DrawSquircle(pillX, baseTabY + s.tabPillY, tabW, kTabH, 11.5f,
                                   HexRGBA(0x262626, pillA));
            }
        }

        int topCountAll = CountTopApps(s);
        for (int i = 0; i < int(s.tabs.size()); ++i) {
            const auto& tab = s.tabs[i];
            if (tab.isTopApp) continue;
            if ((s.drag.active || s.drag.dropping) && tab.id == s.drag.tabId) continue;

            int regIdxFx = std::max(0, i - topCountAll);
            float ex = ClearExitProgress(s, regIdxFx, regCount);
            float fa = 1.0f - ex;
            if (fa <= 0.01f) continue;
            RectF tr = s.tabRects[i];
            tr.x -= 16.0f * ex;
            if (tr.y + tr.h < regClipTop || tr.y > h - kSidebarBottomPad) continue;

            bool isAct = (i == s.activeTab);
            bool isHov = allowHover && tr.Contains(s.mouseX, s.mouseY);
            int regIdx = std::max(0, i - topCountAll);
            float prox = 0.0f;
            if (!s.drag.active && s.tabPillAlpha > 0.05f) {
                if (s.tabPillMode == PillAnimMode::FarJump) {
                    prox = isAct ? std::clamp(s.tabPillAnimT / 0.55f, 0.0f, 1.0f) : 0.0f;
                } else {
                    prox = std::clamp(1.0f - std::fabs(s.tabPillY - float(regIdx) * kTabStep) / kTabStep, 0.0f, 1.0f);
                }
                prox *= s.tabPillAlpha;
            }

            uint32_t baseCol = isHov ? HexRGBA(0xCCCCCC, 255) : HexRGBA(0x8E8E8E, 255);
            uint32_t textCol = FadeColor(LerpColor(baseCol, HexRGBA(0xF2F2F2, 255), prox), fa);

            float textX = tr.x + 14.0f;
            if (tab.loaded) {
                float iconSize = 16.0f;
                float iconX = tr.x + 11.0f;
                float iconY = tr.y + (tr.h - iconSize) * 0.5f;
                DrawTabFaviconOrFallback(s, tab, iconX, iconY, iconSize, 4.0f,
                                         LerpColor(HexRGBA(0x666666, 255), HexRGBA(0xB0B0B0, 255), prox),
                                         uint8_t(std::roundf(fa * 255.0f)));
                textX = tr.x + 35.0f;
            }

            float labelRightPad = (isHov || (isAct && s.tabs.size() > 1)) ? 32.0f : 14.0f;
            float clipW = std::max(10.0f, (tr.x + tr.w - labelRightPad) - textX);
            s.gfx.PushClip(textX, tr.y, clipW, tr.h);
            s.gfx.DrawText(tab.title, textX, tr.y, 10000.0f, tr.h,
                           13.5f, textCol, (isAct || prox > 0.5f) ? FontWeight::Medium : FontWeight::Regular);
            s.gfx.PopClip();

            RectF cr = s.tabCloseRects[i];
            cr.x -= 16.0f * ex;
            if (isHov || (isAct && s.tabs.size() > 1)) {
                bool ch = allowHover && cr.Contains(s.mouseX, s.mouseY);
                if (ch) s.gfx.DrawSquircle(cr.x, cr.y, cr.w, cr.h, 7.5f, HexRGBA(0x333333, 255));
                s.gfx.DrawSvg(kSvgClose, 24.0f, cr.x + 5.0f, cr.y + 5.0f, 12.0f, 1.7f,
                              FadeColor(ch ? HexRGBA(0xF2F2F2, 255) : HexRGBA(0x7A7A7A, 255), fa));
            }
        }

        float clearEase = 0.0f;
        if (s.clearing) {
            float u = 1.0f - std::clamp(s.clearT, 0.0f, 1.0f);
            clearEase = 1.0f - u * u * u;
        }
        float newY = baseTabY + float(regSlotsTotal) * (1.0f - clearEase) * kTabStep;
        s.btnNewTab = {tabX, newY, tabW, kTabH};
        bool nh = allowHover && s.btnNewTab.Contains(s.mouseX, s.mouseY);
        if (nh) s.gfx.DrawSquircle(s.btnNewTab.x, s.btnNewTab.y, s.btnNewTab.w, s.btnNewTab.h, 11.5f, HexRGBA(0x1C1C1C, 255));
        uint32_t ncol = nh ? HexRGBA(0xCCCCCC, 255) : HexRGBA(0x8E8E8E, 255);
        s.gfx.DrawSvg(kSvgPlus, 24.0f, s.btnNewTab.x + 10.5f, s.btnNewTab.y + (s.btnNewTab.h - 17.0f) * 0.5f, 17.0f, 1.7f, ncol);
        s.gfx.PushClip(s.btnNewTab.x + 35.0f, s.btnNewTab.y, std::max(10.0f, s.btnNewTab.w - 42.0f), s.btnNewTab.h);
        s.gfx.DrawText(L"New tab", s.btnNewTab.x + 35.0f, s.btnNewTab.y, 10000.0f, s.btnNewTab.h,
                       13.5f, ncol, FontWeight::Regular);
        s.gfx.PopClip();
        {
            float nTop = std::max(s.btnNewTab.y, regClipTop);
            float nBot = std::min(s.btnNewTab.y + s.btnNewTab.h, h - kSidebarBottomPad);
            if (nBot > nTop) {
                s.btnNewTab.y = nTop;
                s.btnNewTab.h = nBot - nTop;
            } else {
                s.btnNewTab = {};
            }
        }

        float maxScr = MaxSidebarScroll(s);
        if (s.scrollbarAlpha > 0.01f && maxScr > 0.5f && s.sidebarW > kSidebarCollapsedW + 40.0f) {
            float trackY = regClipTop + 4.0f;
            float trackH = std::max(20.0f, listClipH - 8.0f);
            float contentH = listClipH + maxScr;
            float thumbH = std::clamp(trackH * listClipH / contentH, 32.0f, trackH);
            float ratio = std::clamp(s.sidebarScrollY / maxScr, 0.0f, 1.0f);
            float thumbY = trackY + (trackH - thumbH) * ratio;
            float zoneX = s.sidebarW - 12.0f;
            s.scrollTrack = {zoneX, trackY, 7.0f, trackH};
            s.scrollThumb = {zoneX, thumbY, 7.0f, thumbH};
            bool thumbHot = s.draggingScrollbar ||
                            (s.scrollbarAlpha > 0.3f && !s.drag.active && s.scrollThumb.Contains(s.mouseX, s.mouseY));
            float bw = thumbHot ? 4.0f : 3.0f;
            uint32_t base = s.draggingScrollbar ? HexRGBA(0x7A7A84, 255)
                          : thumbHot ? HexRGBA(0x5E5E68, 255)
                                     : HexRGBA(0x44444B, 255);
            s.gfx.DrawSquircle(s.sidebarW - 8.5f - bw * 0.5f, thumbY, bw, thumbH, bw * 0.5f,
                               FadeColor(base, s.scrollbarAlpha));
        }

        s.gfx.PopClip();

        if (s.drag.active || s.drag.dropping) {
            int idx = FindTabIndexById(s, s.drag.tabId);
            if (idx >= 0) {
                const auto& dtab = s.tabs[idx];
                float m = std::clamp(s.drag.morph, 0.0f, 1.0f);
                float baseW = std::max(24.0f, s.drag.floatW);
                float baseH = kTabH + (dl.tileH - kTabH) * m;
                float sc = s.drag.active ? (1.0f + 0.03f * s.drag.lift) : s.drag.dropScale;
                float fw = baseW * sc;
                float fh = baseH * sc;
                float fx = s.drag.floatX - (fw - baseW) * 0.5f;
                float fy = s.drag.floatY - (fh - baseH) * 0.5f;
                float rad = 11.5f + 0.5f * m;

                s.gfx.PushClip(0.0f, kTopbarH, s.sidebarW + 8.0f, std::max(0.0f, h - kTopbarH - kSidebarBottomPad));
                float shadowA = s.drag.active ? (0.48f * s.drag.lift) : (0.48f * std::clamp(s.drag.lift, 0.0f, 1.0f));
                if (shadowA > 0.02f) {
                    s.gfx.DrawShadow(fx - 3.0f, fy + 4.0f, fw + 6.0f, fh + 6.0f, rad,
                                     16.0f, HexRGBA(0x000000, uint8_t(shadowA * 255.0f)));
                }

                uint32_t baseFill = HexRGBA(0x28282C, 255);
                uint32_t baseBorder = LerpColor(HexRGBA(0x36363C, 255), HexRGBA(0x52525C, 255),
                                                s.drag.active ? 0.35f : s.drag.dropGlow);
                s.gfx.DrawSquircle(fx, fy, fw, fh, rad, baseFill, baseBorder, 1.0f);

                bool hasIcon = dtab.loaded;
                float icoSz = (16.0f + 4.0f * m) * sc;
                float rowIcoX = fx + 11.0f * sc;
                float dockIcoX = fx + (fw - icoSz) * 0.5f;
                float ix = rowIcoX + (dockIcoX - rowIcoX) * m;
                float iy = fy + (fh - icoSz) * 0.5f;
                uint8_t icoAlpha = hasIcon
                    ? 255
                    : uint8_t(std::clamp((m - 0.45f) / 0.40f, 0.0f, 1.0f) * 255.0f);
                DrawTabFaviconOrFallback(s, dtab, ix, iy, icoSz, 4.0f + m, HexRGBA(0xD0D0D6, 255), icoAlpha);

                float textAlpha = hasIcon
                    ? std::clamp(1.0f - m * 2.3f, 0.0f, 1.0f)
                    : std::clamp(1.0f - m / 0.35f, 0.0f, 1.0f);
                if (textAlpha > 0.02f) {
                    float tx = hasIcon ? (fx + 35.0f * sc) : (fx + 14.0f * sc);
                    float tw = std::max(6.0f, (fx + fw - 14.0f) - tx);
                    s.gfx.PushClip(tx, fy, tw, fh);
                    s.gfx.DrawText(dtab.title, tx, fy, 10000.0f, fh, 13.5f,
                                   RGBA(0xF2, 0xF2, 0xF5, uint8_t(textAlpha * 255.0f)), FontWeight::Medium);
                    s.gfx.PopClip();
                }
                s.gfx.PopClip();
            }
        }

        s.gfx.PushClip(0.0f, h - kSidebarBottomPad, s.sidebarW, kSidebarBottomPad);
        s.btnBookmark = {sideOriginX + 12.0f, h - 42.0f, 30.0f, 30.0f};
        bool bh = !s.draggingSplitter && s.mouseX < s.sidebarW - 5.0f && s.btnBookmark.Contains(s.mouseX, s.mouseY);
        if (bh) s.gfx.DrawSquircle(s.btnBookmark.x, s.btnBookmark.y, s.btnBookmark.w, s.btnBookmark.h, 9.0f, HexRGBA(0x1E1E1E, 255));
        s.gfx.DrawSvg(kSvgBookmark, 24.0f, s.btnBookmark.x + 7.0f, s.btnBookmark.y + 7.0f, 16.0f, 1.55f,
                      bh ? HexRGBA(0xD0D0D0, 255) : HexRGBA(0x686868, 255));

        s.gfx.PopClip();
    } else {
        s.btnNewTab = {};
        s.btnBookmark = {};
    }

    RectF card = GetCardRect(s);
    float cardX = card.x;
    float cardY = card.y;
    float cardW = card.w;
    float cardH = card.h;

    const auto& active = s.tabs[s.activeTab];
    bool splitterActive = s.draggingSplitter || IsOnSplitter(s, s.mouseX, s.mouseY);

    uint32_t cardFill = HexRGBA(0x1B1B1B, 255);
    s.gfx.DrawSquircle(cardX, cardY, cardW, cardH, 13.0f, cardFill, HexRGBA(0x242424, 255), 1.0f);

    if (s.quickSearchOpen && s.quickSearchBgId != 0 && !s.quickSearchBgRgba.empty()) {
        s.gfx.PushClip(cardX + 1.0f, cardY + 1.0f, std::max(0.0f, cardW - 2.0f), std::max(0.0f, cardH - 2.0f));
        s.gfx.DrawImage(s.quickSearchBgId, s.quickSearchBgRgba.data(),
                        s.quickSearchBgW, s.quickSearchBgH,
                        cardX + 1.0f, cardY + 1.0f, std::max(1.0f, cardW - 2.0f), std::max(1.0f, cardH - 2.0f),
                        12.0f * 1.15f, RGBA(185, 185, 190, 255));
        s.gfx.PopClip();
        s.gfx.DrawSquircle(cardX, cardY, cardW, cardH, 13.0f, 0, HexRGBA(0x242424, 255), 1.0f);
    }

    s.suggestionRects.clear();
    if (!active.loaded || s.quickSearchOpen) {
        s.gfx.PushClip(cardX, cardY, cardW, cardH);
        constexpr float kUrlFont = 15.0f;
        constexpr float kCardRadius = 14.5f;
        constexpr float kDropPad = 6.0f;
        constexpr float kRowH = 36.0f;
        constexpr float kInnerRadius = 8.5f;

        float boxW = std::min(560.0f, std::max(260.0f, cardW - 96.0f));
        float boxH = 48.0f;
        float boxX = std::roundf(cardX + (cardW - boxW) * 0.5f);
        float boxY = std::roundf(cardY + (cardH - boxH) * 0.36f);
        s.urlBox = {boxX, boxY, boxW, boxH};

        bool showSuggestions = s.addressFocused && !s.suggestions.empty() && !TrimWhitespace(s.addressInput).empty();
        int maxRows = showSuggestions
            ? std::min(int(s.suggestions.size()), std::max(0, int((cardY + cardH - 16.0f - (boxY + boxH + 13.0f)) / kRowH)))
            : 0;
        if (maxRows <= 0) showSuggestions = false;

        float totalCardH = boxH + (showSuggestions ? (1.0f + kDropPad * 2.0f + float(maxRows) * kRowH) : 0.0f);
        bool boxHov = !s.draggingSplitter && RectF{boxX, boxY, boxW, totalCardH}.Contains(s.mouseX, s.mouseY);
        s.gfx.DrawShadow(boxX - 10.0f, boxY + 2.0f, boxW + 20.0f, totalCardH + 8.0f, 20.0f, 76.0f,
                         s.quickSearchOpen ? HexRGBA(0x000000, 140) : HexRGBA(0x2D2D30, 80));

        uint32_t boxFill = s.addressFocused ? HexRGBA(0x202020, 255) : HexRGBA(0x1E1E1E, 255);
        uint32_t boxBorder = s.addressFocused ? HexRGBA(0x343434, 255)
                           : boxHov ? HexRGBA(0x2E2E2E, 255)
                                    : HexRGBA(0x272727, 255);
        s.gfx.DrawSquircle(boxX, boxY, boxW, totalCardH, kCardRadius, boxFill, boxBorder, 1.0f);

        float textPadX = 18.0f;
        float innerW = boxW - textPadX * 2.0f;
        s.textOriginX = boxX + textPadX;

        if (!s.addressInput.empty()) {
            std::wstring before = s.addressInput.substr(0, std::min(s.caretPos, s.addressInput.size()));
            float caretX = s.gfx.MeasureTextWidth(before, kUrlFont, FontWeight::Regular);
            if (caretX - s.textScrollX > innerW - 2.0f) s.textScrollX = caretX - innerW + 2.0f;
            if (caretX - s.textScrollX < 0.0f) s.textScrollX = caretX;
            float totalW = s.gfx.MeasureTextWidth(s.addressInput, kUrlFont, FontWeight::Regular);
            if (totalW <= innerW) s.textScrollX = 0.0f;
        } else {
            s.textScrollX = 0.0f;
        }

        DrawAddressSelection(s, boxY, boxH, s.textOriginX, innerW, 11.0f, 7.5f, kUrlFont);

        s.gfx.PushClip(s.textOriginX, boxY, innerW, boxH);
        if (s.addressInput.empty()) {
            s.gfx.DrawText(L"Enter a web address", s.textOriginX + 1.0f, boxY, innerW, boxH,
                           kUrlFont, HexRGBA(0x6E6E6E, 255), FontWeight::Regular);
            if (s.addressFocused && std::fmod(s.caretBlinkTime, 1.06) < 0.53) {
                s.gfx.DrawSquircle(s.textOriginX, boxY + 13.0f, 1.5f, boxH - 26.0f, 0.75f, HexRGBA(0x0A84FF, 255));
            }
        } else {
            s.gfx.DrawText(s.addressInput, s.textOriginX - s.textScrollX, boxY, 10000.0f, boxH,
                           kUrlFont, HexRGBA(0xECECEC, 255), FontWeight::Regular);
            if (s.addressFocused && std::fmod(s.caretBlinkTime, 1.06) < 0.53) {
                std::wstring before = s.addressInput.substr(0, std::min(s.caretPos, s.addressInput.size()));
                float cx = s.textOriginX - s.textScrollX + s.gfx.MeasureTextWidth(before, kUrlFont, FontWeight::Regular);
                s.gfx.DrawSquircle(cx, boxY + 13.0f, 1.5f, boxH - 26.0f, 0.75f, HexRGBA(0x0A84FF, 255));
            }
        }
        s.gfx.PopClip();

        if (showSuggestions) {
            s.gfx.DrawLine(boxX + 14.0f, boxY + boxH, boxX + boxW - 14.0f, boxY + boxH, 1.0f, HexRGBA(0x2B2B2E, 255));
            float rowStartY = boxY + boxH + 1.0f + kDropPad;
            float rowX = boxX + kDropPad;
            float rowW = boxW - kDropPad * 2.0f;

            for (int i = 0; i < maxRows; ++i) {
                RectF rr = {rowX, rowStartY + float(i) * kRowH, rowW, kRowH};
                s.suggestionRects.push_back(rr);

                bool isSel = (i == s.selectedSuggestion);
                bool isHov = !s.draggingSplitter && rr.Contains(s.mouseX, s.mouseY);
                if (isSel || isHov) {
                    s.gfx.DrawSquircle(rr.x, rr.y, rr.w, rr.h, kInnerRadius,
                                       isSel ? HexRGBA(0x2D2D31, 255) : HexRGBA(0x27272A, 255));
                }

                const auto& item = s.suggestions[i];
                uint32_t icoCol = (isSel || isHov) ? HexRGBA(0xB8B8BE, 255) : HexRGBA(0x74747A, 255);
                s.gfx.DrawSvg(item.isUrl ? kSvgGlobe : kSvgSearch, 24.0f,
                              rr.x + 12.0f, rr.y + (rr.h - 14.0f) * 0.5f, 14.0f, 1.6f, icoCol);

                float hintW = (isSel || isHov) ? 56.0f : 12.0f;
                float textStart = rr.x + 36.0f;
                float textClipW = std::max(10.0f, (rr.x + rr.w - hintW) - textStart);
                uint32_t labelCol = (isSel || isHov) ? HexRGBA(0xF2F2F5, 255) : HexRGBA(0xC6C6CC, 255);

                s.gfx.PushClip(textStart, rr.y, textClipW, rr.h);
                s.gfx.DrawText(item.text, textStart, rr.y, 10000.0f, rr.h,
                               13.8f, labelCol, isSel ? FontWeight::Medium : FontWeight::Regular);
                s.gfx.PopClip();

                if (isSel || isHov) {
                    s.gfx.DrawText(item.isUrl ? L"Open" : L"Search",
                                   rr.x + rr.w - 56.0f, rr.y, 44.0f, rr.h,
                                   11.5f, HexRGBA(0x787880, 255), FontWeight::Regular, TextAlign::Trailing);
                }
            }
        }
        s.gfx.PopClip();
    } else {
        s.urlBox = {};
    }

    if (splitterActive) {
        s.gfx.DrawSquircle(cardX - 1.0f, cardY + 14.0f, 2.0f, std::max(20.0f, cardH - 28.0f), 1.0f,
                           s.draggingSplitter ? HexRGBA(0x4A4A4E, 255) : HexRGBA(0x363638, 255));
    }

    if (!IsZoomed(s.hwnd)) {
        uint32_t winStroke = s.active ? HexRGBA(0x28282B, 255) : HexRGBA(0x1E1E20, 255);
        s.gfx.DrawSquircle(0.0f, 0.0f, w, h, 0.0f, 0, winStroke, 1.0f, 2.0f);
    }

    bool clearWork = s.clearing || s.clearHoverT != (s.clearHoverTarget ? 1.0f : 0.0f) ||
                     (s.clearInZone && !s.clearRevealed) ||
                     (!s.clearInZone && (s.clearRevealed || s.clearIntent > 0.0f));
    if (clearWork) s.clearAnimActive = true;
    if (s.sidebarScrollY != s.sidebarScrollTarget || s.scrollIdle < 0.9f ||
        s.scrollbarAlpha != (ScrollbarWanted(s) ? 1.0f : 0.0f)) {
        s.scrollAnimActive = true;
    }
    s.gfx.EndFrame(true);
}
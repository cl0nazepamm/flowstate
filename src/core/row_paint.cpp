// Draws one row of the parameter panel: the marker and label on the left, the value on the right
// as a number field, a switch or a choice. The shell lays rows out and tells this code where; how
// a row looks is decided here.
#include "core.h"

#include <algorithm>

namespace fscore {

namespace {

COLORREF Mix(COLORREF a, COLORREF b, int percentOfB) {
    const auto channel = [&](int shift) {
        const int x = (a >> shift) & 0xFF, y = (b >> shift) & 0xFF;
        return static_cast<COLORREF>((x * (100 - percentOfB) + y * percentOfB) / 100) << shift;
    };
    return channel(0) | channel(8) | channel(16);
}

void Fill(HDC dc, const RECT& rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

// A filled, outlined shape with rounded ends.
void Pill(HDC dc, const RECT& rect, COLORREF fill, COLORREF outline) {
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, outline);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    const int radius = rect.bottom - rect.top;
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, radius, radius);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(pen);
    DeleteObject(brush);
}

void Frame(HDC dc, const RECT& rect, COLORREF color) {
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, rect.left - 1, rect.top - 1, rect.right + 1, rect.bottom + 1);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

}  // namespace

int PaintRow(const FsRowPaint& p) {
    if (!p.dc || !p.theme) return 0;
    HDC dc = static_cast<HDC>(p.dc);
    const FsTheme& theme = *p.theme;
    const auto px = [&](int design) { return MulDiv(design, theme.unit, 100); };

    const bool hidden = (p.state & kFsPaintHidden) != 0;
    const bool visibilityMode = (p.state & kFsPaintVisibilityMode) != 0;
    const bool favorite = (p.state & kFsPaintFavorite) != 0;
    const bool hot = (p.state & (kFsPaintHover | kFsPaintEditing)) != 0;
    const bool editing = (p.state & kFsPaintEditing) != 0;
    const bool disabled = (p.flags & kFsRowDisabled) != 0;

    const COLORREF labelColor =
        hidden ? RGB(80, 80, 80) : disabled ? Mix(theme.label, theme.background, 55) : theme.label;
    const COLORREF valueColor =
        hidden ? RGB(60, 60, 60) : disabled ? Mix(theme.value, theme.background, 55) : theme.value;

    const int savedDc = SaveDC(dc);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, static_cast<HFONT>(theme.font));

    // ---- marker and label ----
    const bool marker = visibilityMode || favorite;
    if (visibilityMode) {
        SetTextColor(dc, hidden ? RGB(100, 50, 50) : RGB(50, 100, 50));
        TextOutW(dc, p.left, p.top + px(3), hidden ? L"\x25CB" : L"\x25C9", 1);
    } else if (favorite) {
        SetTextColor(dc, theme.accent);
        TextOutW(dc, p.left, p.top + px(3), L"\x2605", 1);
    }
    SetTextColor(dc, labelColor);
    RECT labelRect = {p.left + px(marker ? 14 : 8), p.top, p.fieldLeft - px(6), p.bottom};
    DrawTextW(dc, p.label ? p.label : L"", -1, &labelRect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);

    // ---- value ----
    const RECT field = {p.fieldLeft, p.fieldTop, p.fieldRight, p.fieldBottom};
    const wchar_t* value = p.value ? p.value : L"";

    if (p.kind == kFsRowToggle && !editing) {
        // A switch, right-aligned in the field: the knob sits on the side that is on.
        const int height = std::min<int>(px(14), field.bottom - field.top);
        const int width = px(28);
        const int top = field.top + ((field.bottom - field.top) - height) / 2;
        const RECT track = {field.right - width, top, field.right, top + height};
        const COLORREF trackColor = hidden ? theme.background
                                    : p.on ? (disabled ? Mix(theme.accent, theme.background, 55) : theme.accent)
                                           : theme.field;
        Pill(dc, track, trackColor, hot && !hidden ? theme.accent : p.on ? trackColor : theme.border);
        if (!hidden) {
            const int inset = px(2), knob = height - inset * 2;
            const int left = p.on ? track.right - inset - knob : track.left + inset;
            const RECT knobRect = {left, track.top + inset, left + knob, track.top + inset + knob};
            const COLORREF knobColor = p.on ? RGB(255, 255, 255) : Mix(theme.label, theme.background, 30);
            Pill(dc, knobRect, knobColor, knobColor);
        }
    } else {
        Fill(dc, field, hidden ? theme.background : hot ? theme.fieldHot : theme.field);
        if (!hidden) Frame(dc, field, hot ? theme.accent : theme.border);
        if (!editing && !hidden) {
            SelectObject(dc, static_cast<HFONT>(theme.fontBold));
            SetTextColor(dc, valueColor);
            if (p.kind == kFsRowChoice) {
                // The chosen item, with a mark that the field opens a list.
                RECT arrow = {field.right - px(14), field.top, field.right - px(3), field.bottom};
                RECT text = {field.left + px(6), field.top, arrow.left, field.bottom};
                DrawTextW(dc, value, -1, &text, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
                SetTextColor(dc, Mix(valueColor, theme.background, 35));
                DrawTextW(dc, L"\x25BE", 1, &arrow, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            } else {
                RECT text = field;
                DrawTextW(dc, value, -1, &text, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
        }
    }

    RestoreDC(dc, savedDc);
    return 1;
}

}  // namespace fscore

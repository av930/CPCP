#define _INC_OLE
#include <windows.h>
#undef _INC_OLE
#include <windowsx.h>
#include <commctrl.h>
#include <tchar.h>
#include <shlwapi.h>
#include "General.h"
#include "Memory.h"
#include "String.h"
#include "Data.h"
#include "DarkMode.h"
#include "TileView.h"
#include "gdip.h"

typedef struct {
    DATA_INFO *item;
    ULONG_PTR formats;          /* tile_formats_key() and item->modified when the entry was made: reuse key */
    FILETIME modified;
    TCHAR *text;
    HBITMAP image;
    int image_width;
    int image_height;
    SYSTEMTIME date;
    RECT bounds;
    int kind;
    RECT divider;
    int fit_width, fit_height, fit_dpi;     /* last tile_text_fits() question and its answer */
    BOOL fits;
} TILE_ENTRY;

typedef struct {
    DATA_INFO *item;
    FILETIME modified;
    RECT bounds;
    RECT divider;
    int kind, image_width, image_height, row_top;
} TILE_POSITION;

typedef struct {
    int x1, y1, x2, y2;
    BOOL dotted;
} TILE_LINE;

typedef struct {
    TILE_ENTRY *entries;
    int count;
    int selected;
    int offset;
    int height;
    BOOL favorites;
    BOOL laying_out;
    HFONT font;
    TCHAR keyword[256];
    TILE_POSITION *positions;
    int position_count, layout_width, layout_dpi;
    int left, top, row_height, occupied[2], current_span;
    int *paint_order;
    TILE_LINE *lines;
    int line_count;
    BOOL vertical;
    int *separators, separator_count;
    BOOL samples;
    int *bands;                 /* per history tile: vertical layout = column index, horizontal layout = row (grows downwards) */
} TILE_VIEW;

/* Badge colors, one per category letter of tile_category(); all dark enough for white text. T and R (both text) are blues. */
#define CATEGORY_COUNT 7
static const TCHAR category_letters[CATEGORY_COUNT] = { TEXT('T'), TEXT('R'), TEXT('F'), TEXT('I'), TEXT('A'), TEXT('D'), TEXT('?') };
static const COLORREF category_colors[CATEGORY_COUNT] = {
    RGB(31, 92, 168),       /* T text: blue */
    RGB(14, 136, 166),      /* R rich text: teal blue */
    RGB(202, 104, 22),      /* F file: orange */
    RGB(40, 150, 84),       /* I image: green */
    RGB(110, 62, 152),      /* A audio: purple */
    RGB(160, 38, 52),       /* D device: dark red */
    RGB(64, 64, 64)         /* ? unknown: dark gray */
};

static int tile_category_index(TCHAR letter)
{
    int index;
    for (index = 0; index < CATEGORY_COUNT; index++) {
        if (category_letters[index] == letter) return index;
    }
    return CATEGORY_COUNT - 1;
}

static int tile_scale(HWND window, int value)
{
    return MulDiv(value, GetDpiForWindow(window), 96);
}

static TCHAR tile_category(const DATA_INFO *item)
{
    const int priorities[] = { 0, 2, 3, 4, 6, 5, 1 };
    const TCHAR *letters = TEXT("?TRIFAD");
    const DATA_INFO *format;
    BOOL has_text = FALSE;
    int category = 0;
    /* Same rule as tile_preview: a clip with a text format is a text clip; the metafile or bitmap an app adds
       beside the text (OneNote, Office, ...) is only its rendering and must not make the clip an image. */
    for (format = item->child; format != NULL; format = format->next) {
        if (format->format == CF_TEXT || format->format == CF_UNICODETEXT || format->format == CF_OEMTEXT) has_text = TRUE;
    }

    for (format = item->child; format != NULL; format = format->next) {
        const TCHAR *name = format->format_name;
        int candidate = 0;
        switch (format->format) {
        case CF_TEXT: case CF_UNICODETEXT: case CF_OEMTEXT:
            candidate = 1;
            break;
        case CF_BITMAP: case CF_DIB: case CF_DIBV5: case CF_TIFF: case CF_PALETTE:
        case CF_ENHMETAFILE: case CF_METAFILEPICT:
            candidate = 3;
            break;
        case CF_HDROP:
            candidate = 4;
            break;
        case CF_WAVE: case CF_RIFF:
            candidate = 5;
            break;
        case CF_DSPBITMAP: case CF_DSPENHMETAFILE: case CF_DSPMETAFILEPICT:
        case CF_DSPTEXT: case CF_OWNERDISPLAY:
            candidate = 6;
            break;
        }
        if (!candidate && name != NULL) {
            if (!lstrcmpi(name, TEXT("FileName")) || !lstrcmpi(name, TEXT("FileNameW")) ||
                StrStrI(name, TEXT("FileGroupDescriptor")) || !lstrcmpi(name, TEXT("FileContents")) ||
                !lstrcmpi(name, TEXT("Shell IDList Array"))) candidate = 4;
            else if (StrStrI(name, TEXT("audio/"))) candidate = 5;
            else if (!lstrcmpi(name, TEXT("PNG")) || !lstrcmpi(name, TEXT("JFIF")) ||
                !lstrcmpi(name, TEXT("JPEG")) || !lstrcmpi(name, TEXT("GIF")) ||
                !lstrcmpi(name, TEXT("TIFF")) || StrStrI(name, TEXT("image/"))) candidate = 3;
            else if (!lstrcmpi(name, TEXT("Rich Text Format")) || StrStrI(name, TEXT("text/rtf")) ||
                StrStrI(name, TEXT("text/html")) || !lstrcmpi(name, TEXT("HTML Format"))) candidate = 2;
        }
        if (has_text && candidate == 3) continue;
        if (priorities[candidate] > priorities[category]) category = candidate;
    }
    return letters[category];
}

static HBITMAP tile_preview(HWND window, DATA_INFO *item, int *image_width, int *image_height)
{
    DATA_INFO *format;
    BITMAP bitmap;
    const BYTE *bytes = NULL;
    const BITMAPINFOHEADER *header = NULL;
    SIZE_T size, offset = 0;
    ULONGLONG stride;
    DWORD colors;
    int width = 0, height = 0, preview_width, preview_height;
    HDC context, destination, source;
    HBITMAP preview, old_preview, old_source;
    BOOL drawn;
    for (format = item->child; format != NULL; format = format->next) {
        if (format->format == CF_UNICODETEXT || format->format == CF_TEXT || format->format == CF_OEMTEXT) {
            return NULL;
        }
    }
    for (format = item->child; format != NULL; format = format->next) {
        if (format->data == NULL) continue;
        if (format->format == CF_BITMAP) {
            if (!GetObject(format->data, sizeof(bitmap), &bitmap)) continue;
            width = bitmap.bmWidth;
            height = bitmap.bmHeight;
            break;
        }
        if (format->format == CF_TIFF || (format->format_name &&
            (!lstrcmpi(format->format_name, TEXT("PNG")) || !lstrcmpi(format->format_name, TEXT("JFIF")) ||
             !lstrcmpi(format->format_name, TEXT("JPEG")) || !lstrcmpi(format->format_name, TEXT("GIF")) ||
             !lstrcmpi(format->format_name, TEXT("TIFF")) || StrStrI(format->format_name, TEXT("image/"))))) {
            BYTE *encoded = GlobalLock(format->data);
            HBITMAP image = encoded ? image_bytes_to_bitmap(encoded,
                (DWORD)min(GlobalSize(format->data), format->size), image_width, image_height) : NULL;
            if (encoded) GlobalUnlock(format->data);
            if (image) return image;
        }
        if (format->format != CF_DIB && format->format != CF_DIBV5) continue;
        size = min(GlobalSize(format->data), format->size);
        if (size < sizeof(BITMAPINFOHEADER)) continue;
        bytes = GlobalLock(format->data);
        if (bytes == NULL) continue;
        header = (const BITMAPINFOHEADER *)bytes;
        if (header->biSize < sizeof(BITMAPINFOHEADER) || header->biSize > size ||
            header->biWidth <= 0 || header->biHeight == 0 || header->biHeight == LONG_MIN ||
            header->biPlanes != 1 || (header->biCompression != BI_RGB && header->biCompression != BI_BITFIELDS) ||
            (header->biBitCount != 1 && header->biBitCount != 4 && header->biBitCount != 8 &&
             header->biBitCount != 16 && header->biBitCount != 24 && header->biBitCount != 32)) {
            GlobalUnlock(format->data);
            bytes = NULL;
            continue;
        }
        colors = header->biClrUsed;
        if (colors == 0 && header->biBitCount <= 8) colors = 1U << header->biBitCount;
        if (colors > (size - header->biSize) / sizeof(RGBQUAD)) {
            GlobalUnlock(format->data);
            bytes = NULL;
            continue;
        }
        offset = header->biSize + colors * sizeof(RGBQUAD);
        if (header->biSize == sizeof(BITMAPINFOHEADER) && header->biCompression == BI_BITFIELDS) offset += 12;
        width = header->biWidth;
        height = header->biHeight < 0 ? -header->biHeight : header->biHeight;
        stride = ((ULONGLONG)width * header->biBitCount + 31) / 32 * 4;
        if (offset > size || stride * height > size - offset) {
            GlobalUnlock(format->data);
            bytes = NULL;
            continue;
        }
        break;
    }
    if (format == NULL || width <= 0 || height <= 0) return NULL;
    *image_width = width;
    *image_height = height;
    preview_width = width >= height ? min(width, 384) : max(1, MulDiv(width, min(height, 384), height));
    preview_height = height >= width ? min(height, 384) : max(1, MulDiv(height, min(width, 384), width));
    context = GetDC(window);
    destination = CreateCompatibleDC(context);
    preview = CreateCompatibleBitmap(context, preview_width, preview_height);
    old_preview = SelectObject(destination, preview);
    SetStretchBltMode(destination, HALFTONE);
    SetBrushOrgEx(destination, 0, 0, NULL);
    if (bytes != NULL) {
        int lines = StretchDIBits(destination, 0, 0, preview_width, preview_height, 0, 0, width, height,
            bytes + offset, (const BITMAPINFO *)bytes, DIB_RGB_COLORS, SRCCOPY);
        drawn = lines != 0 && lines != GDI_ERROR;
        GlobalUnlock(format->data);
    } else {
        source = CreateCompatibleDC(context);
        old_source = SelectObject(source, format->data);
        drawn = StretchBlt(destination, 0, 0, preview_width, preview_height, source, 0, 0, width, height, SRCCOPY);
        SelectObject(source, old_source);
        DeleteDC(source);
    }
    SelectObject(destination, old_preview);
    DeleteDC(destination);
    ReleaseDC(window, context);
    if (!drawn) {
        DeleteObject(preview);
        return NULL;
    }
    return preview;
}

BOOL tileview_has_image(HWND window, DATA_INFO *item)
{
    int width = 0, height = 0;
    HBITMAP image = tile_preview(window, item, &width, &height);
    if (image != NULL) DeleteObject(image);
    return image != NULL;
}

BOOL tileview_portrait_image(HWND window, DATA_INFO *item)
{
    int width = 0, height = 0;
    HBITMAP image = tile_preview(window, item, &width, &height);
    if (image != NULL) DeleteObject(image);
    return image != NULL && height > width;
}

static TCHAR *tile_text(DATA_INFO *item)
{
    DATA_INFO *format;
    const TCHAR *source;
    TCHAR *text;
    SIZE_T length, available;
    for (format = item->child; format != NULL; format = format->next) {
        if (format->format != CF_UNICODETEXT || format->data == NULL) {
            continue;
        }
        available = min(GlobalSize(format->data), format->size) / sizeof(TCHAR);
        source = GlobalLock(format->data);
        if (source == NULL) {
            continue;
        }
        for (length = 0; length < available && length < 65536 && source[length]; length++) {}
        text = mem_alloc((length + 1) * sizeof(TCHAR));
        if (text != NULL) {
            CopyMemory(text, source, length * sizeof(TCHAR));
            text[length] = TEXT('\0');
        }
        GlobalUnlock(format->data);
        return text;
    }
    return alloc_copy(data_get_title(item));
}

/* Names of the clip panel types without the CLIP_PANEL_ prefix, shown on the "+" panels (index = kind - 1). */
static const TCHAR *const clip_panel_names[CLIP_PANEL_TYPE_COUNT] = {
    TEXT("TYPE1_W408_H24"), TEXT("TYPE2_W200_H48"), TEXT("TYPE3_W200_H96"),
    TEXT("TYPE4_W408_H96"), TEXT("TYPE5_W96_H200"), TEXT("TYPE6_W200_H200")
};

static void tile_free_entries(TILE_ENTRY *entries, int count)
{
    int index;
    for (index = 0; index < count; index++) {
        mem_free(&entries[index].text);
        if (entries[index].image != NULL) DeleteObject(entries[index].image);
    }
    mem_free(&entries);
}

static void tile_clear(TILE_VIEW *view)
{
    tile_free_entries(view->entries, view->count);
    view->entries = NULL;
    mem_free(&view->lines);
    view->line_count = 0;
    mem_free(&view->paint_order);
    mem_free(&view->separators);
    mem_free(&view->bands);
    view->separator_count = 0;
    view->count = 0;
}

/* Changes when a format of the clip is added, removed or replaced. */
static ULONG_PTR tile_formats_key(const DATA_INFO *item)
{
    const DATA_INFO *format;
    ULONG_PTR key = 0;
    for (format = item->child; format != NULL; format = format->next) {
        key = key * 31 + (ULONG_PTR)format + (ULONG_PTR)format->data + format->size;
    }
    return key;
}

/*
 * Moves the preview and the text measurement of a clip out of the previous entries, so a refresh neither decodes every
 * image nor measures every text again: the preview while the formats are unchanged, the measurement while the text is.
 * The entries mostly keep their order, so the search starts after the previous match.
 */
static void tile_take_cached(TILE_ENTRY *previous, int previous_count, int *cursor, TILE_ENTRY *entry)
{
    int step, index;
    for (step = 0; step < previous_count; step++) {
        TILE_ENTRY *cached;
        index = (*cursor + step) % previous_count;
        cached = &previous[index];
        if (cached->item != entry->item) continue;
        if (cached->formats == entry->formats && CompareFileTime(&cached->modified, &entry->modified) == 0) {
            entry->image = cached->image;
            entry->image_width = cached->image_width;
            entry->image_height = cached->image_height;
            cached->image = NULL;
        }
        if (_tcscmp(cached->text, entry->text) == 0) {
            entry->fit_width = cached->fit_width;
            entry->fit_height = cached->fit_height;
            entry->fit_dpi = cached->fit_dpi;
            entry->fits = cached->fits;
        }
        *cursor = index + 1;
        return;
    }
}

static int __cdecl tile_compare_position(void *context, const void *first, const void *second)
{
    TILE_VIEW *view = context;
    RECT *left = &view->entries[*(const int *)first].bounds;
    RECT *right = &view->entries[*(const int *)second].bounds;
    return left->top != right->top ? (left->top > right->top ? 1 : -1) :
        left->left != right->left ? (left->left > right->left ? 1 : -1) : 0;
}

/*
 * Whether the entry text word-wrapped to width fits in max_height. A clip text can be 64K characters, and measuring
 * all of it is what made laying out the clip list slow. A panel shows only a few lines, so a prefix answers the
 * question: when a prefix already overflows, the whole text does too. The prefix doubles only while it still fits.
 * The answer is kept in the entry, since every refresh and resize asks the same question again.
 */
static BOOL tile_text_fits(HWND window, HDC context, TILE_ENTRY *entry, int width, int max_height)
{
    RECT measured;
    int dpi = (int)GetDpiForWindow(window);
    int length, prefix;
    if (entry->fit_width == width && entry->fit_height == max_height && entry->fit_dpi == dpi) return entry->fits;
    entry->fit_width = width;
    entry->fit_height = max_height;
    entry->fit_dpi = dpi;
    length = lstrlen(entry->text);
    prefix = min(length, 128);
    for (;;) {
        if (prefix < length && IS_HIGH_SURROGATE(entry->text[prefix - 1])) prefix++;
        SetRect(&measured, 0, 0, max(1, width), 0);
        DrawText(context, entry->text, prefix, &measured, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        if (measured.bottom > max_height) return entry->fits = FALSE;
        if (prefix == length) return entry->fits = TRUE;
        prefix = length - prefix > prefix ? prefix * 2 : length;
    }
}

/* Natural tile size: same rules in every layout. text_pad narrows the text measuring area (front badge). */
static void tile_size(HWND window, HDC context, TILE_ENTRY *entry, int max_width, int text_pad,
    int *out_width, int *out_height, int *out_columns)
{
    int gap = tile_scale(window, 8);
    int cell = tile_scale(window, 96);
    int block = cell * 2 + gap;
    int columns = 2, rows = 1, width, height;
    BOOL portrait = entry->image != NULL && entry->image_height > entry->image_width;
    if (entry->image != NULL) {
        columns = portrait ? 1 : (LONGLONG)entry->image_width >= (LONGLONG)entry->image_height * 4 ? 4 : 2;
        if ((LONGLONG)entry->image_width < (LONGLONG)entry->image_height * 2) rows = 2;
    }
    width = columns * (cell + gap) - gap;
    height = entry->image == NULL ? tile_scale(window, 48) : rows * (cell + gap) - gap;
    while (entry->image == NULL && (height < cell || columns < 4)) {
        if (tile_text_fits(window, context, entry, width - gap * 2 - text_pad, height - gap * 2)) {
            break;
        }
        if (height < cell) height = cell;
        else columns *= 2;
        width = columns * (cell + gap) - gap;
    }
    switch (entry->kind) {
    case CLIP_PANEL_TYPE1_W408_H24:
        columns = 4;
        width = columns * (cell + gap) - gap;
        height = tile_scale(window, 24);
        break;
    case CLIP_PANEL_TYPE2_W200_H48:
        columns = 2;
        width = columns * (cell + gap) - gap;
        height = tile_scale(window, 48);
        break;
    case CLIP_PANEL_TYPE3_W200_H96:
    case CLIP_PANEL_TYPE4_W408_H96:
    case CLIP_PANEL_TYPE6_W200_H200:
        columns = entry->kind == CLIP_PANEL_TYPE4_W408_H96 ? 4 : 2;
        rows = entry->kind == CLIP_PANEL_TYPE6_W200_H200 ? 2 : 1;
        width = columns * (cell + gap) - gap;
        height = rows * (cell + gap) - gap;
        break;
    case CLIP_PANEL_TYPE5_W96_H200:
        if (portrait || entry->item == NULL) {
            columns = 1;
            width = cell;
            height = block;
        }
        break;
    }
    *out_width = min(width, max(1, max_width));
    *out_height = height;
    *out_columns = columns;
}

/* Isolated vertical layout: a text clip is either the one-line 408x24 panel or the 408x96 panel. */
static void tile_vertical_text_size(HWND window, HDC context, TILE_ENTRY *entry, int max_width, int text_pad,
    int *out_width, int *out_height)
{
    int gap = tile_scale(window, 8);
    int cell = tile_scale(window, 96);
    int width = 4 * (cell + gap) - gap;
    int one_line = tile_scale(window, 24);
    *out_width = min(width, max(1, max_width));
    *out_height = tile_text_fits(window, context, entry, *out_width - gap * 2 - text_pad, one_line - tile_scale(window, 4)) ?
        one_line : cell;
}

static void tile_finish_layout(HWND window, TILE_VIEW *view, const RECT *client)
{
    SCROLLINFO scroll;
    int index;
    mem_free(&view->paint_order);
    view->paint_order = view->count ? mem_alloc(view->count * sizeof(int)) : NULL;
    if (view->paint_order) {
        for (index = 0; index < view->count; index++) view->paint_order[index] = index;
        qsort_s(view->paint_order, view->count, sizeof(int), tile_compare_position, view);
    }
    ZeroMemory(&scroll, sizeof(scroll));
    scroll.cbSize = sizeof(scroll);
    scroll.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    scroll.nMax = max(0, view->height - 1);
    scroll.nPage = client->bottom;
    scroll.nPos = view->offset;
    SetScrollInfo(window, SB_VERT, &scroll, TRUE);
    view->offset = GetScrollPos(window, SB_VERT);
    view->laying_out = FALSE;
    InvalidateRect(window, NULL, FALSE);
}

typedef struct {
    int x, width, y;                    /* text column: y is the next free position */
    BOOL has_date;
    BOOL continued;                     /* continues the previous column's 12-hour group: no divider, header room kept */
    SYSTEMTIME date;
    BYTE *occupied;                     /* image column: one bit mask per cell row */
    int grid_columns, rows_used, group_row, group_y;
} TILE_COLUMN;

static BOOL tile_same_period(const SYSTEMTIME *first, const SYSTEMTIME *second)
{
    return first->wYear == second->wYear && first->wMonth == second->wMonth && first->wDay == second->wDay &&
        first->wHour / 12 == second->wHour / 12;
}

static void tile_add_line(TILE_VIEW *view, int capacity, int x1, int y1, int x2, int y2, BOOL dotted)
{
    TILE_LINE *line;
    if (view->lines == NULL || view->line_count >= capacity) return;
    line = &view->lines[view->line_count++];
    line->x1 = x1;
    line->y1 = y1;
    line->x2 = x2;
    line->y2 = y2;
    line->dotted = dotted;
}

/* Dotted line every two cell rows (the height of the tallest panel) inside one 12-hour group of an image column. */
static void tile_close_image_group(HWND window, TILE_VIEW *view, int capacity, const TILE_COLUMN *column)
{
    int pitch = tile_scale(window, 96) + tile_scale(window, 8);
    int row, y;
    for (row = 2; row < column->rows_used - column->group_row; row += 2) {
        y = column->group_y + row * pitch - tile_scale(window, 8) / 2;
        tile_add_line(view, capacity, column->x, y, column->x + column->width, y, TRUE);
    }
}

/* First free spot for a panel, looking back at most four cell rows and never above row group_row. */
static void tile_find_slot(const TILE_COLUMN *column, int group_row, int span_width, int span_height,
    int *out_row, int *out_cell)
{
    int row, cell_column, check;
    for (row = max(group_row, column->rows_used - 4); ; row++) {
        for (cell_column = 0; cell_column + span_width <= column->grid_columns; cell_column++) {
            BYTE mask = (BYTE)(((1 << span_width) - 1) << cell_column);
            for (check = 0; check < span_height && !(column->occupied[row + check] & mask); check++) {}
            if (check == span_height) {
                *out_row = row;
                *out_cell = cell_column;
                return;
            }
        }
    }
}

/*
 * Puts one text clip of `height` into the text columns, moving on to the next column when it would end below `limit`
 * (the last column never moves on). bounds and divider receive the clip and its 12-hour divider; either may be NULL.
 */
static void tile_place_text(TILE_COLUMN *columns, int text_count, int *current, const SYSTEMTIME *date, int width,
    int height, int limit, int margin, int header, int text_gap, RECT *bounds, RECT *divider)
{
    TILE_COLUMN *column;
    BOOL need_divider;
    for (;;) {
        column = &columns[*current];
        need_divider = !column->has_date || !tile_same_period(&column->date, date);
        if (column->has_date && *current + 1 < text_count &&
            column->y + (need_divider ? header : 0) + height > limit) {
            TILE_COLUMN *next = &columns[*current + 1];
            next->date = column->date;
            next->has_date = TRUE;
            next->continued = TRUE;
            next->y = margin + header;
            (*current)++;
            continue;
        }
        break;
    }
    if (need_divider) {
        if (column->continued) column->y = margin;
        if (divider != NULL) SetRect(divider, column->x, column->y, column->x + column->width, column->y + header);
        column->y += header;
        column->date = *date;
        column->has_date = TRUE;
    }
    column->continued = FALSE;
    if (bounds != NULL) SetRect(bounds, column->x, column->y, column->x + min(width, column->width), column->y + height);
    column->y += height + text_gap;
}

/* Bottom of the last text column when the text clips are placed into columns capped at `limit` (dry run). */
static int tile_text_fill_bottom(const TILE_COLUMN *columns, int text_count, const TILE_ENTRY *entries, int count,
    const int *heights, int limit, int margin, int header, int text_gap)
{
    TILE_COLUMN trial[5];
    int current = 0, index;
    CopyMemory(trial, columns, text_count * sizeof(TILE_COLUMN));
    for (index = 0; index < count; index++) {
        if (entries[index].image != NULL) continue;
        tile_place_text(trial, text_count, &current, &entries[index].date, 0, heights[index], limit, margin, header,
            text_gap, NULL, NULL);
    }
    return trial[text_count - 1].y - (trial[text_count - 1].has_date ? text_gap : 0);
}

/*
 * Isolated vertical layout, a queue: the newest clip is at the top left and every older clip follows. Text clips
 * fill the text columns one after another (a column is full at the window height; the last one keeps growing and
 * scrolls). Once even the last column is taller than the window, the columns are balanced instead: the shortest
 * column height that holds every text clip. Images do the same in the image columns on a cell grid. Columns are at
 * most 416px wide and every column has its own 12-hour dividers.
 */
static void tile_layout_vertical(HWND window, TILE_VIEW *view, const RECT *client)
{
    TILE_COLUMN columns[5];
    HDC context;
    HFONT previous;
    TILE_ENTRY *entry;
    BOOL allocated = TRUE;
    int gap = tile_scale(window, 8);
    int margin = tile_scale(window, 12);
    int pitch = tile_scale(window, 96) + gap;
    int header = tile_scale(window, 28);
    int badge_pad = tile_scale(window, 22);
    int column_maximum = tile_scale(window, 416);
    int text_gap = tile_scale(window, 2);
    int column_gap = margin;
    int available = max(1, client->right - margin * 2);
    int limit = client->bottom - margin;
    int text_current = 0, image_current;
    int capacity = view->count * 2 + 16;
    int row_capacity = view->count * 2 + 8;
    int image_width = 0, text_count, image_count, total, natural, usable, text_width, image_column_width;
    int *text_heights = NULL;
    int text_tile_width = 0, text_limit = limit, text_extent = 0;
    int index, width, height, span, x, bottom;

    ZeroMemory(columns, sizeof(columns));
    mem_free(&view->separators);
    mem_free(&view->bands);
    view->bands = view->count ? mem_calloc(view->count * sizeof(int)) : NULL;
    view->separator_count = 0;
    view->position_count = 0;
    mem_free(&view->lines);
    view->line_count = 0;
    view->lines = mem_alloc(capacity * sizeof(TILE_LINE));
    context = GetDC(window);
    previous = SelectObject(context, view->font);
    for (index = 0; index < view->count; index++) {
        entry = &view->entries[index];
        if (entry->image == NULL) continue;
        tile_size(window, context, entry, 0x3FFFFFFF, 0, &width, &height, &span);
        image_width = max(image_width, width);
    }
    if (image_width == 0) image_width = 2 * pitch - gap;
    image_width = min(image_width, column_maximum);

#define TILE_NEEDED(t, i) ((t) * column_maximum + (i) * image_width + ((t) + (i) - 1) * column_gap)
    if (available >= TILE_NEEDED(3, 2)) { text_count = 3; image_count = 2; }
    else if (available >= TILE_NEEDED(3, 1)) { text_count = 3; image_count = 1; }
    else { text_count = 2; image_count = 1; }
#undef TILE_NEEDED
    total = text_count + image_count;
    natural = text_count * column_maximum + image_count * image_width;
    usable = available - (total - 1) * column_gap;
    if (usable >= natural) {
        text_width = column_maximum;
        image_column_width = image_width;
    } else {
        text_width = max(1, MulDiv(usable, column_maximum, natural));
        image_column_width = max(1, MulDiv(usable, image_width, natural));
    }
    x = margin;
    for (index = 0; index < total; index++) {
        columns[index].x = x;
        columns[index].width = index < text_count ? text_width : image_column_width;
        columns[index].y = margin;
        columns[index].group_y = margin;
        if (index >= text_count) {
            columns[index].grid_columns = max(1, min(8, (columns[index].width + gap) / pitch));
            columns[index].occupied = mem_calloc(row_capacity);
            if (columns[index].occupied == NULL) allocated = FALSE;
        }
        x += columns[index].width + column_gap;
    }
    if (view->lines == NULL) allocated = FALSE;
    if (view->count) {
        text_heights = mem_alloc(view->count * sizeof(int));
        if (text_heights == NULL) allocated = FALSE;
    }
    for (index = 0; allocated && index < view->count; index++) {
        entry = &view->entries[index];
        text_heights[index] = 0;
        if (entry->image != NULL) continue;
        tile_vertical_text_size(window, context, entry, text_width, badge_pad, &text_tile_width, &text_heights[index]);
        text_extent += header + text_heights[index] + text_gap;
    }
    /* Every text column is full at the window height: balance the columns instead of letting the last one grow. */
    if (allocated && tile_text_fill_bottom(columns, text_count, view->entries, view->count, text_heights, limit,
        margin, header, text_gap) > limit) {
        int low = limit, high = margin + text_extent + margin;
        while (low < high) {
            int middle = low + (high - low) / 2;
            if (tile_text_fill_bottom(columns, text_count, view->entries, view->count, text_heights, middle,
                margin, header, text_gap) <= middle) high = middle;
            else low = middle + 1;
        }
        text_limit = low;
    }

    image_current = text_count;
    for (index = 0; allocated && index < view->count; index++) {
        TILE_COLUMN *column;
        entry = &view->entries[index];
        SetRectEmpty(&entry->divider);
        if (entry->image == NULL) {
            tile_place_text(columns, text_count, &text_current, &entry->date, text_tile_width, text_heights[index],
                text_limit, margin, header, text_gap, &entry->bounds, &entry->divider);
            if (view->bands != NULL) view->bands[index] = text_current;
        } else {
            int span_width, span_height, row, cell_column, check, group_y, group_row;
            BOOL need_divider;
            tile_size(window, context, entry, 0x3FFFFFFF, 0, &width, &height, &span);
            for (;;) {
                column = &columns[image_current];
                need_divider = !column->has_date || !tile_same_period(&column->date, &entry->date);
                group_y = column->group_y;
                group_row = column->group_row;
                if (need_divider) {
                    if (column->continued) group_y = margin;
                    else if (column->has_date) group_y += (column->rows_used - column->group_row) * pitch;
                    group_y += header;
                    group_row = column->rows_used;
                }
                span_width = max(1, min(column->grid_columns, (width + gap) / pitch));
                span_height = max(1, (height + gap) / pitch);
                tile_find_slot(column, group_row, span_width, span_height, &row, &cell_column);
                bottom = group_y + (row - group_row) * pitch + span_height * pitch - gap;
                if (column->has_date && image_current + 1 < total && bottom > limit) {
                    TILE_COLUMN *next = &columns[image_current + 1];
                    next->date = column->date;
                    next->has_date = TRUE;
                    next->continued = TRUE;
                    next->group_y = margin + header;
                    image_current++;
                    continue;
                }
                break;
            }
            if (need_divider) {
                if (column->has_date && !column->continued) tile_close_image_group(window, view, capacity, column);
                SetRect(&entry->divider, column->x, group_y - header, column->x + column->width, group_y);
                column->group_y = group_y;
                column->group_row = group_row;
                column->date = entry->date;
                column->has_date = TRUE;
            }
            column->continued = FALSE;
            for (check = 0; check < span_height; check++) {
                column->occupied[row + check] |= (BYTE)(((1 << span_width) - 1) << cell_column);
            }
            column->rows_used = max(column->rows_used, row + span_height);
            x = column->x + cell_column * pitch;
            bottom = column->group_y + (row - column->group_row) * pitch;
            SetRect(&entry->bounds, x, bottom, x + span_width * pitch - gap, bottom + span_height * pitch - gap);
            if (view->bands != NULL) view->bands[index] = image_current;
        }
    }
    mem_free(&text_heights);

    bottom = margin;
    for (index = 0; index < total; index++) {
        if (index < text_count) {
            bottom = max(bottom, columns[index].y - (columns[index].has_date ? text_gap : 0));
        } else {
            if (columns[index].has_date) tile_close_image_group(window, view, capacity, &columns[index]);
            bottom = max(bottom, columns[index].group_y +
                (columns[index].rows_used - columns[index].group_row) * pitch - (columns[index].rows_used ? gap : 0));
            mem_free(&columns[index].occupied);
        }
    }
    view->height = bottom + margin;
    for (index = 0; index + 1 < total; index++) {
        x = columns[index].x + columns[index].width + column_gap / 2;
        tile_add_line(view, capacity, x, 0, x, max(view->height, client->bottom), FALSE);
    }
    SelectObject(context, previous);
    ReleaseDC(window, context);
    tile_finish_layout(window, view, client);
}

static void tile_layout(HWND window, TILE_VIEW *view)
{
    RECT client;
    HDC context;
    HFONT previous;
    int index, sequence, start = 0, width, height, left, top, row_height = 0;
    int occupied[2] = { 0, 0 }, current_span = 0, column, candidate;
    int gap = tile_scale(window, 8);
    int margin = tile_scale(window, 12);
    int cell = tile_scale(window, 96);
    int block = cell * 2 + gap;
    TILE_ENTRY *entry, *prior = NULL;
    if (view->laying_out) {
        return;
    }
    view->laying_out = TRUE;
    GetClientRect(window, &client);
    view->line_count = 0;
    if (view->vertical && !view->favorites && !view->samples) {
        tile_layout_vertical(window, view, &client);
        return;
    }
    left = margin;
    top = margin;
    if (!view->favorites) {
        BOOL reusable = view->layout_width == client.right && view->layout_dpi == (int)GetDpiForWindow(window) &&
            view->position_count <= view->count;
        for (sequence = 0; reusable && sequence < view->position_count; sequence++) {
            TILE_POSITION *position = &view->positions[sequence];
            entry = &view->entries[view->count - 1 - sequence];
            reusable = position->item == entry->item &&
                CompareFileTime(&position->modified, &entry->item->modified) == 0 &&
                position->kind == entry->kind && position->image_width == entry->image_width &&
                position->image_height == entry->image_height;
        }
        if (!reusable) view->position_count = 0;
        start = view->position_count;
        if (start) {
            left = view->left;
            top = view->top;
            row_height = view->row_height;
            occupied[0] = view->occupied[0];
            occupied[1] = view->occupied[1];
            current_span = view->current_span;
            prior = &view->entries[view->count - start];
        }
        if (view->count != view->position_count) {
            TILE_POSITION *positions = view->count ? mem_calloc(view->count * sizeof(TILE_POSITION)) : NULL;
            if (view->count && positions == NULL) {
                view->laying_out = FALSE;
                return;
            }
            if (start) CopyMemory(positions, view->positions, start * sizeof(TILE_POSITION));
            mem_free(&view->positions);
            view->positions = positions;
        }
    }
    context = GetDC(window);
    previous = SelectObject(context, view->font);
    for (sequence = start; sequence < view->count; sequence++) {
        index = view->favorites ? sequence : view->count - 1 - sequence;
        entry = &view->entries[index];
        SetRectEmpty(&entry->divider);
        if (!view->favorites && (prior == NULL || entry->date.wYear != prior->date.wYear ||
            entry->date.wMonth != prior->date.wMonth || entry->date.wDay != prior->date.wDay ||
            entry->date.wHour / 12 != prior->date.wHour / 12)) {
            top += row_height ? row_height + gap : 0;
            SetRect(&entry->divider, margin, top, client.right - margin, top + tile_scale(window, 28));
            top = entry->divider.bottom;
            left = margin;
            row_height = 0;
            occupied[0] = occupied[1] = 0;
            current_span = 0;
        }
        int columns;
        tile_size(window, context, entry, client.right - margin * 2, 0, &width, &height, &columns);
        int span = columns == 4 ? 2 : 1;
        int slots = height <= tile_scale(window, 48) ? 1 : height <= cell ? 2 : 4;
        // Only small/horizontal tiles stack below; under a long tile they fill the least-used half.
        column = -1;
        for (candidate = 0; columns != 1 && span == 1 && candidate < current_span; candidate++) {
            if (occupied[candidate] + slots <= 4 &&
                left + candidate * (block + gap) + width <= client.right - margin &&
                (column < 0 || occupied[candidate] < occupied[column])) column = candidate;
        }
        if (column < 0) {
            if (current_span != 0) left += current_span < 0 ? cell + gap : current_span * (block + gap);
            if (left > margin && left + width > client.right - margin) {
                top += row_height + gap;
                left = margin;
            }
            occupied[0] = occupied[1] = 0;
            current_span = columns == 1 ? -1 : span;
            column = 0;
        }
        int tile_left = left + column * (block + gap);
        int tile_top = top + MulDiv(occupied[column], block, 4);
        SetRect(&entry->bounds, tile_left, tile_top, tile_left + width, tile_top + height);
        if (span == 2) occupied[0] = occupied[1] = slots;
        else occupied[column] += slots;
        row_height = block;
        prior = entry;
        if (!view->favorites) {
            TILE_POSITION *position = &view->positions[sequence];
            position->item = entry->item;
            position->modified = entry->item->modified;
            position->bounds = entry->bounds;
            position->row_top = top;
            position->divider = entry->divider;
            position->kind = entry->kind;
            position->image_width = entry->image_width;
            position->image_height = entry->image_height;
        }
    }
    SelectObject(context, previous);
    ReleaseDC(window, context);
    if (!view->favorites) {
        int end = top + row_height;
        view->position_count = view->count;
        view->layout_width = client.right;
        view->layout_dpi = GetDpiForWindow(window);
        view->left = left;
        view->top = top;
        view->row_height = row_height;
        view->occupied[0] = occupied[0];
        view->occupied[1] = occupied[1];
        view->current_span = current_span;
        mem_free(&view->separators);
        mem_free(&view->bands);
        view->bands = view->count ? mem_calloc(view->count * sizeof(int)) : NULL;
        view->separators = view->count ? mem_alloc(view->count * sizeof(int)) : NULL;
        view->separator_count = 0;
        for (sequence = 0; sequence < view->count; sequence++) {
            TILE_POSITION *position = &view->positions[sequence];
            entry = &view->entries[view->count - 1 - sequence];
            SetRect(&entry->bounds, client.right - position->bounds.right,
                margin + end - position->bounds.bottom + tile_scale(window, 28),
                client.right - position->bounds.left,
                margin + end - position->bounds.top + tile_scale(window, 28));
            if (view->separators != NULL && sequence > 0 && position->row_top != view->positions[sequence - 1].row_top &&
                IsRectEmpty(&position->divider)) {
                view->separators[view->separator_count++] =
                    margin + end - (position->row_top - gap / 2) + tile_scale(window, 28);
            }
            if (view->bands != NULL) view->bands[view->count - 1 - sequence] = -position->row_top;
            SetRectEmpty(&entry->divider);
            if (sequence + 1 == view->count || !IsRectEmpty(&view->positions[sequence + 1].divider)) {
                int group_end = sequence + 1 == view->count ? end : view->positions[sequence + 1].divider.top - gap;
                SetRect(&entry->divider, margin, margin + end - group_end,
                    client.right - margin, margin + end - group_end + tile_scale(window, 28));
            }
        }
    }
    view->height = top + row_height + margin;
    tile_finish_layout(window, view, &client);
}

void tileview_refresh(HWND window, DATA_INFO *items)
{
    TILE_VIEW *view = (TILE_VIEW *)GetWindowLongPtr(window, GWLP_USERDATA);
    DATA_INFO *item;
    TILE_ENTRY *previous;
    int count = 0, previous_count, cursor = 0;
    if (view == NULL) {
        return;
    }
    previous = view->entries;
    previous_count = view->count;
    view->entries = NULL;
    view->count = 0;
    tile_clear(view);
    view->selected = -1;
    for (item = items; item != NULL; item = item->next) {
        if (item->type == TYPE_ITEM) {
            count++;
        }
    }
    count += view->favorites ? CLIP_PANEL_TYPE_COUNT : 0;
    view->entries = count ? mem_calloc(sizeof(TILE_ENTRY) * count) : NULL;
    if (view->entries != NULL) {
        /* (the "+" panels follow the clips) */
        for (item = items; item != NULL; item = item->next) {
            if (item->type != TYPE_ITEM) {
                continue;
            }
            view->entries[view->count].item = item;
            view->entries[view->count].text = tile_text(item);
            if (view->entries[view->count].text == NULL) {
                continue;
            }
            FileTimeToSystemTime(&item->modified, &view->entries[view->count].date);
            view->entries[view->count].formats = tile_formats_key(item);
            view->entries[view->count].modified = item->modified;
            tile_take_cached(previous, previous_count, &cursor, &view->entries[view->count]);
            if (view->entries[view->count].image == NULL) {
                view->entries[view->count].image = tile_preview(window, item,
                    &view->entries[view->count].image_width, &view->entries[view->count].image_height);
            }
            if (item->plugin_string != NULL && lstrlen(item->plugin_string) == 17 &&
                _tcsncmp(item->plugin_string, TEXT("ClipMaster:tile:"), 16) == 0) {
                view->entries[view->count].kind = item->plugin_string[16] - TEXT('0');
            }
            view->count++;
        }
        if (view->favorites) {
            for (count = CLIP_PANEL_TYPE1_W408_H24; count <= CLIP_PANEL_TYPE6_W200_H200; count++) {
                view->entries[view->count].kind = count;
                view->entries[view->count++].text = alloc_copy(TEXT("+"));
            }
        }
    }
    tile_free_entries(previous, previous_count);
    tile_layout(window, view);
}

void tileview_search(HWND window, const TCHAR *keyword)
{
    TILE_VIEW *view = (TILE_VIEW *)GetWindowLongPtr(window, GWLP_USERDATA);
    if (view != NULL) {
        lstrcpyn(view->keyword, keyword, ARRAYSIZE(view->keyword));
        InvalidateRect(window, NULL, FALSE);
    }
}

void tileview_favorites(HWND window, BOOL enabled)
{
    TILE_VIEW *view = (TILE_VIEW *)GetWindowLongPtr(window, GWLP_USERDATA);
    if (view != NULL) view->favorites = enabled;
}

void tileview_samples(HWND window, BOOL enabled)
{
    TILE_VIEW *view = (TILE_VIEW *)GetWindowLongPtr(window, GWLP_USERDATA);
    if (view != NULL) {
        view->samples = enabled;
        view->favorites = enabled;      /* same left-to-right flow with "+" panels as the favorites */
    }
}

void tileview_layout(HWND window, BOOL vertical)
{
    TILE_VIEW *view = (TILE_VIEW *)GetWindowLongPtr(window, GWLP_USERDATA);
    if (view == NULL || view->vertical == vertical) return;
    view->vertical = vertical;
    view->position_count = 0;
    tile_layout(window, view);
}

static void tile_draw_text(HDC context, RECT bounds, const TCHAR *text, const TCHAR *keyword, COLORREF foreground)
{
    TEXTMETRIC metrics;
    SIZE extent;
    int length = lstrlen(text), position = 0, fit, line_end, cursor, match_end = 0;
    int keyword_length = lstrlen(keyword);
    int left, next, count;
    const TCHAR *match = keyword_length ? StrStrI(text, keyword) : NULL;
    GetTextMetrics(context, &metrics);
    while (position < length && bounds.top + metrics.tmHeight <= bounds.bottom) {
        GetTextExtentExPoint(context, text + position, length - position, bounds.right - bounds.left,
            &fit, NULL, &extent);
        fit = max(1, fit);
        line_end = position + fit;
        for (cursor = position; cursor < line_end; cursor++) {
            if (text[cursor] == TEXT('\r') || text[cursor] == TEXT('\n')) {
                line_end = cursor;
                break;
            }
        }
        if (cursor == position + fit && line_end < length) {
            for (cursor = line_end; cursor > position; cursor--) {
                if (text[cursor - 1] == TEXT(' ') || text[cursor - 1] == TEXT('\t')) {
                    line_end = cursor;
                    break;
                }
            }
        }
        left = bounds.left;
        cursor = position;
        while (cursor < line_end) {
            while (match != NULL && match + keyword_length <= text + cursor) {
                match = StrStrI(match + keyword_length, keyword);
            }
            next = match != NULL ? (int)(match - text) : length;
            match_end = next + keyword_length;
            count = min(line_end, cursor >= next ? match_end : next) - cursor;
            count = max(1, count);
            SetTextColor(context, cursor >= next && cursor < match_end ? RGB(220, 48, 48) : foreground);
            TextOut(context, left, bounds.top, text + cursor, count);
            GetTextExtentPoint32(context, text + cursor, count, &extent);
            left += extent.cx;
            cursor += count;
        }
        position = line_end;
        if (position < length && text[position] == TEXT('\r')) position++;
        if (position < length && text[position] == TEXT('\n')) position++;
        bounds.top += metrics.tmHeight;
    }
}

static void tile_paint(HWND window, TILE_VIEW *view, HDC target)
{
    RECT client, bounds, text_bounds;
    HDC context = CreateCompatibleDC(target);
    HDC source = NULL;
    HBITMAP buffer, old_bitmap;
    HFONT old_font, category_font, date_font, large = NULL, label_font = NULL, name_font = NULL;
    HBRUSH surface, search_surface, category_surfaces[CATEGORY_COUNT], divider_surfaces[2];
    HPEN pen, old_pen;
    int index, sequence;
    TCHAR date[64];
    GetClientRect(window, &client);
    buffer = CreateCompatibleBitmap(target, max(1, client.right), max(1, client.bottom));
    old_bitmap = SelectObject(context, buffer);
    old_font = SelectObject(context, view->font);
    FillRect(context, &client, dark_mode_get_brush(COLOR_WINDOW));
    surface = CreateSolidBrush(dark_mode_is_dark() ? dark_mode_get_color(COLOR_BTNFACE) : RGB(248, 248, 248));
    search_surface = CreateSolidBrush(RGB(255, 255, 224));
    for (index = 0; index < CATEGORY_COUNT; index++) category_surfaces[index] = CreateSolidBrush(category_colors[index]);
    divider_surfaces[0] = CreateSolidBrush(RGB(184, 134, 11));      /* DarkGoldenrod: the date changes */
    divider_surfaces[1] = CreateSolidBrush(RGB(218, 165, 32));      /* Goldenrod: only AM/PM changes */
    category_font = CreateFont(-tile_scale(window, 14), 0, 0, 0, FW_BOLD,
        FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH, TEXT("Segoe UI"));
    date_font = CreateFont(-MulDiv(9, GetDpiForWindow(window), 72), 0, 0, 0, FW_BOLD,
        FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH, TEXT("Segoe UI"));
    pen = CreatePen(PS_SOLID, 1, dark_mode_get_color(COLOR_3DSHADOW));
    old_pen = SelectObject(context, pen);
    SetBkMode(context, TRANSPARENT);
    if (view->separators != NULL && view->separator_count > 0) {
        HPEN dotted = CreatePen(PS_DOT, 1, dark_mode_get_color(COLOR_3DSHADOW));
        HGDIOBJ previous_pen = SelectObject(context, dotted);
        for (sequence = 0; sequence < view->separator_count; sequence++) {
            int y = view->separators[sequence] - view->offset;
            if (y < 0 || y > client.bottom) continue;
            MoveToEx(context, tile_scale(window, 12), y, NULL);
            LineTo(context, client.right - tile_scale(window, 12), y);
        }
        SelectObject(context, previous_pen);
        DeleteObject(dotted);
    }
    if (view->lines != NULL && view->line_count > 0) {
        HPEN dotted = CreatePen(PS_DOT, 1, dark_mode_get_color(COLOR_3DSHADOW));
        int line_index;
        for (line_index = 0; line_index < view->line_count; line_index++) {
            const TILE_LINE *line = &view->lines[line_index];
            if (line->y2 - view->offset < 0 || line->y1 - view->offset > client.bottom) continue;
            SelectObject(context, line->dotted ? dotted : pen);
            MoveToEx(context, line->x1, line->y1 - view->offset, NULL);
            LineTo(context, line->x2, line->y2 - view->offset);
        }
        SelectObject(context, pen);
        DeleteObject(dotted);
    }
    for (sequence = 0; sequence < view->count; sequence++) {
        index = view->paint_order ? view->paint_order[sequence] : sequence;
        TILE_ENTRY *entry = &view->entries[index];
        RECT badge;
        BOOL show_category = entry->item != NULL;
        BOOL matched;
        bounds = entry->divider;
        OffsetRect(&bounds, 0, -view->offset);
        if (!IsRectEmpty(&entry->divider) && bounds.bottom >= 0 && bounds.top <= client.bottom) {
            wsprintf(date, TEXT("%02d/%02d/%s"), entry->date.wMonth, entry->date.wDay,
                entry->date.wHour < 12 ? TEXT("\xC624\xC804") : TEXT("\xC624\xD6C4"));
            if (view->samples) lstrcpy(date, TEXT("Clip samples"));
            SetTextColor(context, dark_mode_get_color(COLOR_WINDOWTEXT));
            {
                HGDIOBJ previous_font = SelectObject(context, date_font);
                DrawText(context, date, -1, &bounds, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
                SelectObject(context, previous_font);
            }
            {
                int older;
                HBRUSH arrow_brush;
                BOOL new_day = TRUE;
                for (older = index + 1; older < view->count; older++) {
                    const SYSTEMTIME *other = &view->entries[older].date;
                    if (tile_same_period(other, &entry->date)) continue;
                    new_day = other->wYear != entry->date.wYear || other->wMonth != entry->date.wMonth ||
                        other->wDay != entry->date.wDay;
                    break;
                }
                arrow_brush = divider_surfaces[new_day ? 0 : 1];
                int middle = (bounds.top + bounds.bottom) / 2;
                int tip_x = bounds.left + tile_scale(window, 100);
                int head = tile_scale(window, 10), half = tile_scale(window, 5), thick = max(1, tile_scale(window, 1)) + 1;
                POINT tip[3];
                RECT shaft;
                HGDIOBJ previous_pen, previous_brush;
                SetRect(&shaft, tip_x + head, middle - thick / 2, bounds.right, middle - thick / 2 + thick);
                FillRect(context, &shaft, arrow_brush);
                tip[0].x = tip_x;
                tip[0].y = middle;
                tip[1].x = tip[2].x = tip_x + head;
                tip[1].y = middle - half;
                tip[2].y = middle + half;
                previous_pen = SelectObject(context, GetStockObject(NULL_PEN));
                previous_brush = SelectObject(context, arrow_brush);
                Polygon(context, tip, 3);
                SelectObject(context, previous_brush);
                SelectObject(context, previous_pen);
            }
        }
        bounds = entry->bounds;
        OffsetRect(&bounds, 0, -view->offset);
        if (bounds.bottom < 0 || bounds.top > client.bottom) {
            continue;
        }
        matched = view->keyword[0] != TEXT('\0') && StrStrI(entry->text, view->keyword) != NULL;
        FillRect(context, &bounds, matched ? search_surface : surface);
        /* The ClipManager tab (history, both layouts) has no tile border; the selection frame below is drawn on top. */
        if (view->favorites || view->samples) {
            FrameRect(context, &bounds, dark_mode_get_brush(index == view->selected ? COLOR_HIGHLIGHT : COLOR_3DSHADOW));
        }
        text_bounds = bounds;
        InflateRect(&text_bounds, -tile_scale(window, 8),
            bounds.bottom - bounds.top <= tile_scale(window, 24) ? -tile_scale(window, 2) : -tile_scale(window, 8));
        SetRect(&badge, bounds.right - tile_scale(window, 23), bounds.bottom - tile_scale(window, 23),
            bounds.right - tile_scale(window, 3), bounds.bottom - tile_scale(window, 3));
        if (view->vertical && !view->favorites && !view->samples && show_category && entry->image == NULL) {
            int size = tile_scale(window, 20);
            SetRect(&badge, bounds.left + tile_scale(window, 4), (bounds.top + bounds.bottom - size) / 2,
                bounds.left + tile_scale(window, 4) + size, (bounds.top + bounds.bottom + size) / 2);
            text_bounds.left = badge.right + tile_scale(window, 6);
        }
        if (view->favorites && entry->item != NULL) {
            RECT close = bounds;
            close.left = close.right - tile_scale(window, 24);
            close.bottom = close.top + tile_scale(window, 24);
            SetTextColor(context, dark_mode_get_color(COLOR_WINDOWTEXT));
            DrawText(context, TEXT("\x00D7"), -1, &close, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            text_bounds.top += tile_scale(window, 16);
        }
        SaveDC(context);
        IntersectClipRect(context, text_bounds.left, text_bounds.top, text_bounds.right, text_bounds.bottom);
        if (show_category && entry->image == NULL)
            ExcludeClipRect(context, badge.left - tile_scale(window, 2), badge.top, badge.right, badge.bottom);
        if (entry->item == NULL) {
            HFONT previous;
            if (large == NULL) large = CreateFont(-tile_scale(window, 28), 0, 0, 0, FW_NORMAL,
                FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                CLEARTYPE_QUALITY, DEFAULT_PITCH, TEXT("Segoe UI"));
            previous = SelectObject(context, entry->kind == CLIP_PANEL_TYPE1_W408_H24 ? view->font : large);
            SetTextColor(context, dark_mode_get_color(COLOR_WINDOWTEXT));
            {
                RECT plus = text_bounds;
                /* The 48px panel is too short for a big "+" under the name: move it down. */
                if (entry->kind == CLIP_PANEL_TYPE2_W200_H48) plus.top += tile_scale(window, 12);
                /* The one-line panel keeps the name in the middle, so its "+" goes to the left edge. */
                DrawText(context, TEXT("+"), -1, &plus, (entry->kind == CLIP_PANEL_TYPE1_W408_H24 ? DT_LEFT : DT_CENTER) |
                    DT_VCENTER | DT_SINGLELINE);
            }
            SelectObject(context, previous);
            if (CLIP_PANEL_IMAGE_ONLY(entry->kind)) {
                RECT label = text_bounds;
                if (label_font == NULL) label_font = CreateFont(-tile_scale(window, 16), 0, 0, 0, FW_MEDIUM,
                    FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH, TEXT("Segoe UI"));
                previous = SelectObject(context, label_font);
                label.top = (text_bounds.top + text_bounds.bottom) / 2 + tile_scale(window, 20);
                SetTextColor(context, RGB(128, 128, 128));
                DrawText(context, TEXT("image only"), -1, &label, DT_CENTER | DT_WORDBREAK | DT_NOPREFIX);
                SelectObject(context, previous);
            }
            if (entry->kind >= CLIP_PANEL_TYPE1_W408_H24 && entry->kind <= CLIP_PANEL_TYPE_COUNT) {
                RECT name = text_bounds;
                TCHAR name_text[64];
                BOOL narrow = name.right - name.left < tile_scale(window, 150);
                BOOL one_line = bounds.bottom - bounds.top <= tile_scale(window, 24);
                if (name_font == NULL) name_font = CreateFont(-tile_scale(window, 11), 0, 0, 0, FW_NORMAL,
                    FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                    CLEARTYPE_QUALITY, DEFAULT_PITCH, TEXT("Segoe UI"));
                if (narrow) {
                    /* Two short lines: TYPE5_ / W96_H200 */
                    const TCHAR *base = clip_panel_names[entry->kind - 1];
                    const TCHAR *cut = _tcschr(base, TEXT('_'));
                    int head = cut != NULL ? (int)(cut - base) + 1 : lstrlen(base);
                    TCHAR head_text[16];
                    lstrcpyn(head_text, base, head + 1);
                    wsprintf(name_text, TEXT("%s\r\n%s"), head_text, base + head);
                } else lstrcpy(name_text, clip_panel_names[entry->kind - 1]);

                previous = SelectObject(context, name_font);
                SetTextColor(context, RGB(128, 128, 128));
                DrawText(context, name_text, -1, &name, DT_CENTER | DT_NOPREFIX | (one_line ? DT_VCENTER | DT_SINGLELINE : DT_TOP));
                SelectObject(context, previous);
            }
        } else if (entry->image != NULL) {
            BITMAP bitmap;
            HBITMAP old_image;
            int width = text_bounds.right - text_bounds.left;
            int height = text_bounds.bottom - text_bounds.top;
            int source_width, source_height;
            if (source == NULL) source = CreateCompatibleDC(context);
            old_image = SelectObject(source, entry->image);
            GetObject(entry->image, sizeof(bitmap), &bitmap);
            source_width = bitmap.bmWidth;
            source_height = bitmap.bmHeight;
            if ((LONGLONG)source_width * height > (LONGLONG)source_height * width) {
                source_width = max(1, MulDiv(source_height, width, max(1, height)));
            } else {
                source_height = max(1, MulDiv(source_width, height, max(1, width)));
            }
            SetStretchBltMode(context, HALFTONE);
            SetBrushOrgEx(context, 0, 0, NULL);
            StretchBlt(context, text_bounds.left, text_bounds.top, width, height, source,
                (bitmap.bmWidth - source_width) / 2, (bitmap.bmHeight - source_height) / 2,
                source_width, source_height, SRCCOPY);
            SelectObject(source, old_image);
        } else {
            tile_draw_text(context, text_bounds, entry->text, view->keyword,
                matched ? RGB(0, 0, 0) : dark_mode_get_color(COLOR_WINDOWTEXT));
        }
        RestoreDC(context, -1);
        if (show_category) {
            TCHAR label[] = { tile_category(entry->item), TEXT('\0') };
            SaveDC(context);
            if (!draw_circle_smooth(context, badge.left, badge.top, badge.right, badge.bottom,
                category_colors[tile_category_index(label[0])])) {
                SelectObject(context, category_surfaces[tile_category_index(label[0])]);
                SelectObject(context, GetStockObject(NULL_PEN));
                Ellipse(context, badge.left, badge.top, badge.right, badge.bottom);
            }
            SelectObject(context, category_font);
            SetTextColor(context, RGB(255, 255, 255));
            DrawText(context, label, -1, &badge, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            RestoreDC(context, -1);
        }
        if (index == view->selected) {
            /* Thick highlight frame, drawn last so the content cannot cover it. */
            RECT frame = bounds;
            int thickness = tile_scale(window, 3), line;
            HBRUSH highlight = dark_mode_get_brush(COLOR_HIGHLIGHT);
            for (line = 0; line < thickness; line++) {
                FrameRect(context, &frame, highlight);
                InflateRect(&frame, -1, -1);
            }
            if (GetFocus() == window) {
                InflateRect(&bounds, -(thickness + 1), -(thickness + 1));
                DrawFocusRect(context, &bounds);
            }
        }
    }
    BitBlt(target, 0, 0, client.right, client.bottom, context, 0, 0, SRCCOPY);
    SelectObject(context, old_pen);
    SelectObject(context, old_font);
    SelectObject(context, old_bitmap);
    DeleteObject(pen);
    DeleteObject(surface);
    DeleteObject(search_surface);
    for (index = 0; index < CATEGORY_COUNT; index++) DeleteObject(category_surfaces[index]);
    DeleteObject(divider_surfaces[0]);
    DeleteObject(divider_surfaces[1]);
    DeleteObject(category_font);
    DeleteObject(date_font);
    if (large != NULL) DeleteObject(large);
    if (label_font != NULL) DeleteObject(label_font);
    if (name_font != NULL) DeleteObject(name_font);
    if (source != NULL) DeleteDC(source);
    DeleteObject(buffer);
    DeleteDC(context);
}

static int tile_range_gap(int first_low, int first_high, int second_low, int second_high)
{
    return max(0, max(first_low, second_low) - min(first_high, second_high));
}

/*
 * Favorites/samples arrow-key target: the nearest tile on screen in that direction (the "+" panels follow the clips,
 * so list order says nothing about the screen position).
 */
static int tile_neighbor(const TILE_VIEW *view, WPARAM key)
{
    const RECT *from = &view->entries[view->selected].bounds;
    BOOL horizontal = key == VK_LEFT || key == VK_RIGHT;
    BOOL forward = key == VK_RIGHT || key == VK_DOWN;
    int from_x = (from->left + from->right) / 2, from_y = (from->top + from->bottom) / 2;
    int best = -1, best_cost = INT_MAX, index;
    for (index = 0; index < view->count; index++) {
        const RECT *to = &view->entries[index].bounds;
        int to_x = (to->left + to->right) / 2, to_y = (to->top + to->bottom) / 2;
        int along, across, cost;
        if (index == view->selected || IsRectEmpty(to)) continue;
        if (horizontal) {
            if (forward ? !(to->left > from->left && to_x > from_x) : !(to->left < from->left && to_x < from_x)) continue;
            along = forward ? max(0, to->left - from->right) : max(0, from->left - to->right);
            across = tile_range_gap(from->top, from->bottom, to->top, to->bottom);
            cost = along + across * 4 + abs(to_y - from_y) / 2;
        } else {
            if (forward ? !(to->top > from->top && to_y > from_y) : !(to->top < from->top && to_y < from_y)) continue;
            along = forward ? max(0, to->top - from->bottom) : max(0, from->top - to->bottom);
            across = tile_range_gap(from->left, from->right, to->left, to->right);
            cost = along + across * 4 + abs(to_x - from_x) / 2;
        }
        if (cost < best_cost) {
            best_cost = cost;
            best = index;
        }
    }
    return best;
}

/*
 * History arrow-key target. The clips are stored newest first. Vertical layout: Up/Down walk the clips in time order
 * (Up = newer, Down = older) but text clips and image clips are separate sequences (text stays among text, image
 * among images); Left/Right jump to the neighbouring column. Horizontal layout: Left/Right walk all clips in time
 * order (Left = newer, Right = older), Up/Down jump to the neighbouring row. Nothing wraps around.
 */
static int tile_history_neighbor(const TILE_VIEW *view, WPARAM key)
{
    const RECT *from = &view->entries[view->selected].bounds;
    BOOL by_time = view->vertical ? key == VK_UP || key == VK_DOWN : key == VK_LEFT || key == VK_RIGHT;
    BOOL forward = key == VK_DOWN || key == VK_RIGHT;
    int from_x = (from->left + from->right) / 2, from_y = (from->top + from->bottom) / 2;
    int from_band, target_band = 0, best = -1, best_cost = INT_MAX, index;
    BOOL found = FALSE;
    if (by_time) {
        int next = view->selected;
        BOOL image = view->entries[view->selected].image != NULL;
        do {
            next += forward ? 1 : -1;
        } while (view->vertical && next >= 0 && next < view->count && (view->entries[next].image != NULL) != image);
        return next >= 0 && next < view->count ? next : -1;
    }
    if (view->bands == NULL) return -1;
    from_band = view->bands[view->selected];
    for (index = 0; index < view->count; index++) {
        int band = view->bands[index];
        if (IsRectEmpty(&view->entries[index].bounds) || (forward ? band <= from_band : band >= from_band)) continue;
        if (!found || (forward ? band < target_band : band > target_band)) {
            target_band = band;
            found = TRUE;
        }
    }
    for (index = 0; found && index < view->count; index++) {
        const RECT *to = &view->entries[index].bounds;
        int to_x = (to->left + to->right) / 2, to_y = (to->top + to->bottom) / 2;
        /* keep the position across the band: the same height between columns, the same x between rows */
        int cost = view->vertical ? abs(to_y - from_y) * 16 + abs(to_x - from_x) :
            abs(to_x - from_x) * 16 + abs(to_y - from_y);
        if (IsRectEmpty(to) || view->bands[index] != target_band) continue;
        if (cost < best_cost) {
            best_cost = cost;
            best = index;
        }
    }
    return best;
}

/* Scrolls only when the selected tile is not completely on screen, and only as far as needed. */
static void tile_reveal(HWND window, TILE_VIEW *view)
{
    RECT client;
    const RECT *bounds = &view->entries[view->selected].bounds;
    int top_margin = tile_scale(window, 40), bottom_margin = tile_scale(window, 12);
    GetClientRect(window, &client);
    if (bounds->top < view->offset) view->offset = bounds->top - top_margin;
    else if (bounds->bottom > view->offset + client.bottom) view->offset = bounds->bottom + bottom_margin - client.bottom;
    else return;
    view->offset = max(0, min(view->offset, view->height - client.bottom));
    SetScrollPos(window, SB_VERT, view->offset, TRUE);
    view->offset = GetScrollPos(window, SB_VERT);
}

/* Moves the keyboard focus here (from the search box). Without a selection, the first fully visible clip is selected. */
void tileview_focus(HWND window)
{
    TILE_VIEW *view = (TILE_VIEW *)GetWindowLongPtr(window, GWLP_USERDATA);
    RECT client;
    int index;
    if (view == NULL) return;
    SetFocus(window);
    if (view->count > 0 && (view->selected < 0 || view->selected >= view->count)) {
        GetClientRect(window, &client);
        view->selected = 0;
        for (index = 0; index < view->count; index++) {
            const RECT *bounds = &view->entries[index].bounds;
            if (!IsRectEmpty(bounds) && bounds->top >= view->offset && bounds->bottom <= view->offset + client.bottom) {
                view->selected = index;
                break;
            }
        }
        tile_reveal(window, view);
    }
    InvalidateRect(window, NULL, FALSE);
}

static LRESULT CALLBACK tile_proc(HWND window, UINT message, WPARAM parameter, LPARAM data)
{
    TILE_VIEW *view = (TILE_VIEW *)GetWindowLongPtr(window, GWLP_USERDATA);
    SCROLLINFO scroll;
    POINT point;
    int index;
    if (message == WM_CREATE) {
        view = mem_calloc(sizeof(TILE_VIEW));
        if (view == NULL) return -1;
        view->selected = -1;
        view->font = CreateFont(-MulDiv(9, GetDpiForWindow(window), 72), 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH, TEXT("Segoe UI"));
        SetWindowLongPtr(window, GWLP_USERDATA, (LONG_PTR)view);
        return 0;
    }
    if (view == NULL) return DefWindowProc(window, message, parameter, data);
    switch (message) {
    case WM_SIZE:
        tile_layout(window, view);
        return 0;
    case WM_DPICHANGED_AFTERPARENT:
        if (view->font != NULL) DeleteObject(view->font);
        view->font = CreateFont(-MulDiv(9, GetDpiForWindow(window), 72), 0, 0, 0, FW_NORMAL,
            FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH, TEXT("Segoe UI"));
        tile_layout(window, view);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        {
            PAINTSTRUCT paint;
            HDC context = BeginPaint(window, &paint);
            tile_paint(window, view, context);
            EndPaint(window, &paint);
        }
        return 0;
    case WM_PRINTCLIENT:
        tile_paint(window, view, (HDC)parameter);
        return 0;
    case WM_MOUSEWHEEL:
    case WM_VSCROLL:
        ZeroMemory(&scroll, sizeof(scroll));
        scroll.cbSize = sizeof(scroll);
        scroll.fMask = SIF_ALL;
        GetScrollInfo(window, SB_VERT, &scroll);
        if (message == WM_MOUSEWHEEL) {
            scroll.nPos -= GET_WHEEL_DELTA_WPARAM(parameter) / WHEEL_DELTA * tile_scale(window, 72);
        } else {
            switch (LOWORD(parameter)) {
            case SB_LINEUP: scroll.nPos -= tile_scale(window, 32); break;
            case SB_LINEDOWN: scroll.nPos += tile_scale(window, 32); break;
            case SB_PAGEUP: scroll.nPos -= scroll.nPage; break;
            case SB_PAGEDOWN: scroll.nPos += scroll.nPage; break;
            case SB_THUMBTRACK: scroll.nPos = scroll.nTrackPos; break;
            case SB_TOP: scroll.nPos = 0; break;
            case SB_BOTTOM: scroll.nPos = scroll.nMax; break;
            }
        }
        scroll.fMask = SIF_POS;
        SetScrollInfo(window, SB_VERT, &scroll, TRUE);
        view->offset = GetScrollPos(window, SB_VERT);
        InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_LBUTTONUP:
    case WM_RBUTTONUP:
        point.x = GET_X_LPARAM(data);
        point.y = GET_Y_LPARAM(data) + view->offset;
        for (index = 0; index < view->count; index++) {
            if (PtInRect(&view->entries[index].bounds, point)) {
                TILE_ENTRY *entry = &view->entries[index];
                UINT notification = message == WM_LBUTTONUP ? WM_TILE_PASTE : WM_TILE_FAVORITE;
                view->selected = index;
                SetFocus(window);
                InvalidateRect(window, NULL, FALSE);
                if (view->samples) {
                    if (message != WM_LBUTTONUP) return 0;
                    if (entry->item != NULL && point.x >= entry->bounds.right - tile_scale(window, 24) &&
                        point.y < entry->bounds.top + tile_scale(window, 24)) {
                        return SendMessage(GetParent(window), WM_TILE_DEBUG_DELETE, entry->kind, (LPARAM)entry->item);
                    }
                    return SendMessage(GetParent(window), entry->item == NULL ? WM_TILE_DEBUG_NEW : WM_TILE_SAMPLE,
                        entry->kind, (LPARAM)entry->item);
                }
                if (view->favorites) {
                    notification = entry->item == NULL ? WM_TILE_NEW : message == WM_RBUTTONUP ? WM_TILE_EDIT : WM_TILE_PASTE;
                    if (entry->item != NULL && message == WM_LBUTTONUP &&
                        point.x >= entry->bounds.right - tile_scale(window, 24) &&
                        point.y < entry->bounds.top + tile_scale(window, 24)) notification = WM_TILE_DELETE;
                }
                return SendMessage(GetParent(window), notification, entry->kind, (LPARAM)entry->item);
            }
        }
        return 0;
    case WM_KEYDOWN:
        if (parameter == VK_UP || parameter == VK_LEFT || parameter == VK_DOWN || parameter == VK_RIGHT) {
            if (view->count > 0) {
                int next = view->selected >= 0 && view->selected < view->count ?
                    (view->favorites ? tile_neighbor(view, parameter) : tile_history_neighbor(view, parameter)) : 0;
                if (next >= 0 && next != view->selected) {
                    view->selected = next;
                    tile_reveal(window, view);
                }
                InvalidateRect(window, NULL, FALSE);
            }
            return 0;
        }
        if (parameter == VK_RETURN && view->selected >= 0 && view->selected < view->count) {
            TILE_ENTRY *entry = &view->entries[view->selected];
            if (!view->favorites && !view->samples) return SendMessage(GetParent(window), WM_TILE_PASTE, entry->kind, (LPARAM)entry->item);
            return SendMessage(GetParent(window), view->samples ? (entry->item == NULL ? WM_TILE_DEBUG_NEW : WM_TILE_SAMPLE) :
                entry->item == NULL ? WM_TILE_NEW : WM_TILE_PASTE, entry->kind, (LPARAM)entry->item);
        }
        break;
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        InvalidateRect(window, NULL, FALSE);
        return 0;
    case WM_NCDESTROY:
        tile_clear(view);
        mem_free(&view->positions);
        if (view->font != NULL) DeleteObject(view->font);
        mem_free(&view);
        SetWindowLongPtr(window, GWLP_USERDATA, 0);
        break;
    }
    return DefWindowProc(window, message, parameter, data);
}

HWND tileview_create(HINSTANCE instance, HWND parent, int identifier)
{
    WNDCLASS descriptor;
    ZeroMemory(&descriptor, sizeof(descriptor));
    descriptor.lpfnWndProc = tile_proc;
    descriptor.hInstance = instance;
    descriptor.hCursor = LoadCursor(NULL, IDC_ARROW);
    descriptor.lpszClassName = TEXT("ClipMasterTiles");
    if (!RegisterClass(&descriptor) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return NULL;
    }
    return CreateWindowEx(0, descriptor.lpszClassName, TEXT(""),
        WS_CHILD | WS_TABSTOP | WS_VSCROLL | WS_CLIPSIBLINGS, 0, 0, 0, 0,
        parent, (HMENU)(INT_PTR)identifier, instance, NULL);
}
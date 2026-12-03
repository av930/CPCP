#define _INC_OLE
#include <windows.h>
#undef _INC_OLE
#include <tchar.h>
#include <shlwapi.h>
#include "General.h"
#include "Memory.h"
#include "Data.h"
#include "DarkMode.h"
#include "ClipHandler.h"
#include "gdip.h"

#define WINDOW_TITLE TEXT("ClipMaster")

#define ID_HANDLER_FAVORITE   (CLIP_HANDLER_FAVORITE)
#define ID_HANDLER_REMOVE     (CLIP_HANDLER_REMOVE)
#define ID_HANDLER_SAVE       (CLIP_HANDLER_SAVE)
#define ID_HANDLER_UPDATE     (CLIP_HANDLER_UPDATE)
#define ID_HANDLER_MARK       10
#define ID_HANDLER_TITLE      11
#define ID_HANDLER_EDIT       12
#define ID_HANDLER_VIEW       13
#define ID_HANDLER_ROTATE     14
#define ID_HANDLER_FLIP       15

/* What the clip holds decides the lower half of the window: a text box, a picture, or nothing. */
enum { HANDLER_OTHER, HANDLER_TEXT, HANDLER_IMAGE };
enum { TRANSFORM_ROTATE, TRANSFORM_FLIP_HORIZONTAL, TRANSFORM_FLIP_VERTICAL };

typedef struct {
    int choice;
    BOOL done;
    int mode;
    HBITMAP image;              /* image clip: the picture as shown, a 32bpp top-down DIB section */
    BOOL flip_vertical;         /* the next flip is top-bottom (otherwise left-right) */
    DATA_INFO *updated;
    HFONT font, mark_font, title_font;
} CLIP_HANDLER;

static BOOL handler_format_is_encoded(const DATA_INFO *format)
{
    const TCHAR *name = format->format_name;
    return format->format == CF_TIFF || (name != NULL &&
        (!lstrcmpi(name, TEXT("PNG")) || !lstrcmpi(name, TEXT("JFIF")) || !lstrcmpi(name, TEXT("JPEG")) ||
         !lstrcmpi(name, TEXT("GIF")) || !lstrcmpi(name, TEXT("TIFF")) || StrStrI(name, TEXT("image/"))));
}

/* Copy raw text with every line break as CR LF, which is what an edit control needs. */
static TCHAR *handler_crlf(const WCHAR *raw, int length)
{
    TCHAR *text;
    int index, extra = 0, out = 0;
    for (index = 0; index < length; index++) {
        if (raw[index] == L'\n' && (index == 0 || raw[index - 1] != L'\r')) extra++;
    }
    text = mem_alloc((length + extra + 1) * sizeof(TCHAR));
    if (text == NULL) return NULL;
    for (index = 0; index < length; index++) {
        if (raw[index] == L'\n' && (index == 0 || raw[index - 1] != L'\r')) text[out++] = TEXT('\r');
        text[out++] = raw[index];
    }
    text[out] = TEXT('\0');
    return text;
}

/* The text of a clip (Unicode preferred, else ANSI) for the edit box; NULL when the clip has no readable text. */
static TCHAR *handler_clip_text(const DATA_INFO *item)
{
    const DATA_INFO *format, *unicode = NULL, *ansi = NULL, *source;
    const void *memory;
    SIZE_T available;
    TCHAR *text = NULL;
    for (format = item->child; format != NULL; format = format->next) {
        if (format->data == NULL) continue;
        if (format->format == CF_UNICODETEXT && unicode == NULL) unicode = format;
        else if (format->format == CF_TEXT && ansi == NULL) ansi = format;
    }
    source = unicode != NULL ? unicode : ansi;
    if (source == NULL) return NULL;
    available = min(GlobalSize(source->data), source->size);
    memory = GlobalLock(source->data);
    if (memory == NULL) return NULL;
    if (source == unicode) {
        const WCHAR *raw = (const WCHAR *)memory;
        int length = 0;
        while ((SIZE_T)length < available / sizeof(WCHAR) && raw[length]) length++;
        text = handler_crlf(raw, length);
    } else {
        const char *raw = (const char *)memory;
        int count = 0, length;
        WCHAR *wide;
        while ((SIZE_T)count < available && raw[count]) count++;
        length = count > 0 ? MultiByteToWideChar(CP_ACP, 0, raw, count, NULL, 0) : 0;
        wide = mem_alloc((length + 1) * sizeof(WCHAR));
        if (wide != NULL) {
            if (length > 0) MultiByteToWideChar(CP_ACP, 0, raw, count, wide, length);
            text = handler_crlf(wide, length);
            mem_free(&wide);
        }
    }
    GlobalUnlock(source->data);
    return text;
}

static HBITMAP handler_bitmap_to_section(HBITMAP source)
{
    BITMAP bitmap;
    void *bits = NULL;
    HBITMAP result;
    HDC screen, from, to;
    HGDIOBJ old_from, old_to;
    BOOL copied;
    if (!GetObject(source, sizeof(bitmap), &bitmap) || bitmap.bmWidth <= 0 || bitmap.bmHeight <= 0 ||
        (ULONGLONG)bitmap.bmWidth * bitmap.bmHeight > 67108864) return NULL;
    result = image_create_section(bitmap.bmWidth, bitmap.bmHeight, &bits);
    if (result == NULL) return NULL;
    screen = GetDC(NULL);
    from = CreateCompatibleDC(screen);
    to = CreateCompatibleDC(screen);
    old_from = SelectObject(from, source);
    old_to = SelectObject(to, result);
    copied = BitBlt(to, 0, 0, bitmap.bmWidth, bitmap.bmHeight, from, 0, 0, SRCCOPY);
    SelectObject(to, old_to);
    SelectObject(from, old_from);
    DeleteDC(to);
    DeleteDC(from);
    ReleaseDC(NULL, screen);
    if (!copied) { DeleteObject(result); return NULL; }
    return result;
}

/* The first picture of a clip that can be decoded, at full size; NULL when the clip has none. */
static HBITMAP handler_clip_image(const DATA_INFO *item)
{
    const DATA_INFO *format;
    for (format = item->child; format != NULL; format = format->next) {
        HBITMAP image = NULL;
        BOOL packed = format->format == CF_DIB || format->format == CF_DIBV5;
        if (format->data == NULL) continue;
        if (format->format == CF_BITMAP) {
            image = handler_bitmap_to_section((HBITMAP)format->data);
        } else if (packed || handler_format_is_encoded(format)) {
            const BYTE *bytes = GlobalLock(format->data);
            if (bytes != NULL) {
                DWORD size = (DWORD)min(GlobalSize(format->data), format->size);
                image = packed ? image_dib_to_section(bytes, size) : image_encoded_to_section(bytes, size);
                GlobalUnlock(format->data);
            }
        }
        if (image != NULL) return image;
    }
    return NULL;
}

/* Rotate 90 degrees to the right, or mirror, returning a new picture (NULL on failure). */
static HBITMAP handler_transform(HBITMAP source, int transform)
{
    DIBSECTION section;
    const DWORD *from;
    DWORD *to;
    void *bits = NULL;
    HBITMAP result;
    int width, height, x, y;
    if (GetObject(source, sizeof(section), &section) != sizeof(section) || section.dsBm.bmBits == NULL) return NULL;
    width = section.dsBm.bmWidth;
    height = section.dsBm.bmHeight;
    from = (const DWORD *)section.dsBm.bmBits;
    result = transform == TRANSFORM_ROTATE ? image_create_section(height, width, &bits) :
        image_create_section(width, height, &bits);
    if (result == NULL) return NULL;
    to = (DWORD *)bits;
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            DWORD pixel = from[(SIZE_T)y * width + x];
            if (transform == TRANSFORM_ROTATE) to[(SIZE_T)x * height + (height - 1 - y)] = pixel;
            else if (transform == TRANSFORM_FLIP_HORIZONTAL) to[(SIZE_T)y * width + (width - 1 - x)] = pixel;
            else to[(SIZE_T)(height - 1 - y) * width + x] = pixel;
        }
    }
    return result;
}

/* A new clip holding one format; takes over memory on success and frees it on failure. */
static DATA_INFO *handler_make_item(UINT type, TCHAR *name, HGLOBAL memory, DWORD size)
{
    DATA_INFO *item = data_create_item(NULL, TRUE, NULL);
    DATA_INFO *format = data_create_data(type, name, memory, size, FALSE, NULL);
    if (item == NULL || format == NULL) {
        if (format != NULL) data_free(format);
        else GlobalFree(memory);
        data_free(item);
        return NULL;
    }
    item->child = format;
    return item;
}

static DATA_INFO *handler_text_item(HWND window)
{
    HWND edit = GetDlgItem(window, ID_HANDLER_EDIT);
    int length = GetWindowTextLength(edit);
    HGLOBAL memory;
    TCHAR *text;
    if (length == 0) return NULL;
    memory = GlobalAlloc(GMEM_MOVEABLE, (length + 1) * sizeof(TCHAR));
    text = memory ? GlobalLock(memory) : NULL;
    if (text == NULL) { if (memory) GlobalFree(memory); return NULL; }
    GetWindowText(edit, text, length + 1);
    GlobalUnlock(memory);
    return handler_make_item(CF_UNICODETEXT, TEXT("UNICODE TEXT"), memory, (length + 1) * sizeof(TCHAR));
}

/* The shown picture as a packed 24bpp DIB clip (the alpha channel is dropped; transparency was made white on load). */
static DATA_INFO *handler_image_item(HBITMAP image)
{
    DIBSECTION section;
    BITMAPINFOHEADER *header;
    BYTE *bytes;
    HGLOBAL memory;
    ULONGLONG total;
    DWORD stride;
    int width, height, x, y;
    if (GetObject(image, sizeof(section), &section) != sizeof(section) || section.dsBm.bmBits == NULL) return NULL;
    width = section.dsBm.bmWidth;
    height = section.dsBm.bmHeight;
    stride = ((DWORD)width * 3 + 3) & ~3U;
    total = sizeof(BITMAPINFOHEADER) + (ULONGLONG)stride * height;
    if (total > MAXDWORD) return NULL;
    memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, (SIZE_T)total);
    bytes = memory ? GlobalLock(memory) : NULL;
    if (bytes == NULL) { if (memory) GlobalFree(memory); return NULL; }
    header = (BITMAPINFOHEADER *)bytes;
    header->biSize = sizeof(BITMAPINFOHEADER);
    header->biWidth = width;
    header->biHeight = height;
    header->biPlanes = 1;
    header->biBitCount = 24;
    header->biCompression = BI_RGB;
    header->biSizeImage = stride * height;
    for (y = 0; y < height; y++) {
        const BYTE *from = (const BYTE *)section.dsBm.bmBits + (SIZE_T)y * section.dsBm.bmWidthBytes;
        BYTE *to = bytes + sizeof(BITMAPINFOHEADER) + (SIZE_T)(height - 1 - y) * stride;
        for (x = 0; x < width; x++) {
            to[x * 3] = from[x * 4];
            to[x * 3 + 1] = from[x * 4 + 1];
            to[x * 3 + 2] = from[x * 4 + 2];
        }
    }
    GlobalUnlock(memory);
    return handler_make_item(CF_DIB, TEXT("DIB"), memory, (DWORD)total);
}

/* Paint the picture, shrunk to fit when it is larger than the box, centered on white. */
static void handler_draw_view(const DRAWITEMSTRUCT *draw, HBITMAP image)
{
    BITMAP bitmap;
    RECT area = draw->rcItem;
    int area_width = area.right - area.left, area_height = area.bottom - area.top;
    int width, height;
    HDC source;
    HGDIOBJ old;
    FillRect(draw->hDC, &area, (HBRUSH)GetStockObject(WHITE_BRUSH));
    if (image == NULL || !GetObject(image, sizeof(bitmap), &bitmap)) return;
    width = bitmap.bmWidth;
    height = bitmap.bmHeight;
    if (width > area_width || height > area_height) {
        if ((LONGLONG)width * area_height > (LONGLONG)height * area_width) {
            height = max(1, MulDiv(height, area_width, width));
            width = area_width;
        } else {
            width = max(1, MulDiv(width, area_height, height));
            height = area_height;
        }
    }
    source = CreateCompatibleDC(draw->hDC);
    old = SelectObject(source, image);
    SetStretchBltMode(draw->hDC, HALFTONE);
    SetBrushOrgEx(draw->hDC, 0, 0, NULL);
    StretchBlt(draw->hDC, area.left + (area_width - width) / 2, area.top + (area_height - height) / 2, width, height,
        source, 0, 0, bitmap.bmWidth, bitmap.bmHeight, SRCCOPY);
    SelectObject(source, old);
    DeleteDC(source);
}

static int handler_scale(HWND window, int value)
{
    return MulDiv(value, GetDpiForWindow(window), 96);
}

static HWND handler_control(HWND owner, const TCHAR *type, const TCHAR *text, DWORD style, int id, HFONT font)
{
    HWND control = CreateWindowEx(0, type, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, owner,
        (HMENU)(INT_PTR)id, (HINSTANCE)GetWindowLongPtr(owner, GWLP_HINSTANCE), NULL);
    SendMessage(control, WM_SETFONT, (WPARAM)font, TRUE);
    return control;
}

static HFONT handler_font(HWND window, const TCHAR *face, int points)
{
    return CreateFont(-MulDiv(points, GetDpiForWindow(window), 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
}

static void handler_layout(HWND window, int mode)
{
    int margin = handler_scale(window, 24), gap = handler_scale(window, 12);
    int button_height = handler_scale(window, 40);
    int content_margin = handler_scale(window, 36);
    int small_top = handler_scale(window, 388), small_height = handler_scale(window, 30);
    RECT client;
    int width, top;
    GetClientRect(window, &client);
    width = (client.right - margin * 2 - gap * 2) / 3;
    top = handler_scale(window, 90);
    MoveWindow(GetDlgItem(window, ID_HANDLER_MARK), margin, handler_scale(window, 20), handler_scale(window, 40),
        handler_scale(window, 44), TRUE);
    MoveWindow(GetDlgItem(window, ID_HANDLER_TITLE), margin + handler_scale(window, 38), handler_scale(window, 28),
        client.right - margin * 2 - handler_scale(window, 38), handler_scale(window, 32), TRUE);
    MoveWindow(GetDlgItem(window, ID_HANDLER_FAVORITE), margin, top, width, button_height, TRUE);
    MoveWindow(GetDlgItem(window, ID_HANDLER_REMOVE), margin + width + gap, top, width, button_height, TRUE);
    MoveWindow(GetDlgItem(window, ID_HANDLER_SAVE), margin + (width + gap) * 2, top, width, button_height, TRUE);
    if (mode == HANDLER_OTHER) return;
    MoveWindow(GetDlgItem(window, mode == HANDLER_TEXT ? ID_HANDLER_EDIT : ID_HANDLER_VIEW), content_margin,
        handler_scale(window, 160), client.right - content_margin * 2, handler_scale(window, 212), TRUE);
    if (mode == HANDLER_TEXT) {
        int update_width = handler_scale(window, 120);
        MoveWindow(GetDlgItem(window, ID_HANDLER_UPDATE), (client.right - update_width) / 2, small_top,
            update_width, small_height, TRUE);
    } else {
        int small_width = handler_scale(window, 92), small_gap = handler_scale(window, 10);
        int left = (client.right - small_width * 3 - small_gap * 2) / 2;
        MoveWindow(GetDlgItem(window, ID_HANDLER_ROTATE), left, small_top, small_width, small_height, TRUE);
        MoveWindow(GetDlgItem(window, ID_HANDLER_FLIP), left + small_width + small_gap, small_top,
            small_width, small_height, TRUE);
        MoveWindow(GetDlgItem(window, ID_HANDLER_UPDATE), left + (small_width + small_gap) * 2, small_top,
            small_width, small_height, TRUE);
    }
}

/* rotate / flip: replace the shown picture by its transformed copy. Flip alternates left-right and top-bottom. */
static void handler_apply_transform(HWND window, CLIP_HANDLER *handler, int transform)
{
    HBITMAP changed = handler_transform(handler->image, transform);
    if (changed == NULL) { MessageBeep(MB_ICONERROR); return; }
    DeleteObject(handler->image);
    handler->image = changed;
    InvalidateRect(GetDlgItem(window, ID_HANDLER_VIEW), NULL, FALSE);
}

static LRESULT CALLBACK handler_proc(HWND window, UINT message, WPARAM parameter, LPARAM data)
{
    CLIP_HANDLER *handler = (CLIP_HANDLER *)GetWindowLongPtr(window, GWLP_USERDATA);
    if (message == WM_NCCREATE) {
        SetWindowLongPtr(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCT *)data)->lpCreateParams);
        return DefWindowProc(window, message, parameter, data);
    }
    if (handler == NULL) return DefWindowProc(window, message, parameter, data);
    switch (message) {
    case WM_DRAWITEM:
        if (parameter == ID_HANDLER_VIEW) {
            handler_draw_view((const DRAWITEMSTRUCT *)data, handler->image);
            return TRUE;
        }
        break;
    case WM_COMMAND:
        if (LOWORD(parameter) == ID_HANDLER_FAVORITE || LOWORD(parameter) == ID_HANDLER_REMOVE ||
            LOWORD(parameter) == ID_HANDLER_SAVE) {
            handler->choice = LOWORD(parameter);
            DestroyWindow(window);
        } else if (LOWORD(parameter) == ID_HANDLER_UPDATE) {
            DATA_INFO *updated = handler->mode == HANDLER_TEXT ? handler_text_item(window) :
                handler->mode == HANDLER_IMAGE ? handler_image_item(handler->image) : NULL;
            if (updated == NULL) { MessageBeep(MB_ICONERROR); return 0; }
            handler->updated = updated;
            handler->choice = CLIP_HANDLER_UPDATE;
            DestroyWindow(window);
        } else if (LOWORD(parameter) == ID_HANDLER_ROTATE && handler->mode == HANDLER_IMAGE) {
            handler_apply_transform(window, handler, TRANSFORM_ROTATE);
        } else if (LOWORD(parameter) == ID_HANDLER_FLIP && handler->mode == HANDLER_IMAGE) {
            handler_apply_transform(window, handler,
                handler->flip_vertical ? TRANSFORM_FLIP_VERTICAL : TRANSFORM_FLIP_HORIZONTAL);
            handler->flip_vertical = !handler->flip_vertical;
        } else if (LOWORD(parameter) == IDCANCEL) {
            DestroyWindow(window);
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        handler->done = TRUE;
        PostThreadMessage(GetCurrentThreadId(), WM_NULL, 0, 0);
        return 0;
    }
    return DefWindowProc(window, message, parameter, data);
}

int cliphandler_show(HINSTANCE instance, HWND owner, const DATA_INFO *item, DATA_INFO **updated)
{
    CLIP_HANDLER handler;
    WNDCLASS descriptor;
    const DWORD style = WS_CAPTION | WS_SYSMENU, extended = WS_EX_CONTROLPARENT | WS_EX_DLGMODALFRAME;
    HWND window, focus;
    RECT frame, owner_rect;
    MSG message;
    TCHAR *text;
    UINT dpi = GetDpiForWindow(owner);
    ZeroMemory(&handler, sizeof(handler));
    if (updated != NULL) *updated = NULL;
    text = handler_clip_text(item);
    if (text != NULL) handler.mode = HANDLER_TEXT;
    else if ((handler.image = handler_clip_image(item)) != NULL) handler.mode = HANDLER_IMAGE;
    ZeroMemory(&descriptor, sizeof(descriptor));
    descriptor.hInstance = instance;
    descriptor.lpszClassName = TEXT("ClipMasterHandler");
    descriptor.lpfnWndProc = handler_proc;
    descriptor.hCursor = LoadCursor(NULL, IDC_ARROW);
    descriptor.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    RegisterClass(&descriptor);
    SetRect(&frame, 0, 0, MulDiv(408, dpi, 96), MulDiv(handler.mode == HANDLER_OTHER ? 148 : 436, dpi, 96));
    AdjustWindowRectExForDpi(&frame, style, FALSE, extended, dpi);
    GetWindowRect(owner, &owner_rect);
    window = CreateWindowEx(extended, descriptor.lpszClassName, WINDOW_TITLE, style,
        (owner_rect.left + owner_rect.right - (frame.right - frame.left)) / 2,
        (owner_rect.top + owner_rect.bottom - (frame.bottom - frame.top)) / 2,
        frame.right - frame.left, frame.bottom - frame.top, owner, NULL, instance, &handler);
    if (window == NULL) {
        mem_free(&text);
        if (handler.image != NULL) DeleteObject(handler.image);
        return CLIP_HANDLER_CANCEL;
    }
    handler.font = handler_font(window, TEXT("Malgun Gothic"), 9);
    handler.mark_font = handler_font(window, TEXT("Segoe UI Symbol"), 22);
    handler.title_font = handler_font(window, TEXT("Malgun Gothic"), 13);
    handler_control(window, TEXT("STATIC"), TEXT("\x2713"), SS_CENTER, ID_HANDLER_MARK, handler.mark_font);
    handler_control(window, TEXT("STATIC"), TEXT("Clip Handler"), SS_LEFT, ID_HANDLER_TITLE, handler.title_font);
    focus = handler_control(window, TEXT("BUTTON"), TEXT("add favorite"), BS_PUSHBUTTON | WS_TABSTOP, ID_HANDLER_FAVORITE, handler.font);
    handler_control(window, TEXT("BUTTON"), TEXT("remove clip"), BS_PUSHBUTTON | WS_TABSTOP, ID_HANDLER_REMOVE, handler.font);
    handler_control(window, TEXT("BUTTON"), TEXT("save as file"), BS_PUSHBUTTON | WS_TABSTOP, ID_HANDLER_SAVE, handler.font);
    if (handler.mode == HANDLER_TEXT) {
        focus = handler_control(window, TEXT("EDIT"), TEXT(""),
            ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL | WS_TABSTOP, ID_HANDLER_EDIT, handler.font);
        SendMessage(focus, EM_SETLIMITTEXT, 1048576, 0);
        SetWindowText(focus, text);
        handler_control(window, TEXT("BUTTON"), TEXT("update clip"), BS_PUSHBUTTON | WS_TABSTOP, ID_HANDLER_UPDATE, handler.font);
    } else if (handler.mode == HANDLER_IMAGE) {
        handler_control(window, TEXT("STATIC"), TEXT(""), SS_OWNERDRAW, ID_HANDLER_VIEW, handler.font);
        focus = handler_control(window, TEXT("BUTTON"), TEXT("rotate"), BS_PUSHBUTTON | WS_TABSTOP, ID_HANDLER_ROTATE, handler.font);
        handler_control(window, TEXT("BUTTON"), TEXT("flip"), BS_PUSHBUTTON | WS_TABSTOP, ID_HANDLER_FLIP, handler.font);
        handler_control(window, TEXT("BUTTON"), TEXT("update clip"), BS_PUSHBUTTON | WS_TABSTOP, ID_HANDLER_UPDATE, handler.font);
    }
    mem_free(&text);
    handler_layout(window, handler.mode);
    dark_mode_set_window(window);
    EnableWindow(owner, FALSE);
    ShowWindow(window, SW_SHOW);
    SetFocus(focus);
    while (!handler.done) {
        int result = GetMessage(&message, NULL, 0, 0);
        if (result <= 0) { if (result == 0) PostQuitMessage((int)message.wParam); break; }
        if (!IsDialogMessage(window, &message)) { TranslateMessage(&message); DispatchMessage(&message); }
    }
    if (IsWindow(window)) DestroyWindow(window);
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
    DeleteObject(handler.font);
    DeleteObject(handler.mark_font);
    DeleteObject(handler.title_font);
    if (handler.image != NULL) DeleteObject(handler.image);
    if (updated != NULL) *updated = handler.updated;
    else data_free(handler.updated);
    return handler.choice;
}

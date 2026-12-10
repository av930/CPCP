#ifndef _INC_CM_HOTKEY_H
#define _INC_CM_HOTKEY_H
typedef struct {
    UINT modifiers;
    UINT key;
    BOOL caps;
} CM_HOTKEY;
BOOL cm_hotkey_parse(const TCHAR *text, CM_HOTKEY *hotkey);
void cm_hotkey_edit(HWND edit, HWND main_window);
BOOL cm_hotkey_capturing(void);
/* The PastePlus prefix ("Win", "Ctrl+Shift", ...): modifiers only. The PH buttons are started by the prefix plus F1..F9. */
BOOL cm_hotkey_parse_prefix(const TCHAR *text, CM_HOTKEY *hotkey);
void cm_hotkey_prefix_edit(HWND edit, HWND main_window);
#endif
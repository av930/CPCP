#ifndef _INC_PASTEPLUS_H
#define _INC_PASTEPLUS_H
#include "Data.h"
#define WM_PASTEPLUS_PASTE (WM_APP + 1150)
/* lParam: const OPTION_INFO * holding the edited paste handlers; the viewer applies and saves it, returns TRUE on success. */
#define WM_PASTEPLUS_APPLY_HANDLERS (WM_APP + 1153)
/* lParam: HandlerRun * with the exit code and output of a finished paste handler script; the pane owns and frees it. */
#define WM_PASTEPLUS_HANDLER_DONE (WM_APP + 1154)
#define PASTEPLUS_BUTTON_PRIMARY 0
#define PASTEPLUS_BUTTON_NORMAL 1
#define PASTEPLUS_BUTTON_DANGER 2
#define PASTEPLUS_BUTTON_ICON 3
#define PASTEPLUS_BUTTON_OLIVE 4
#define PASTEPLUS_BUTTON_FOLDER 5
#ifdef __cplusplus
extern "C" {
#endif
HWND pasteplus_create(HINSTANCE instance, HWND owner, int identifier);
HWND pasteplus_symbols_create(HINSTANCE instance, HWND owner, int identifier);
void pasteplus_refresh(HWND window, DATA_INFO *item);
/* Applies the edited paste handler rows if they changed; a null or missing window is ignored. */
void pasteplus_save_handlers(HWND window);
/* Presses the PH button of `row` (0 = PH1) as if it had been clicked; rows that are not defined are ignored. */
void pasteplus_run_handler(HWND window, int row);
/* Called when the viewer hides: applies the edited paste handler rows if they changed and restarts every PH button from the newest clip. */
void pasteplus_on_hide(HWND window);
/* Flat colored push button. The button needs BS_OWNERDRAW; its parent forwards WM_DRAWITEM to pasteplus_button_draw. */
void pasteplus_button_style(HWND button, int kind);
BOOL pasteplus_button_draw(const DRAWITEMSTRUCT *draw);
#ifdef __cplusplus
}
#endif
#endif
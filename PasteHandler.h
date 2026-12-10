/*
 * CPCP
 *
 * PasteHandler.h
 *
 * The PH buttons of the PastePlus tab (type, IF, CONDITION, TOOL DESCRIPTION, HANDLER) are kept in
 * PasteHandler.json next to CPCP.exe, so that the user can edit them with any text editor.
 */

#ifndef _INC_PASTEHANDLER_H
#define _INC_PASTEHANDLER_H

#include "Ini.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PASTEHANDLER_FILENAME			TEXT("PasteHandler.json")
/* The PH buttons are also started by <hotkey_prefix>+F1 .. <hotkey_prefix>+F9 (PH1 .. PH9); this prefix is stored in the file too. */
#define PASTEHANDLER_DEFAULT_PREFIX		TEXT("Win")

#define PASTEHANDLER_LOAD_OK			0
#define PASTEHANDLER_LOAD_MISSING		1
#define PASTEHANDLER_LOAD_INVALID		2

/* Full path of PasteHandler.json (the folder of CPCP.exe); path must hold MAX_PATH characters. */
void pastehandler_get_path(TCHAR *path);
/* Fills the fixed PH1/PH2 slots when they are empty and gives every visible row a valid type and IF. */
void pastehandler_defaults(OPTION_INFO *settings);
/* Reads PasteHandler.json into settings->config_handlers / config_handler_count; settings stays as it was unless OK. */
int pastehandler_load(OPTION_INFO *settings);
/* Writes PasteHandler.json. A file edited since it was last read or written is left alone (the edit wins). */
BOOL pastehandler_save(const OPTION_INFO *settings);
/* Re-reads the file when it was edited since it was last read or written: returns a PASTEHANDLER_LOAD_* value,
   or -1 when nothing changed. An invalid edit keeps settings and is retried on the next call. */
int pastehandler_reload(OPTION_INFO *settings);

#ifdef __cplusplus
}
#endif

#endif
/* End of source */

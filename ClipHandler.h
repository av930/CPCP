#ifndef _INC_CLIPHANDLER_H
#define _INC_CLIPHANDLER_H
#include <windows.h>
#include "Data.h"

#define CLIP_HANDLER_CANCEL   0
#define CLIP_HANDLER_FAVORITE 21
#define CLIP_HANDLER_REMOVE   22
#define CLIP_HANDLER_SAVE     23
#define CLIP_HANDLER_UPDATE   24

/*
 * Right-click menu of a history clip: add favorite / remove clip / save as file / update clip.
 * A text clip can be edited in place; an image clip can be rotated and flipped. "update clip" returns
 * CLIP_HANDLER_UPDATE and hands the edited clip (a new item, owned by the caller) over in *updated;
 * the original clip is not modified. Returns one of CLIP_HANDLER_*.
 */
int cliphandler_show(HINSTANCE instance, HWND owner, const DATA_INFO *item, DATA_INFO **updated);
#endif

/*
 * CPCP
 *
 * PasteHandler.c
 */

/* Include Files */
#define _INC_OLE
#include <windows.h>
#undef  _INC_OLE

#include "General.h"
#include <string.h>
#include "PasteHandler.h"

/* Define */
#define MAX_FILE_SIZE					(4 * 1024 * 1024)
#define MAX_HANDLERS					16
#define TYPE_COUNT						7

/* Global Variables */
static const WCHAR *const handler_types[TYPE_COUNT] = { L"Text", L"Image", L"Audio", L"HTML", L"File", L"Device", L"All" };
static FILETIME file_time;				// last write time of the file as it was last read or written

typedef struct {
	const WCHAR *p;
} JSON;

typedef struct {
	WCHAR *text;
	size_t length;
	size_t capacity;
	BOOL failed;
} BUFFER;

/*
 * pastehandler_get_path - PasteHandler.json is next to CPCP.exe
 */
void pastehandler_get_path(TCHAR *path)
{
	TCHAR *p, *r;

	GetModuleFileName(NULL, path, MAX_PATH - 1);
	for (p = r = path; *p != TEXT('\0'); p++) {
		if (*p == TEXT('\\') || *p == TEXT('/')) {
			r = p;
		}
	}
	*r = TEXT('\0');
	lstrcat(path, TEXT("\\") PASTEHANDLER_FILENAME);
}

static BOOL file_get_time(const TCHAR *path, FILETIME *time)
{
	WIN32_FILE_ATTRIBUTE_DATA data;

	if (GetFileAttributesEx(path, GetFileExInfoStandard, &data) == FALSE) {
		return FALSE;
	}
	*time = data.ftLastWriteTime;
	return TRUE;
}

// The file exists and was edited since it was last read or written.
static BOOL file_edited(const TCHAR *path)
{
	FILETIME time;

	return file_get_time(path, &time) && CompareFileTime(&time, &file_time) != 0;
}

/*
 * file_read - read a whole file (NUL terminated); NULL when it cannot be read or is too large
 */
static BYTE *file_read(const TCHAR *path, DWORD *size)
{
	HANDLE file;
	BYTE *data = NULL;
	DWORD read = 0;
	DWORD length;

	file = CreateFile(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (file == INVALID_HANDLE_VALUE) {
		return NULL;
	}
	length = GetFileSize(file, NULL);
	if (length != INVALID_FILE_SIZE && length <= MAX_FILE_SIZE &&
		(data = HeapAlloc(GetProcessHeap(), 0, length + 2)) != NULL) {
		if (ReadFile(file, data, length, &read, NULL) == FALSE || read != length) {
			HeapFree(GetProcessHeap(), 0, data);
			data = NULL;
		} else {
			data[length] = data[length + 1] = 0;
			*size = length;
		}
	}
	CloseHandle(file);
	return data;
}

/*
 * json_* - a small JSON reader; only what PasteHandler.json needs is kept, every other value is skipped
 */
static void json_space(JSON *json)
{
	while (*json->p == L' ' || *json->p == L'\t' || *json->p == L'\r' || *json->p == L'\n') {
		json->p++;
	}
}

static BOOL json_expect(JSON *json, const WCHAR c)
{
	json_space(json);
	if (*json->p != c) {
		return FALSE;
	}
	json->p++;
	return TRUE;
}

// a string value; out may be NULL to skip it, longer text is cut to size - 1 characters
static BOOL json_string(JSON *json, WCHAR *out, const int size)
{
	int length = 0;
	int i;

	if (json_expect(json, L'"') == FALSE) {
		return FALSE;
	}
	while (*json->p != L'"') {
		WCHAR c = *json->p;
		if (c < 0x20) {
			return FALSE;
		}
		json->p++;
		if (c == L'\\') {
			c = *json->p;
			if (c == L'\0') {
				return FALSE;
			}
			json->p++;
			switch (c) {
			case L'"': case L'\\': case L'/': break;
			case L'b': c = L'\b'; break;
			case L'f': c = L'\f'; break;
			case L'n': c = L'\n'; break;
			case L'r': c = L'\r'; break;
			case L't': c = L'\t'; break;
			case L'u':
				c = 0;
				for (i = 0; i < 4; i++) {
					WCHAR h = *json->p;
					if (h >= L'0' && h <= L'9') h -= L'0';
					else if (h >= L'a' && h <= L'f') h = h - L'a' + 10;
					else if (h >= L'A' && h <= L'F') h = h - L'A' + 10;
					else return FALSE;
					json->p++;
					c = (WCHAR)((c << 4) | h);
				}
				break;
			default: return FALSE;
			}
		}
		if (out != NULL && length < size - 1) {
			out[length++] = c;
		}
	}
	json->p++;
	if (out != NULL) {
		out[length] = L'\0';
	}
	return TRUE;
}

static BOOL json_skip(JSON *json, const int depth)
{
	const WCHAR *start;
	WCHAR open, close;

	json_space(json);
	if (depth > 32) {
		return FALSE;
	}
	switch (*json->p) {
	case L'"':
		return json_string(json, NULL, 0);
	case L'{':
	case L'[':
		open = *json->p++;
		close = open == L'{' ? L'}' : L']';
		json_space(json);
		if (*json->p == close) {
			json->p++;
			return TRUE;
		}
		for (;;) {
			if (open == L'{' && (json_string(json, NULL, 0) == FALSE || json_expect(json, L':') == FALSE)) {
				return FALSE;
			}
			if (json_skip(json, depth + 1) == FALSE) {
				return FALSE;
			}
			if (json_expect(json, L',') == FALSE) {
				return json_expect(json, close);
			}
		}
	}
	// number, true, false, null
	start = json->p;
	while (*json->p != L'\0' && wcschr(L",]} \t\r\n", *json->p) == NULL) {
		json->p++;
	}
	return json->p != start;
}

// one handler object; row < 0 reads the object without keeping it
static BOOL json_handler(JSON *json, OPTION_INFO *settings, const int row)
{
	WCHAR key[32];
	WCHAR *value;
	int size;

	if (json_expect(json, L'{') == FALSE) {
		return FALSE;
	}
	json_space(json);
	if (*json->p == L'}') {
		json->p++;
		return TRUE;
	}
	for (;;) {
		if (json_string(json, key, ARRAYSIZE(key)) == FALSE || json_expect(json, L':') == FALSE) {
			return FALSE;
		}
		json_space(json);
		value = NULL;
		size = 0;
		if (row >= 0 && *json->p == L'"') {
			if (lstrcmpi(key, L"type") == 0) {
				value = settings->config_handlers[row].type;
				size = ARRAYSIZE(settings->config_handlers[row].type);
			} else if (lstrcmpi(key, L"if") == 0) {
				value = settings->config_handlers[row].if_type;
				size = ARRAYSIZE(settings->config_handlers[row].if_type);
			} else if (lstrcmpi(key, L"condition") == 0) {
				value = settings->config_handlers[row].condition;
				size = ARRAYSIZE(settings->config_handlers[row].condition);
			} else if (lstrcmpi(key, L"description") == 0) {
				value = settings->config_handlers[row].formats;
				size = ARRAYSIZE(settings->config_handlers[row].formats);
			} else if (lstrcmpi(key, L"handler") == 0) {
				value = settings->config_handlers[row].script;
				size = ARRAYSIZE(settings->config_handlers[row].script);
			}
		}
		if ((value != NULL ? json_string(json, value, size) : json_skip(json, 2)) == FALSE) {
			return FALSE;
		}
		if (json_expect(json, L',') == FALSE) {
			return json_expect(json, L'}');
		}
	}
}

// the "handlers" array: returns the number of rows read, -1 when it is not valid
static int json_handlers(JSON *json, OPTION_INFO *settings)
{
	int count = 0;

	if (json_expect(json, L'[') == FALSE) {
		return -1;
	}
	json_space(json);
	if (*json->p == L']') {
		json->p++;
		return 0;
	}
	for (;;) {
		if (json_handler(json, settings, count < MAX_HANDLERS ? count : -1) == FALSE) {
			return -1;
		}
		count++;
		if (json_expect(json, L',') == FALSE) {
			return json_expect(json, L']') ? min(count, MAX_HANDLERS) : -1;
		}
	}
}

// the whole document: an object whose "handlers" member is the array of handlers
static BOOL json_document(JSON *json, OPTION_INFO *settings, int *count)
{
	WCHAR key[32];

	*count = 0;
	if (json_expect(json, L'{') == FALSE) {
		return FALSE;
	}
	json_space(json);
	if (*json->p == L'}') {
		json->p++;
		return TRUE;
	}
	for (;;) {
		if (json_string(json, key, ARRAYSIZE(key)) == FALSE || json_expect(json, L':') == FALSE) {
			return FALSE;
		}
		if (lstrcmpi(key, L"handlers") == 0) {
			if ((*count = json_handlers(json, settings)) < 0) {
				return FALSE;
			}
		} else if (lstrcmpi(key, L"hotkey_prefix") == 0) {
			if (json_string(json, settings->config_hotkey_phprefix, ARRAYSIZE(settings->config_hotkey_phprefix)) == FALSE) {
				return FALSE;
			}
		} else if (json_skip(json, 1) == FALSE) {
			return FALSE;
		}
		if (json_expect(json, L',') == FALSE) {
			return json_expect(json, L'}');
		}
	}
}

/*
 * normalize_rows - every visible row gets a type and an IF the PH buttons understand
 */
static void normalize_rows(OPTION_INFO *settings)
{
	int row, i;

	settings->config_handler_count = min(MAX_HANDLERS, max(3, settings->config_handler_count));
	for (row = 0; row < settings->config_handler_count; row++) {
		TCHAR *type = settings->config_handlers[row].type;
		TCHAR *if_type = settings->config_handlers[row].if_type;

		for (i = 0; i < TYPE_COUNT; i++) {
			if (lstrcmpi(type, handler_types[i]) == 0 || (i == 3 && lstrcmpi(type, L"RichText/HTML") == 0)) {
				break;
			}
		}
		lstrcpy(type, i < TYPE_COUNT ? handler_types[i] : row == 0 ? L"Image" : row == 1 ? L"Text" : L"All");
		lstrcpy(if_type, lstrcmpi(if_type, L"regexp") == 0 ? L"regexp" : L"none");
	}
}

static const WCHAR *const default_scripts[2] = { L"extract_text.ps1", L"remove_enter.ps1" };

// the default script of PH1 / PH2, next to CPCP.exe
static void default_script_path(const int row, TCHAR *path)
{
	TCHAR *r;

	pastehandler_get_path(path);
	for (r = path + lstrlen(path); r > path && *(r - 1) != TEXT('\\'); r--)
		;
	lstrcpyn(r, default_scripts[row], (int)(path + MAX_PATH - r));
}

// the handler text of that script: it gets the clip folder and the type only because the text asks for $clip and $type
static void default_script_text(const int row, TCHAR *script, const int size)
{
	TCHAR path[MAX_PATH], text[MAX_PATH + 32];

	default_script_path(row, path);
	wsprintf(text, wcschr(path, L' ') != NULL ? L"\"%s\" $clip $type" : L"%s $clip $type", path);
	lstrcpyn(script, text, size);
}

// An older file registers the bare script path for PH1 / PH2; without the variables they would get no clip.
static BOOL upgrade_default_rows(OPTION_INFO *settings)
{
	TCHAR path[MAX_PATH], quoted[MAX_PATH + 4];
	BOOL changed = FALSE;
	int row;

	for (row = 0; row < 2 && row < settings->config_handler_count; row++) {
		TCHAR *script = settings->config_handlers[row].script;

		default_script_path(row, path);
		wsprintf(quoted, L"\"%s\"", path);
		if (lstrcmpi(script, path) == 0 || lstrcmpi(script, quoted) == 0) {
			default_script_text(row, script, ARRAYSIZE(settings->config_handlers[row].script));
			changed = TRUE;
		}
	}
	return changed;
}

/*
 * pastehandler_defaults - PH1 and PH2 are fixed slots; an empty slot gets its default
 */
void pastehandler_defaults(OPTION_INFO *settings)
{
	static const WCHAR *const descriptions[2] = {
		L"\uD604\uC7AC clip image\uB85C\uBD80\uD130 text \uCD94\uCD9C",
		L"\uD604\uC7AC text clip\uC5D0\uC11C enter\uB97C \uC81C\uAC70\uD558\uC5EC 1\uC904\uB85C \uB9CC\uB4E4\uAE30" };
	int row;

	for (row = 0; row < 2; row++) {
		TCHAR *formats = settings->config_handlers[row].formats;
		TCHAR *script = settings->config_handlers[row].script;

		// PH1 once used the built-in text extraction
		if ((*formats != TEXT('\0') || *script != TEXT('\0')) && lstrcmpi(script, TEXT("builtin")) != 0) {
			continue;
		}
		lstrcpy(formats, descriptions[row]);
		default_script_text(row, script, ARRAYSIZE(settings->config_handlers[row].script));
	}
	normalize_rows(settings);
}

/*
 * pastehandler_load - read PasteHandler.json
 */
int pastehandler_load(OPTION_INFO *settings)
{
	TCHAR path[MAX_PATH];
	FILETIME time;
	BYTE *bytes;
	DWORD size = 0;
	WCHAR *text;
	OPTION_INFO *scratch;
	JSON json;
	int length, count, skip;
	int result = PASTEHANDLER_LOAD_INVALID;

	pastehandler_get_path(path);
	if (file_get_time(path, &time) == FALSE) {
		return PASTEHANDLER_LOAD_MISSING;
	}
	if ((bytes = file_read(path, &size)) == NULL) {
		return PASTEHANDLER_LOAD_INVALID;
	}
	skip = (size >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF) ? 3 : 0;
	text = HeapAlloc(GetProcessHeap(), 0, (size + 1) * sizeof(WCHAR));
	scratch = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(OPTION_INFO));
	if (text != NULL && scratch != NULL) {
		length = MultiByteToWideChar(CP_UTF8, 0, (const char *)bytes + skip, size - skip, text, size);
		text[length] = L'\0';
		lstrcpy(scratch->config_hotkey_phprefix, PASTEHANDLER_DEFAULT_PREFIX);
		json.p = text;
		if (json_document(&json, scratch, &count)) {
			json_space(&json);
			if (*json.p == L'\0') {
				CopyMemory(settings->config_handlers, scratch->config_handlers, sizeof(settings->config_handlers));
				settings->config_handler_count = count;
				lstrcpy(settings->config_hotkey_phprefix, scratch->config_hotkey_phprefix);
				normalize_rows(settings);
				file_time = time;
				if (upgrade_default_rows(settings)) {
					pastehandler_save(settings);
				}
				result = PASTEHANDLER_LOAD_OK;
			}
		}
	}
	if (scratch != NULL) HeapFree(GetProcessHeap(), 0, scratch);
	if (text != NULL) HeapFree(GetProcessHeap(), 0, text);
	HeapFree(GetProcessHeap(), 0, bytes);
	return result;
}

/*
 * buffer_* - growing UTF-16 text
 */
static void buffer_add(BUFFER *buffer, const WCHAR *text, const size_t length)
{
	if (buffer->failed) {
		return;
	}
	if (buffer->length + length + 1 > buffer->capacity) {
		size_t capacity = max(buffer->capacity * 2, buffer->length + length + 1024);
		WCHAR *grown = buffer->text == NULL ? HeapAlloc(GetProcessHeap(), 0, capacity * sizeof(WCHAR)) :
			HeapReAlloc(GetProcessHeap(), 0, buffer->text, capacity * sizeof(WCHAR));
		if (grown == NULL) {
			buffer->failed = TRUE;
			return;
		}
		buffer->text = grown;
		buffer->capacity = capacity;
	}
	CopyMemory(buffer->text + buffer->length, text, length * sizeof(WCHAR));
	buffer->length += length;
	buffer->text[buffer->length] = L'\0';
}

static void buffer_add_text(BUFFER *buffer, const WCHAR *text)
{
	buffer_add(buffer, text, lstrlen(text));
}

// a JSON string literal
static void buffer_add_string(BUFFER *buffer, const WCHAR *text)
{
	WCHAR escape[8];

	buffer_add(buffer, L"\"", 1);
	for (; *text != L'\0'; text++) {
		switch (*text) {
		case L'"': buffer_add(buffer, L"\\\"", 2); break;
		case L'\\': buffer_add(buffer, L"\\\\", 2); break;
		case L'\n': buffer_add(buffer, L"\\n", 2); break;
		case L'\r': buffer_add(buffer, L"\\r", 2); break;
		case L'\t': buffer_add(buffer, L"\\t", 2); break;
		default:
			if (*text < 0x20) {
				wsprintf(escape, L"\\u%04x", *text);
				buffer_add(buffer, escape, 6);
			} else {
				buffer_add(buffer, text, 1);
			}
		}
	}
	buffer_add(buffer, L"\"", 1);
}

static void buffer_add_member(BUFFER *buffer, const WCHAR *name, const WCHAR *value, const BOOL last)
{
	buffer_add_text(buffer, L"      \"");
	buffer_add_text(buffer, name);
	buffer_add_text(buffer, L"\": ");
	buffer_add_string(buffer, value);
	buffer_add_text(buffer, last ? L"\r\n" : L",\r\n");
}

/*
 * pastehandler_save - write PasteHandler.json
 */
BOOL pastehandler_save(const OPTION_INFO *settings)
{
	TCHAR path[MAX_PATH];
	BUFFER buffer = { NULL, 0, 0, FALSE };
	BYTE *utf8 = NULL, *old = NULL;
	DWORD old_size = 0, written = 0;
	int size = 0;
	int row;
	HANDLE file;
	BOOL saved = FALSE;

	pastehandler_get_path(path);
	if (file_edited(path)) {
		// the user edited the file by hand; it is read again when the PastePlus tab is shown
		return TRUE;
	}
	buffer_add_text(&buffer, L"{\r\n  \"hotkey_prefix\": ");
	buffer_add_string(&buffer, settings->config_hotkey_phprefix);
	buffer_add_text(&buffer, L",\r\n  \"handlers\": [\r\n");
	for (row = 0; row < settings->config_handler_count; row++) {
		buffer_add_text(&buffer, L"    {\r\n");
		buffer_add_member(&buffer, L"type", settings->config_handlers[row].type, FALSE);
		buffer_add_member(&buffer, L"if", settings->config_handlers[row].if_type, FALSE);
		buffer_add_member(&buffer, L"condition", settings->config_handlers[row].condition, FALSE);
		buffer_add_member(&buffer, L"description", settings->config_handlers[row].formats, FALSE);
		buffer_add_member(&buffer, L"handler", settings->config_handlers[row].script, TRUE);
		buffer_add_text(&buffer, row + 1 < settings->config_handler_count ? L"    },\r\n" : L"    }\r\n");
	}
	buffer_add_text(&buffer, L"  ]\r\n}\r\n");
	if (buffer.failed) {
		if (buffer.text != NULL) HeapFree(GetProcessHeap(), 0, buffer.text);
		return FALSE;
	}
	size = WideCharToMultiByte(CP_UTF8, 0, buffer.text, (int)buffer.length, NULL, 0, NULL, NULL);
	if (size > 0 && (utf8 = HeapAlloc(GetProcessHeap(), 0, size)) != NULL) {
		WideCharToMultiByte(CP_UTF8, 0, buffer.text, (int)buffer.length, (char *)utf8, size, NULL, NULL);
		old = file_read(path, &old_size);
		if (old != NULL && old_size == (DWORD)size && memcmp(old, utf8, size) == 0) {
			saved = TRUE;
		} else {
			file = CreateFile(path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
			if (file != INVALID_HANDLE_VALUE) {
				saved = WriteFile(file, utf8, size, &written, NULL) && written == (DWORD)size;
				CloseHandle(file);
				if (saved) {
					file_get_time(path, &file_time);
				}
			}
		}
	}
	if (old != NULL) HeapFree(GetProcessHeap(), 0, old);
	if (utf8 != NULL) HeapFree(GetProcessHeap(), 0, utf8);
	HeapFree(GetProcessHeap(), 0, buffer.text);
	return saved;
}

/*
 * pastehandler_reload - read the file again after the user edited it
 */
int pastehandler_reload(OPTION_INFO *settings)
{
	TCHAR path[MAX_PATH];

	pastehandler_get_path(path);
	if (file_edited(path) == FALSE) {
		return -1;
	}
	return pastehandler_load(settings);
}
/* End of source */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "native_disk.h"

/* Paths use the extended \\?\ form, which lifts the MAX_PATH limit and keeps names literal.
   They are too large for the stack, so buffers are static and cursors only store a length. */
#define PATH_CAP 32768
#define PREFIX 4
#define MAX_DEPTH 256
typedef struct {
    HANDLE search;
    WIN32_FIND_DATAW data;
    size_t length;
    int pending;
} Cursor;

static Cursor stack[MAX_DEPTH];
static size_t depth;
static WCHAR current[PATH_CAP], walk[PATH_CAP], root[] = L"C:\\";
static char path_utf8[4 * PATH_CAP], name_utf8[4 * MAX_PATH];
static char drive[4], label[4 * MAX_PATH], format[128];
static DWORD drives, drive_index;
static uint64_t parent_id, mount_id;
static int cache_view;

uint64_t drops_windows(void) { return 1; }
const char *drops_path(void) { return path_utf8; }
const char *drops_name(void) { return name_utf8; }
const char *drops_mount_path(void) { return drive; }
const char *drops_source(void) { return label; }
const char *drops_format(void) { return format; }

static int utf8(const WCHAR *wide, char *out, int size) {
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, -1, out, size, NULL, NULL) != 0;
}
static int wide(const uint8_t *raw, size_t len, WCHAR *out, int size) {
    if (!raw || !len || len >= 4 * PATH_CAP || memchr(raw, 0, len))
        return 0;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)raw, (int)len, out,
                                size - 1);
    out[n] = 0;
    return n != 0;
}
static int filename(const uint8_t *raw, size_t len, WCHAR *out) {
    if (!wide(raw, len, out, MAX_PATH) || wcspbrk(out, L"\\/:*?\"<>|"))
        return 0;
    WCHAR end = out[wcslen(out) - 1];
    return end != L'.' && end != L' ';
}
// Extended paths would let a rename create device names that other programs cannot open.
static int reserved(const WCHAR *leaf) {
    static const WCHAR *const names[] = {L"CON", L"PRN", L"AUX", L"NUL", L"CONIN$", L"CONOUT$"};
    size_t n = wcscspn(leaf, L".");
    while (n && leaf[n - 1] == L' ')
        --n;
    for (size_t i = 0; i < sizeof names / sizeof *names; ++i)
        if (n == wcslen(names[i]) && !_wcsnicmp(leaf, names[i], n))
            return 1;
    return n == 4 && (!_wcsnicmp(leaf, L"COM", 3) || !_wcsnicmp(leaf, L"LPT", 3)) &&
           wcschr(L"0123456789\u00b9\u00b2\u00b3", leaf[3]);
}
// Append a leaf to the directory in path[0..length) and return the new length, or 0 if it is too long.
static size_t append(WCHAR *path, size_t length, const WCHAR *leaf) {
    size_t n = wcslen(leaf), slash = path[length - 1] != L'\\';
    if (length + slash + n >= PATH_CAP)
        return 0;
    if (slash)
        path[length++] = L'\\';
    wmemcpy(path + length, leaf, n + 1);
    return length + n;
}
// Drive paths come from earlier scans, so keep them literal. Only relative paths are resolved.
static size_t extend(const WCHAR *path, WCHAR *out) {
    size_t n = wcslen(path);
    if (n > 2 && path[1] == L':' && wcschr(L"\\/", path[2])) {
        if (n >= PATH_CAP - PREFIX)
            return 0;
        wmemcpy(out + PREFIX, path, n + 1);
    } else {
        n = GetFullPathNameW(path, PATH_CAP - PREFIX, out + PREFIX, NULL);
        if (n < 3 || n >= PATH_CAP - PREFIX || out[PREFIX + 1] != L':')
            return 0;
    }
    wmemcpy(out, L"\\\\?\\", PREFIX);
    n += PREFIX;
    for (size_t i = PREFIX; i < n; ++i)
        if (out[i] == L'/')
            out[i] = L'\\';
    if (n > PREFIX + 3 && out[n - 1] == L'\\')
        out[--n] = 0;
    return n;
}
static int capacity(const WCHAR *path, struct capacity *out) {
    static WCHAR base[PATH_CAP];
    DWORD serial, flags;
    ULARGE_INTEGER available, total, free_bytes;
    if (!GetVolumePathNameW(path, base, PATH_CAP) ||
        !GetVolumeInformationW(base, NULL, 0, &serial, NULL, &flags, NULL, 0) ||
        !GetDiskFreeSpaceExW(path, &available, &total, &free_bytes))
        return 0;
    out->total = total.QuadPart;
    out->available = available.QuadPart;
    out->free_bytes = free_bytes.QuadPart;
    out->used = out->total > out->free_bytes ? out->total - out->free_bytes : 0;
    out->readonly = !!(flags & FILE_READ_ONLY_VOLUME);
    out->mount = (uint64_t)serial + 1;
    return 1;
}
uint64_t drops_mounts(void) {
    drives = GetLogicalDrives();
    drive_index = 0;
    return drives != 0;
}
uint64_t drops_volume(struct capacity *out) {
    while (drive_index < 26) {
        DWORD i = drive_index++;
        if (!(drives & (1u << i)))
            continue;
        root[0] = (WCHAR)(L'A' + i);
        UINT type = GetDriveTypeW(root);
        if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE && type != DRIVE_RAMDISK)
            continue;
        WCHAR volume[MAX_PATH], fs[32];
        if (!capacity(root, out) ||
            !GetVolumeInformationW(root, volume, MAX_PATH, NULL, NULL, NULL, fs, 32))
            continue;
        snprintf(drive, sizeof drive, "%c:/", 'A' + (int)i);
        char title[4 * MAX_PATH] = "";
        if (!utf8(volume, title, sizeof title) || !utf8(fs, format, sizeof format))
            continue;
        snprintf(label, sizeof label, "%s (%c:)", *title ? title : "Local drive", drive[0]);
        return 1;
    }
    return 0;
}

static HANDLE open_item(const WCHAR *path, int deleting) {
    return CreateFileW(path, FILE_READ_ATTRIBUTES | (deleting ? DELETE : 0),
                       FILE_SHARE_READ | FILE_SHARE_WRITE | (deleting ? 0 : FILE_SHARE_DELETE), NULL,
                       OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
}
static int metadata(HANDLE h, struct node *out) {
    BY_HANDLE_FILE_INFORMATION id;
    FILE_BASIC_INFO basic;
    FILE_STANDARD_INFO data;
    if (!GetFileInformationByHandle(h, &id) ||
        !GetFileInformationByHandleEx(h, FileBasicInfo, &basic, sizeof basic) ||
        !GetFileInformationByHandleEx(h, FileStandardInfo, &data, sizeof data))
        return 0;
    out->inode = ((uint64_t)id.nFileIndexHigh << 32) | id.nFileIndexLow;
    out->links = data.NumberOfLinks;
    out->allocated = data.AllocationSize.QuadPart;
    out->logical = data.EndOfFile.QuadPart;
    out->changed = basic.ChangeTime.QuadPart;
    out->nanos = id.dwVolumeSerialNumber;
    out->modified = basic.LastWriteTime.QuadPart;
    out->link = !!(basic.FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT);
    out->boundary = out->link;
    out->directory = data.Directory && !out->link;
    return 1;
}
static int inspect(const WCHAR *path, struct node *out) {
    HANDLE h = open_item(path, 0);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    int ok = metadata(h, out);
    CloseHandle(h);
    return ok;
}
static int begin(Cursor *cursor, WCHAR *path, size_t length) {
    if (!append(path, length, L"*"))
        return 0;
    cursor->length = length;
    cursor->search = FindFirstFileW(path, &cursor->data);
    cursor->pending = cursor->search != INVALID_HANDLE_VALUE;
    int ok = cursor->pending || GetLastError() == ERROR_FILE_NOT_FOUND;
    path[length] = 0;
    return ok;
}
static void finish(Cursor *cursor) {
    if (cursor->search != INVALID_HANDLE_VALUE)
        FindClose(cursor->search);
}
static int advance(Cursor *cursor) {
    if (cursor->search == INVALID_HANDLE_VALUE)
        return 0;
    for (;;) {
        if (!cursor->pending && !FindNextFileW(cursor->search, &cursor->data))
            return GetLastError() == ERROR_NO_MORE_FILES ? 0 : -1;
        cursor->pending = 0;
        const WCHAR *name = cursor->data.cFileName;
        if (wcscmp(name, L".") && wcscmp(name, L".."))
            return 1;
    }
}
void drops_stop(void) {
    while (depth)
        finish(&stack[--depth]);
}

// Use the known-folder API, never an arbitrary TEMP environment override.
static size_t temp_path(WCHAR *path) {
    WCHAR local[MAX_PATH];
    size_t n;
    return SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, SHGFP_TYPE_CURRENT, local)) &&
                   (n = extend(local, path))
               ? append(path, n, L"Temp")
               : 0;
}
uint64_t drops_open(const uint8_t *raw, size_t len, uint64_t mount, uint64_t cache,
                    struct capacity *out) {
    static WCHAR path[PATH_CAP], resolved[PATH_CAP];
    static char visible[sizeof path_utf8];
    size_t n = 0;
    if (cache)
        n = temp_path(resolved);
    else if (wide(raw, len, path, PATH_CAP))
        n = extend(path, resolved);
    struct node dir = {0};
    Cursor cursor;
    if (!n || !inspect(resolved, &dir) || !dir.directory || !capacity(resolved, out) ||
        (mount && mount != out->mount) || !utf8(resolved + PREFIX, visible, sizeof visible) ||
        !begin(&cursor, resolved, n))
        return 0;
    drops_stop();
    wcscpy(current, resolved);
    wcscpy(walk, resolved);
    for (char *p = visible; *p; ++p)
        if (*p == '\\')
            *p = '/';
    strcpy(path_utf8, visible);
    cache_view = !!cache;
    parent_id = dir.inode;
    mount_id = out->mount;
    stack[depth++] = cursor;
    return 1;
}

int64_t drops_next(struct node *out) {
    while (depth) {
        Cursor *cursor = &stack[depth - 1];
        out->depth = depth;
        int result = advance(cursor);
        if (result <= 0) {
            finish(cursor);
            --depth;
            if (result < 0)
                return -1;
            continue;
        }
        size_t length = append(walk, cursor->length, cursor->data.cFileName);
        if (!length || !inspect(walk, out))
            return -1;
        if (depth == 1 && !utf8(cursor->data.cFileName, name_utf8, sizeof name_utf8))
            return -1;
        if (out->nanos + 1 != mount_id)
            out->boundary = 1;
        if (out->directory && !out->boundary) {
            if (depth == MAX_DEPTH || !begin(&stack[depth], walk, length))
                return 2;
            ++depth;
        }
        return 1;
    }
    return 0;
}
const char *drops_date(uint64_t ticks) {
    static char result[32];
    FILETIME utc = {(DWORD)ticks, (DWORD)(ticks >> 32)}, local;
    SYSTEMTIME date;
    if (!FileTimeToLocalFileTime(&utc, &local) || !FileTimeToSystemTime(&local, &date))
        return "?";
    snprintf(result, sizeof result, "%04u-%02u-%02u %02u:%02u", date.wYear, date.wMonth, date.wDay,
             date.wHour, date.wMinute);
    return result;
}

static int matches(const struct node *a, const struct node *b) {
    return !a->boundary && !b->boundary && a->inode == b->inode && a->changed == b->changed &&
           a->nanos == b->nanos;
}
static int checked(const uint8_t *raw, size_t len, const struct node *expected, WCHAR *path) {
    WCHAR leaf[MAX_PATH];
    struct node dir = {0}, item = {0};
    wcscpy(path, current);
    return expected->depth == 1 && filename(raw, len, leaf) && append(path, wcslen(path), leaf) &&
           inspect(current, &dir) && dir.directory && dir.inode == parent_id &&
           dir.nanos + 1 == mount_id && inspect(path, &item) && matches(&item, expected);
}
uint64_t drops_rename(const uint8_t *raw, size_t len, const struct node *expected, const uint8_t *dest,
                      size_t dest_len) {
    static WCHAR path[PATH_CAP], target[PATH_CAP];
    WCHAR leaf[MAX_PATH];
    wcscpy(target, current);
    return checked(raw, len, expected, path) && filename(dest, dest_len, leaf) && !reserved(leaf) &&
           append(target, wcslen(target), leaf) && MoveFileW(path, target);
}
static int recycle(const WCHAR *path) {
    HRESULT init = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (FAILED(init))
        return 0;
    IFileOperation *op = NULL;
    IShellItem *item = NULL;
    BOOL aborted = TRUE;
    HRESULT hr = CoCreateInstance(&CLSID_FileOperation, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOperation,
                                  (void **)&op);
    if (SUCCEEDED(hr))
        hr = SHCreateItemFromParsingName(path, NULL, &IID_IShellItem, (void **)&item);
    if (SUCCEEDED(hr))
        hr = IFileOperation_SetOperationFlags(op, FOFX_RECYCLEONDELETE | FOFX_EARLYFAILURE |
                                                      FOF_NOERRORUI | FOF_SILENT);
    if (SUCCEEDED(hr))
        hr = IFileOperation_DeleteItem(op, item, NULL);
    if (SUCCEEDED(hr))
        hr = IFileOperation_PerformOperations(op);
    if (SUCCEEDED(hr))
        hr = IFileOperation_GetAnyOperationsAborted(op, &aborted);
    if (item)
        IShellItem_Release(item);
    if (op)
        IFileOperation_Release(op);
    CoUninitialize();
    return SUCCEEDED(hr) && !aborted;
}
uint64_t drops_desktop(const uint8_t *raw, size_t len, const struct node *expected, uint64_t trash) {
    static WCHAR path[PATH_CAP];
    struct node item = {0};
    // The shell needs an ordinary path. Refuse it if it is too long or names a different object.
    const WCHAR *plain = path + PREFIX;
    if (!checked(raw, len, expected, path) || wcslen(plain) >= MAX_PATH || !inspect(plain, &item) ||
        !matches(&item, expected))
        return 0;
    if (trash)
        return recycle(plain);
    return (INT_PTR)ShellExecuteW(NULL, L"open", plain, NULL, NULL, SW_SHOWNORMAL) > 32;
}

// Hold each directory without delete sharing and delete the validated object by handle.
static int clear_item(WCHAR *path, size_t length, const struct node *expected, unsigned level) {
    if (level >= MAX_DEPTH)
        return 0;
    HANDLE h = open_item(path, 1);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    struct node item = {0};
    int ok = metadata(h, &item) && !item.link && item.nanos + 1 == mount_id &&
             (!expected || matches(&item, expected));
    if (ok && item.directory) {
        Cursor *cursor = calloc(1, sizeof *cursor);
        ok = cursor && begin(cursor, path, length);
        if (ok) {
            int status;
            while ((status = advance(cursor)) > 0) {
                size_t child = append(path, length, cursor->data.cFileName);
                if (!child || !clear_item(path, child, NULL, level + 1)) {
                    ok = 0;
                    break;
                }
            }
            finish(cursor);
            if (status < 0)
                ok = 0;
        }
        free(cursor);
    }
    FILE_DISPOSITION_INFO disposition = {TRUE};
    if (ok)
        ok = SetFileInformationByHandle(h, FileDispositionInfo, &disposition, sizeof disposition);
    CloseHandle(h);
    return ok;
}
uint64_t drops_clean(const uint8_t *raw, size_t len, const struct node *expected) {
    static WCHAR path[PATH_CAP], temp[PATH_CAP];
    if (!cache_view || depth || !temp_path(temp) || _wcsicmp(temp, current))
        return 0;
    HANDLE parent =
        CreateFileW(current, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                    OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (parent == INVALID_HANDLE_VALUE)
        return 0;
    int ok = checked(raw, len, expected, path) && clear_item(path, wcslen(path), expected, 0);
    CloseHandle(parent);
    return ok;
}

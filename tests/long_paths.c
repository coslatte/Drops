/* Windows only. Works in its own folder inside the user's Temp and removes it.
   clang tests/long_paths.c -o long_paths.exe -lshell32 -lole32 -luuid */
#include "../native_windows.c"
#undef NDEBUG
#include <assert.h>

static WCHAR base[PATH_CAP], path[PATH_CAP];
static char text[4 * PATH_CAP];
#define RAW(s) (const uint8_t *)(s), strlen(s)

static const WCHAR *at(const WCHAR *leaf) {
    wcscpy(path, base);
    assert(append(path, wcslen(path), leaf));
    return path;
}
static void file(const WCHAR *target, DWORD size) {
    static char data[8192];
    DWORD done;
    HANDLE h = CreateFileW(target, GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL);
    assert(h != INVALID_HANDLE_VALUE && WriteFile(h, data, size, &done, NULL) && done == size);
    CloseHandle(h);
}
static int open_dir(const WCHAR *target) {
    struct capacity space;
    assert(utf8(target + PREFIX, text, sizeof text));
    return (int)drops_open(RAW(text), 0, 0, &space);
}
/* Scan the open directory. Returns the item count and keeps the named direct child. */
static int scan(const char *name, struct node *found, uint64_t *logical) {
    struct node item = {0};
    int64_t result;
    int count = 0;
    *logical = 0;
    while ((result = drops_next(&item))) {
        assert(result == 1);
        ++count;
        if (!item.directory)
            *logical += item.logical;
        if (name && item.depth == 1 && !strcmp(drops_name(), name))
            *found = item;
    }
    return count;
}

int main(void) {
    struct node item = {0};
    struct capacity space;
    uint64_t logical;
    WCHAR leaf[MAX_PATH];
    assert(temp_path(base));
    swprintf(leaf, MAX_PATH, L"drops-test-%lu-%llu", GetCurrentProcessId(), GetTickCount64());
    size_t root_len = append(base, wcslen(base), leaf);
    assert(root_len && CreateDirectoryW(base, NULL));

    /* Every length around the old limit, for files and for directories with their wildcard. */
    assert(CreateDirectoryW(at(L"edge"), NULL));
    size_t edge = wcslen(path);
    int expected = 0;
    for (size_t total = 254; total <= 264; ++total) {
        for (int dir = 0; dir < 2; ++dir) {
            size_t n = total + PREFIX - edge - 1;
            wmemset(leaf, dir ? L'd' : L'f', n);
            leaf[n] = 0;
            assert(append(path, edge, leaf) == total + PREFIX);
            if (dir) {
                assert(CreateDirectoryW(path, NULL));
                assert(append(path, wcslen(path), L"in"));
                ++expected;
            }
            file(path, 1);
            ++expected;
        }
    }
    path[edge] = 0;
    assert(open_dir(path) && scan(NULL, NULL, &logical) == expected && logical == 22);

    /* A deep non-ASCII tree well past the limit, read, cancelled, opened and renamed inside. */
    assert(CreateDirectoryW(at(L"deep"), NULL));
    size_t n = wcslen(path);
    for (int i = 0; i < 40; ++i) {
        assert((n = append(path, n, L"carpeta-\u00f1and\u00fa-\u65e5\u672c-larga")));
        assert(CreateDirectoryW(path, NULL));
    }
    assert(n > 900);
    append(path, n, L"leaf.txt");
    file(path, 7);
    path[n] = 0;
    static WCHAR bottom[PATH_CAP];
    wcscpy(bottom, path);
    assert(open_dir(at(L"deep")) && scan(NULL, NULL, &logical) == 41 && logical == 7);
    assert(open_dir(path));
    for (int i = 0; i < 20; ++i)
        assert(drops_next(&item) == 1);
    drops_stop();
    assert(!drops_next(&item));
    assert(open_dir(bottom) && strlen(drops_path()) == strlen(text) && !strchr(drops_path(), '\\'));
    assert(scan("leaf.txt", &item, &logical) == 1 && item.logical == 7);
    assert(!drops_desktop(RAW("leaf.txt"), &item, 0) && !drops_desktop(RAW("leaf.txt"), &item, 1));
    assert(drops_rename(RAW("leaf.txt"), &item, RAW("renamed.txt")));
    assert(open_dir(bottom) && scan("renamed.txt", &item, &logical) == 1 && item.logical == 7);

    /* Names that ordinary paths would normalise into each other stay distinct. */
    assert(CreateDirectoryW(at(L"names"), NULL));
    file(at(L"names\\example"), 5000);
    file(at(L"names\\example."), 1);
    assert(CreateDirectoryW(at(L"names\\dir"), NULL) && CreateDirectoryW(at(L"names\\dir."), NULL));
    file(at(L"names\\dir\\same.txt"), 10);
    file(at(L"names\\dir.\\same.txt"), 20);
    assert(open_dir(at(L"names")) && scan("example.", &item, &logical) == 6);
    assert(item.logical == 1 && logical == 5031);
    assert(open_dir(at(L"names\\dir.")) && scan("same.txt", &item, &logical) == 1 && logical == 20);
    assert(!drops_desktop(RAW("same.txt"), &item, 0) && !drops_desktop(RAW("same.txt"), &item, 1));

    /* Rename refuses device names, traversal and existing targets. */
    assert(open_dir(at(L"names\\dir")) && scan("same.txt", &item, &logical) == 1);
    const char *bad[] = {"NUL", "nul.txt", "CON.txt", "con .txt", "COM1", "lpt9.log", "COM\xc2\xb9",
                         "CONOUT$", "trail.", "trail ", "a:b", "../x", "a\\b", ""};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        assert(!drops_rename(RAW("same.txt"), &item, RAW(bad[i])));
    assert(drops_rename(RAW("same.txt"), &item, RAW("console.txt")));

    /* Relative paths resolve, and a failed open keeps the current scan alive. */
    assert(open_dir(at(L"names")) && drops_next(&item) == 1);
    assert(!open_dir(at(L"missing")) && drops_next(&item) == 1);
    assert(drops_open(RAW("."), 0, 0, &space) && !strchr(drops_path(), '\\'));
    assert(drops_open(RAW("C:/"), 0, 0, &space) && !strcmp(drops_path(), "C:/"));

    /* Clear removes the whole fixture, long paths included, and nothing through a stale identity. */
    assert(drops_open(NULL, 0, 0, 1, &space));
    drops_stop();
    assert(inspect(base, &item));
    item.depth = 1;
    assert(utf8(wcsrchr(base, L'\\') + 1, text, sizeof text));
    struct node stale = item;
    ++stale.inode;
    assert(!drops_clean(RAW(text), &stale));
    assert(drops_clean(RAW(text), &item) && !inspect(base, &item));
    puts("ok");
}

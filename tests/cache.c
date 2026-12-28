#include "../native_scan.c"
#include <assert.h>

static struct node scan(const char *target) {
    struct capacity space;
    struct node item, found = {0};
    assert(drops_open(NULL, 0, 0, 1, &space));
    assert(space.total && space.available <= space.free_bytes);
    int64_t result;
    while ((result = drops_next(&item))) {
        assert(result == 1);
        if (item.depth == 1 && !strcmp(drops_name(), target))
            found = item;
    }
    assert(found.depth == 1);
    return found;
}

int main(void) {
    char home[] = "/tmp/drops-cache-XXXXXX";
    assert(mkdtemp(home) && !chdir(home));
    assert(!setenv("HOME", home, 1) && !unsetenv("XDG_CACHE_HOME"));
    assert(!mkdir(".cache", 0700) && !mkdir(".cache/app", 0700));
    assert(!mkdir("outside", 0700));
    assert(!symlink("../../outside", ".cache/app/link"));
    assert(!symlink("../outside", ".cache/link"));
    assert(!mkdir(".cache/other", 0700));
    int fd = open(".cache/app/.hidden", O_CREAT | O_WRONLY, 0600);
    assert(fd >= 0 && !ftruncate(fd, 1 << 24) && !close(fd));

    struct node link = scan("link");
    assert(!drops_clean((const uint8_t *)"link", 4, &link));
    struct node app = scan("app");
    assert(!drops_clean((const uint8_t *)"../outside", 10, &app));
    assert(!rename(".cache/app", ".cache/saved"));
    assert(!symlink("../outside", ".cache/app"));
    assert(!drops_clean((const uint8_t *)"app", 3, &app));
    assert(!unlink(".cache/app") && !rename(".cache/saved", ".cache/app"));

    app = scan("app");
    assert(drops_clean((const uint8_t *)"app", 3, &app));
    assert(access(".cache/app", F_OK) && errno == ENOENT);
    assert(!access("outside", F_OK) && !access(".cache/other", F_OK));
    assert(!setenv("XDG_CACHE_HOME", home, 1) && !cache_path());
    assert(!setenv("XDG_CACHE_HOME", "/", 1) && !cache_path());
    char path[PATH_MAX];
    snprintf(path, sizeof path, "%s/.cache/link", home);
    assert(!setenv("XDG_CACHE_HOME", path, 1) && !cache_path());
    snprintf(path, sizeof path, "%s/.cache", home);
    assert(!setenv("XDG_CACHE_HOME", path, 1) && cache_path());

    assert(!unlink(".cache/link") && !rmdir(".cache/other") && !rmdir(".cache"));
    assert(!rmdir("outside") && !chdir("/") && !rmdir(home));
    puts("Cache cleanup tests passed.");
}

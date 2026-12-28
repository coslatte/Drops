#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <mntent.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;

#include "native_disk.h"

uint64_t drops_windows(void) { return 0; }

static char current[PATH_MAX], cache[PATH_MAX], name[NAME_MAX + 1];
static struct statx parent;
static int cache_view;
static DIR *stack[256];
static size_t depth;
static FILE *mounts;
static struct mntent *mount_entry;

static int metadata(int fd, const char *path, struct statx *st) {
    return statx(fd, path, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT | AT_EMPTY_PATH,
                 STATX_BASIC_STATS | STATX_MNT_ID, st) == 0 &&
           (st->stx_mask & STATX_MNT_ID);
}

static int capacity_at(const char *path, struct capacity *out) {
    struct statvfs fs;
    struct statx st;
    if (!metadata(AT_FDCWD, path, &st) || !S_ISDIR(st.stx_mode) || statvfs(path, &fs))
        return 0;
    *out = (struct capacity){fs.f_blocks * fs.f_frsize, (fs.f_blocks - fs.f_bfree) * fs.f_frsize,
                             fs.f_bavail * fs.f_frsize, fs.f_bfree * fs.f_frsize,
                             !!(fs.f_flag & ST_RDONLY), st.stx_mnt_id};
    return 1;
}

uint64_t drops_mounts(void) {
    if (mounts)
        endmntent(mounts);
    mounts = setmntent("/proc/self/mounts", "r");
    return mounts != NULL;
}

uint64_t drops_volume(struct capacity *out) {
    while (mounts && (mount_entry = getmntent(mounts))) {
        if (strcmp(mount_entry->mnt_dir, "/") && strncmp(mount_entry->mnt_fsname, "/dev/", 5) &&
            strcmp(mount_entry->mnt_type, "zfs"))
            continue;
        if (capacity_at(mount_entry->mnt_dir, out) && out->total)
            return 1;
    }
    if (mounts)
        endmntent(mounts);
    mounts = NULL;
    return 0;
}
const char *drops_mount_path(void) { return mount_entry->mnt_dir; }
const char *drops_source(void) { return mount_entry->mnt_fsname; }
const char *drops_format(void) { return mount_entry->mnt_type; }

static int cache_path(void) {
    const char *xdg = getenv("XDG_CACHE_HOME"), *home = getenv("HOME");
    char path[PATH_MAX], canonical_home[PATH_MAX];
    if (!home || home[0] != '/' || !realpath(home, canonical_home))
        return 0;
    int n = xdg && xdg[0] == '/' ? snprintf(path, sizeof path, "%s", xdg)
                                 : snprintf(path, sizeof path, "%s/.cache", home);
    if (n <= 0 || n >= PATH_MAX)
        return 0;
    while (n > 1 && path[n - 1] == '/')
        path[--n] = 0;
    if (!realpath(path, cache) || strcmp(cache, path) || !strcmp(cache, "/"))
        return 0;
    if (!strncmp(canonical_home, cache, n) && (!canonical_home[n] || canonical_home[n] == '/'))
        return 0;
    struct stat st;
    return !stat(cache, &st) && S_ISDIR(st.st_mode) && st.st_uid == geteuid() && !(st.st_mode & 0022);
}

void drops_stop(void) {
    while (depth)
        closedir(stack[--depth]);
}

static int copy_path(char *out, const uint8_t *raw, size_t len, size_t limit) {
    if (!raw || !len || len >= limit || memchr(raw, 0, len))
        return 0;
    memcpy(out, raw, len);
    out[len] = 0;
    return 1;
}

uint64_t drops_open(const uint8_t *raw, size_t len, uint64_t mount, uint64_t is_cache,
                    struct capacity *out) {
    char path[PATH_MAX], resolved[PATH_MAX];
    if (is_cache) {
        if (!cache_path())
            return 0;
        strcpy(path, cache);
    } else if (!copy_path(path, raw, len, sizeof path))
        return 0;
    if (!realpath(path, resolved) || (is_cache && strcmp(resolved, cache)) ||
        !capacity_at(resolved, out) || (mount && mount != out->mount))
        return 0;
    int fd = open(resolved, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return 0;
    struct statx st;
    DIR *dir;
    if (!metadata(fd, "", &st) || st.stx_mnt_id != out->mount || !(dir = fdopendir(fd))) {
        close(fd);
        return 0;
    }
    drops_stop();
    strcpy(current, resolved);
    parent = st;
    cache_view = !!is_cache;
    stack[depth++] = dir;
    return 1;
}

const char *drops_path(void) { return current; }
const char *drops_name(void) { return name; }

static int dot(const char *s) { return !strcmp(s, ".") || !strcmp(s, ".."); }

static int same(const struct statx *a, const struct statx *b) {
    return a->stx_mnt_id == b->stx_mnt_id && a->stx_ino == b->stx_ino;
}

static DIR *child_dir(int fd, const char *child, const struct statx *expected) {
    int sub = openat(fd, child, O_RDONLY | O_NOFOLLOW | O_DIRECTORY | O_CLOEXEC);
    if (sub < 0)
        return NULL;
    struct statx st;
    DIR *dir;
    if (!metadata(sub, "", &st) || !same(&st, expected) || !(dir = fdopendir(sub))) {
        close(sub);
        return NULL;
    }
    return dir;
}

/* One depth-first record per call. A failed descent still yields the directory itself. */
int64_t drops_next(struct node *out) {
    while (depth) {
        DIR *dir = stack[depth - 1];
        out->depth = depth;
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry) {
            int failed = errno;
            closedir(stack[--depth]);
            if (failed)
                return -1;
            continue;
        }
        if (dot(entry->d_name))
            continue;
        struct statx st;
        int fd = dirfd(dir);
        if (!metadata(fd, entry->d_name, &st))
            return -1;
        if (depth == 1 &&
            !copy_path(name, (const uint8_t *)entry->d_name, strlen(entry->d_name), sizeof name))
            return -1;
        *out = (struct node){depth,
                             S_ISDIR(st.stx_mode),
                             S_ISLNK(st.stx_mode),
                             st.stx_mnt_id != parent.stx_mnt_id,
                             st.stx_blocks * 512,
                             st.stx_size,
                             st.stx_ino,
                             st.stx_nlink,
                             st.stx_ctime.tv_sec,
                             st.stx_ctime.tv_nsec,
                             st.stx_mtime.tv_sec};
        if (out->directory && !out->boundary) {
            if (depth >= sizeof stack / sizeof stack[0] ||
                !(stack[depth] = child_dir(fd, entry->d_name, &st)))
                return 2;
            depth++;
        }
        return 1;
    }
    return 0;
}

const char *drops_date(uint64_t seconds) {
    static char date[32];
    time_t value = (time_t)seconds;
    struct tm local;
    return localtime_r(&value, &local) && strftime(date, sizeof date, "%d/%m/%Y %H:%M", &local) ? date
                                                                                                : "?";
}

static int filename(char *out, const uint8_t *raw, size_t len) {
    return copy_path(out, raw, len, NAME_MAX + 1) && !strchr(out, '/') && !dot(out);
}

static int checked_parent(const uint8_t *raw, size_t len, const struct node *expected, char *child,
                          struct statx *st) {
    if (expected->depth != 1 || expected->boundary || !filename(child, raw, len))
        return -1;
    int fd = open(current, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    struct statx now;
    if (!metadata(fd, "", &now) || !same(&now, &parent) || !metadata(fd, child, st) ||
        st->stx_mnt_id != parent.stx_mnt_id || st->stx_ino != expected->inode ||
        (uint64_t)st->stx_ctime.tv_sec != expected->changed ||
        st->stx_ctime.tv_nsec != expected->nanos) {
        close(fd);
        return -1;
    }
    return fd;
}

uint64_t drops_rename(const uint8_t *raw, size_t len, const struct node *expected,
                      const uint8_t *new_raw, size_t new_len) {
    char child[NAME_MAX + 1], dest[NAME_MAX + 1];
    struct statx st;
    if (!filename(dest, new_raw, new_len))
        return 0;
    int fd = checked_parent(raw, len, expected, child, &st);
    if (fd < 0)
        return 0;
    int ok = !renameat2(fd, child, fd, dest, RENAME_NOREPLACE);
    close(fd);
    return ok;
}

uint64_t drops_desktop(const uint8_t *raw, size_t len, const struct node *expected, uint64_t trash) {
    char child[NAME_MAX + 1], path[PATH_MAX];
    struct statx st;
    int fd = checked_parent(raw, len, expected, child, &st);
    if (fd < 0)
        return 0;
    close(fd);
    int n = snprintf(path, sizeof path, "%s%s%s", current, !strcmp(current, "/") ? "" : "/", child);
    if (n <= 0 || n >= PATH_MAX)
        return 0;
    char *open_args[] = {"xdg-open", path, NULL}, *trash_args[] = {"gio", "trash", "--", path, NULL};
    char **args = trash ? trash_args : open_args;
    pid_t child_pid;
    if (posix_spawnp(&child_pid, args[0], NULL, NULL, args, environ))
        return 0;
    if (!trash)
        return 1;
    int status;
    pid_t result;
    do
        result = waitpid(child_pid, &status, 0);
    while (result < 0 && errno == EINTR);
    return result == child_pid && WIFEXITED(status) && !WEXITSTATUS(status);
}

/* Never follow a link or descend into a nested mount, including bind mounts. */
static int remove_cache(int fd, const char *child, const struct statx *st, unsigned level) {
    if (level >= 256 || st->stx_mnt_id != parent.stx_mnt_id)
        return 0;
    if (S_ISDIR(st->stx_mode)) {
        DIR *dir = child_dir(fd, child, st);
        if (!dir)
            return 0;
        int ok = 1;
        while (ok) {
            errno = 0;
            struct dirent *e = readdir(dir);
            if (!e) {
                ok = !errno;
                break;
            }
            if (dot(e->d_name))
                continue;
            struct statx sub;
            ok = metadata(dirfd(dir), e->d_name, &sub) &&
                 remove_cache(dirfd(dir), e->d_name, &sub, level + 1);
        }
        closedir(dir);
        if (!ok)
            return 0;
    }
    struct statx now;
    if (!metadata(fd, child, &now) || !same(st, &now))
        return 0;
    return !unlinkat(fd, child, S_ISDIR(st->stx_mode) ? AT_REMOVEDIR : 0);
}

uint64_t drops_clean(const uint8_t *raw, size_t len, const struct node *expected) {
    char child[NAME_MAX + 1];
    struct statx st;
    if (!cache_view || !cache_path() || strcmp(cache, current))
        return 0;
    int fd = checked_parent(raw, len, expected, child, &st);
    if (fd < 0)
        return 0;
    int ok = (S_ISDIR(st.stx_mode) || S_ISREG(st.stx_mode)) && st.stx_uid == geteuid() &&
             remove_cache(fd, child, &st, 0);
    close(fd);
    return ok;
}

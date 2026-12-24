// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { TARGET_ROMFS_REPLACE = 1, TARGET_ROMFS_WHOLE = 2 };

static int target_record_owns_romfs(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    char line[1024];
    int owned = 0;
    while (fgets(line, sizeof line, f))
        if (!strcmp(line, "romfs_replace_owned=1\n")) owned |= TARGET_ROMFS_REPLACE;
        else if (!strcmp(line, "romfs_whole_owned=1\n")) owned |= TARGET_ROMFS_WHOLE;
    const int ok = !ferror(f);
    return fclose(f) == 0 && ok ? owned : -1;
}

static int target_romfs_path(char *out, size_t size, const char *home, const char *name) {
    const int n = snprintf(out, size, "%s/%s", home, name);
    return n >= 0 && (size_t)n < size;
}

// 0: ready, -1: conflicting marker, -2: filesystem error.
static int target_romfs_plan(const char *home, int whole, int *create) {
    static const char *const names[] = {"romfs.replace", "romfs.whole"};
    static const int bits[] = {TARGET_ROMFS_REPLACE, TARGET_ROMFS_WHOLE};
    char image[600], marker[600];
    struct stat st;
    if (!target_romfs_path(image, sizeof image, home, "romfs.bin")) return -2;
    const int has_image = stat(image, &st) == 0;
    if (!has_image && errno != ENOENT) return -2;
    *create = 0;
    for (int i = 0; i < 2; i++) {
        if (!target_romfs_path(marker, sizeof marker, home, names[i])) return -2;
        const int has_marker = stat(marker, &st) == 0;
        if (!has_marker && errno != ENOENT) return -2;
        if (has_marker && (!whole || !S_ISREG(st.st_mode))) return -1;
        if (whole && has_image && !has_marker) *create |= bits[i];
    }
    return 0;
}

static int target_romfs_create(const char *home, int create, int *created) {
    static const char *const names[] = {"romfs.replace", "romfs.whole"};
    static const int bits[] = {TARGET_ROMFS_REPLACE, TARGET_ROMFS_WHOLE};
    char marker[600];
    *created = 0;
    for (int i = 0; i < 2; i++) {
        if (!(create & bits[i])) continue;
        if (!target_romfs_path(marker, sizeof marker, home, names[i])) return 0;
        const int fd = open(marker, O_WRONLY | O_CREAT | O_EXCL, 0666);
        if (fd < 0) return 0;
        *created |= bits[i];
        if (close(fd)) return 0;
    }
    return 1;
}

static int target_romfs_remove(const char *home, int owned) {
    static const char *const names[] = {"romfs.replace", "romfs.whole"};
    static const int bits[] = {TARGET_ROMFS_REPLACE, TARGET_ROMFS_WHOLE};
    char marker[600];
    struct stat st;
    int ok = 1;
    for (int i = 0; i < 2; i++) {
        if (!(owned & bits[i])) continue;
        if (!target_romfs_path(marker, sizeof marker, home, names[i])) {
            ok = 0;
        } else if (stat(marker, &st)) {
            if (errno != ENOENT) ok = 0;
        } else if (!S_ISREG(st.st_mode) || st.st_size != 0 || remove(marker)) {
            ok = 0;
        }
    }
    return ok;
}

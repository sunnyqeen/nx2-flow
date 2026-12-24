// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdlib.h>
#include <unistd.h>

#include "lfs/lfs_target_romfs.h"

static int checks, failures;
static void check(int ok, const char *what) {
    checks++;
    if (!ok) {
        failures++;
        fprintf(stderr, "FAILED: %s\n", what);
    }
}

int main(void) {
    char home[] = "out/preview/target-romfs-XXXXXX";
    if (!mkdtemp(home)) {
        perror("mkdtemp");
        return 1;
    }
    char image[600], marker[600], fork_marker[600], record[600];
    target_romfs_path(image, sizeof image, home, "romfs.bin");
    target_romfs_path(marker, sizeof marker, home, "romfs.replace");
    target_romfs_path(fork_marker, sizeof fork_marker, home, "romfs.whole");
    target_romfs_path(record, sizeof record, home, "record");
    const int both = TARGET_ROMFS_REPLACE | TARGET_ROMFS_WHOLE;
    int create = -1, created = 0;
    check(!target_romfs_plan(home, 1, &create) && !create,
          "Whole RomFS does not create a marker without an image");
    FILE *f = fopen(image, "wb");
    if (!f || fclose(f)) return 1;
    check(!target_romfs_plan(home, 0, &create) && !create,
          "Whole RomFS off leaves the marker absent");
    check(!target_romfs_plan(home, 1, &create) && create == both,
          "Whole RomFS on plans both markers for an image");
    check(target_romfs_create(home, create, &created) && created == both,
          "both new markers are created");
    check(!target_romfs_plan(home, 1, &create) && !create,
          "an existing marker is preserved");
    check(target_romfs_plan(home, 0, &create) == -1,
          "an existing marker conflicts with Whole RomFS off");
    check(!target_romfs_create(home, both, &created) && !created,
          "exclusive creation does not overwrite markers");
    check(target_romfs_remove(home, both), "both owned empty markers are removed");
    f = fopen(marker, "wb");
    if (!f || fputs("user data", f) == EOF || fclose(f)) return 1;
    check(!target_romfs_plan(home, 1, &create) && create == TARGET_ROMFS_WHOLE,
          "a pre-existing marker is not claimed");
    check(target_romfs_create(home, create, &created) && created == TARGET_ROMFS_WHOLE,
          "only the missing fork marker is created");
    check(target_romfs_remove(home, created), "rollback removes only its own marker");
    check(!target_romfs_remove(home, TARGET_ROMFS_REPLACE), "a modified marker is not removed");
    f = fopen(record, "wb");
    if (!f || fputs("v2\nwhole=1\nromfs_replace_owned=1\nromfs_whole_owned=1\n", f) == EOF || fclose(f)) return 1;
    check(target_record_owns_romfs(record) == both, "the preparation record identifies its markers");
    f = fopen(record, "wb");
    if (!f || fputs("v2\nwhole=1\n", f) == EOF || fclose(f)) return 1;
    check(target_record_owns_romfs(record) == 0, "older records do not claim a marker");
    if (remove(record) || remove(marker) || remove(image) || mkdir(image, 0700)) return 1;
    check(!target_romfs_plan(home, 1, &create) && create == both,
          "a split-image directory also needs both markers");
    if (rmdir(image) || rmdir(home)) return 1;
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}

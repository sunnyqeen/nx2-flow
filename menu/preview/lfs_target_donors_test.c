// SPDX-License-Identifier: GPL-2.0-or-later
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "lfs/lfs_run.h"

typedef uint64_t u64;
typedef uint32_t u32;
static const LfsGame *G;
static u64 host, lfs_host, lfs_self, lfs_ids[4], fake_host;
static int lfs_n, lfs_aspace, game_flags, lfs_bits_swap, lfs_by_hand, save_first, asked_n;
static int available[4], ns_failure;
static u64 need_save, need_journal;
static u32 game_srs, lfs_srs, fake_game_srs, donor_srs[4];

static u64 folder(u64 id) { return id & ~0xfffull; }
static u64 base01(u64 id) { return (id & 0x00ffffffffffffffull) | 0x0100000000000000ull; }
static u64 base04(u64 id) { return (id & 0x00ffffffffffffffull) | 0x0400000000000000ull; }
static int index_of(u64 id) {
    for (int i = 0; i < lfs_n; ++i) if (folder(lfs_ids[i]) == folder(id)) return i;
    return -1;
}
static int has(u64 id) { return index_of(id) >= 0; }
static u64 run_id(u64 id) { return (id >> 56) == 1 && has(base04(id)) ? base04(id) : id; }
static u64 read_host(void) { return fake_host; }
static void game_npdm(void) { game_srs = fake_game_srs; game_flags = 1; }
static int hen_serves_npdm(void) { return 1; }
static int nsInitialize(void) { return ns_failure; }
static void nsExit(void) {}
static void titles_read(void) {}
#define R_FAILED(rc) ((rc) != 0)
static int of_kind(int kind, u64 id, int prefer) {
    (void)prefer;
    const int i = index_of(id);
    if (i < 0 || donor_srs[i] < lfs_srs) return 0;
    if (kind == 3) return has(base01(id)) && has(base04(id));
    return kind == 1 ? (id >> 56) == 1 : kind == 2 && (id >> 56) == 4;
}
static int listed_record(u64 id) {
    return !((id >> 56) == 4 && has(base01(id)));
}
static int hotkey_donor_exception(u64 id) {
    return (id & 0x00fffffffffff000ull) == (0x0100c3601518c000ull & 0x00fffffffffff000ull);
}
static int listed(u64 id) {
    return listed_record(id) && !hotkey_donor_exception(id) &&
           folder(id) != 0x0100d3601518c000ull;
}
static int is_self(u64 id) { return folder(id) == folder(G->title); }
static int save_fits(u64 id, u64 save, u64 journal) { (void)id; (void)save; (void)journal; return 1; }
static int usable(u64 id) {
    const int i = index_of(id);
    return i >= 0 && (available[i] || (lfs_host && folder(id) == folder(lfs_host)));
}
static void name_of(u64 id, char *out, size_t size) {
    snprintf(out, size, "%016llx", (unsigned long long)id);
}

#include "lfs/lfs_target_donors.h"

static int checks, failures;
static void check(int ok, const char *what) {
    checks++;
    if (!ok) {
        failures++;
        fprintf(stderr, "FAILED: %s\n", what);
    }
}

int main(void) {
    const u64 switch1 = 0x0100123400010000ull, switch2 = 0x0400567800020000ull;
    u64 ids[4] = {0};
    char names[4][80] = {{0}};
    LfsGame game = {0};
    game.home = "/game";
    game.title = 0x0100999900030000ull;
    game.kind = 1;
    game.aspace = -1;
    game.self = 1;
    lfs_n = 2;
    lfs_ids[0] = switch1;
    lfs_ids[1] = switch2;
    available[1] = 1;
    donor_srs[0] = donor_srs[1] = fake_game_srs = 0x100000;
    fake_host = switch1;
    save_first = asked_n = 1;
    check(lfs_target_titles(&game, ids, names, 4) == 1 && ids[0] == switch1,
          "running Switch 1 host is offered for a Switch 1 game");
    check(lfs_host == switch1 && !save_first && !asked_n && !G,
          "target checks use the current host and release temporary game state");
    game.kind = 2;
    check(lfs_target_titles(&game, ids, names, 4) == 1 && ids[0] == switch2,
          "Switch 2 game uses a Switch 2 donor, not the Switch 1 host");
    game.kind = 1;
    fake_game_srs = 0x200000;
    check(lfs_target_titles(&game, ids, names, 4) == 1 && ids[0] == switch1,
          "the picker offers a donor with fewer system resources");
    target_donor_context(&game);
    check(target_allowed(switch1, 0),
          "preparation allows a donor with fewer system resources");
    lfs_srs = game_srs;
    check(!allowed(switch1, 0),
          "direct LayeredFS still enforces the resource requirement");
    G = NULL;
    fake_game_srs = 0x100000;
    game.title = switch1;
    game.self = 0;
    check(lfs_target_titles(&game, ids, names, 4) == 0,
          "the game's own installed copy can be disabled");
    game.self = 1;
    check(lfs_target_titles(&game, ids, names, 4) == 1 && ids[0] == switch1,
          "the game's own running copy can be enabled");
    fake_host = 0;
    check(lfs_target_titles(&game, ids, names, 4) == 0,
          "an unavailable non-host is not treated as running");

    lfs_ids[1] = base04(switch1);
    available[0] = 1;
    game.kind = 3;
    check(lfs_target_titles(&game, ids, names, 4) == 1 && ids[0] == base04(switch1),
          "an enhanced edition returns its launch program ID");
    check(target_donor_record(base04(switch1)) == switch1 && target_donor_record(switch2) == 0,
          "launch program IDs resolve to installed donor records");
    const u64 excluded = 0x0100c3601518c000ull;
    lfs_n = 1;
    lfs_ids[0] = excluded;
    available[0] = 1;
    game.kind = 1;
    game.title = switch1;
    check(lfs_target_titles(&game, ids, names, 4) == 1 && ids[0] == excluded,
          "the excluded title is available for hotkey preparation");
    target_donor_context(&game);
    check(target_allowed(excluded, 0) && !allowed(excluded, 0),
          "the title remains excluded from direct LayeredFS");
    const u64 other_excluded = 0x0100d3601518c000ull;
    lfs_n = 2;
    lfs_ids[1] = other_excluded;
    available[1] = 1;
    check(!target_allowed(other_excluded, 0),
          "the exception does not bypass other donor exclusions");
    game.kind = 2;
    check(!target_allowed(excluded, 0),
          "hotkey exclusion override still enforces platform compatibility");
    lfs_ids[1] = base04(excluded);
    game.kind = 3;
    check(lfs_target_titles(&game, ids, names, 4) == 1 && ids[0] == base04(excluded),
          "the enhanced edition uses its 04 launch ID without duplicating its record");
    G = NULL;
    ns_failure = 1;
    check(lfs_target_titles(&game, ids, names, 4) == -1,
          "console title-list failures are reported");
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}

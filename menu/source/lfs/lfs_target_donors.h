// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

static void target_donor_context(const LfsGame *g) {
    G = g;
    host = read_host();
    lfs_host = host;
    lfs_aspace = g->aspace;
    lfs_self = g->title;
    game_npdm();
    lfs_bits_swap = g->kind == 4 && game_flags >= 0 && hen_serves_npdm();
    lfs_srs = g->whole ? 0 : game_srs;
    lfs_by_hand = 1;
    save_first = 0;
    asked_n = 0;
}

static u64 target_donor_record(u64 selected) {
    if (!has(selected)) return 0;
    if ((selected >> 56) == 0x04 && has(base01(selected))) return base01(selected);
    return selected;
}

int lfs_target_titles(const LfsGame *g, uint64_t *ids, char (*names)[80], int max) {
    if (!g || !g->home || !ids || !names || max < 0) return -1;
    if (R_FAILED(nsInitialize())) return -1;
    titles_read();
    target_donor_context(g);
    int n = 0;
    const int passes = g->kind == 3 || g->kind == 4 ? 2 : 1;
    for (int pass = 0; pass < passes; pass++)
        for (int k = 0; k < lfs_n && n < max; k++) {
            const u64 d = lfs_ids[k];
            if (!allowed(d, 0) || !of_kind(g->kind, d, pass == 0) ||
                (pass == 1 && of_kind(g->kind, d, 1)) || !usable(d)) continue;
            ids[n] = run_id(d);
            name_of(d, names[n], sizeof names[n]);
            if (!names[n][0]) snprintf(names[n], sizeof names[n], "%016llx", (unsigned long long)d);
            n++;
        }
    nsExit();
    G = NULL;
    return n;
}

/* Terra Battle IL2CPP RVA probes: game-state reader, object-name formatter,
 * transform-tree dumpers and the UI diagnostic logger. Game-specific offsets
 * isolated here, away from the generic Unity runtime. Extracted verbatim from
 * unity_host.c — internal header, included once by unity_host.c. */
#ifndef UNAPK_PROBE_TERRA_BATTLE_H
#define UNAPK_PROBE_TERRA_BATTLE_H


static uint32_t read_game_state(uint64_t ib) {
    if (!g_tb_probe || !ib) return 0xffffffffu;
    uint64_t gk = *(volatile uint64_t *)(uintptr_t)(ib + 0x2b94550);
    if (gk < 0x10000) return 0xffffffffu;
    uint64_t gsf = *(volatile uint64_t *)(uintptr_t)(gk + 0xa0);
    if (gsf < 0x10000) return 0xffffffffu;
    uint64_t ginst = *(volatile uint64_t *)(uintptr_t)gsf;
    if (ginst < 0x10000 || *(volatile uint64_t *)(uintptr_t)ginst != gk) return 0xffffffffu;
    uint64_t gcur = *(volatile uint64_t *)(uintptr_t)(ginst + 0x48);
    if (gcur < 0x10000) return 0xffffffffu;
    return *(volatile uint32_t *)(uintptr_t)(gcur + 0x10);
}

static void il2cpp_obj_name(uint64_t ib, uint64_t obj, char *out, size_t n) {
    out[0] = 0;
    if (!ib || obj < 0x10000) { snprintf(out, n, "null"); return; }
    typedef void *(*fn_get_name_t)(void *obj, void *mi);
    fn_get_name_t get_name = (fn_get_name_t)(uintptr_t)(ib + 0x1fa4f70);
    uint8_t *str = (uint8_t *)get_name((void *)(uintptr_t)obj, NULL);
    if (!str || (uintptr_t)str < 0x10000) { snprintf(out, n, "?"); return; }
    int32_t len = *(int32_t *)(str + 0x10);
    const uint16_t *chars = (const uint16_t *)(str + 0x14);
    if (len < 0) len = 0;
    if ((size_t)len >= n) len = (int32_t)n - 1;
    for (int i = 0; i < len; i++) out[i] = (char)(chars[i] & 0x7f);
    out[len] = 0;
}

typedef void *(*il_fn1_t)(void *self, void *mi);
typedef void *(*il_fn2p_t)(void *self, void *arg, void *mi);
typedef void *(*il_fn2i_t)(void *self, int32_t i, void *mi);
typedef int32_t (*il_fni_t)(void *self, void *mi);
typedef void *(*il_str_new_t)(const char *s);

static void fmt_il2cpp_str(void *s, char *out, size_t n) {
    out[0] = 0;
    if (!s || (uintptr_t)s < 0x10000) return;
    int32_t len = *(int32_t *)((uint8_t *)s + 0x10);
    const uint16_t *chars = (const uint16_t *)((uint8_t *)s + 0x14);
    if (len < 0) len = 0;
    if ((size_t)len >= n) len = (int32_t)n - 1;
    for (int i = 0; i < len; i++) {
        uint16_t c = chars[i];
        out[i] = (c == '\n' || c == '\r') ? ' ' : (c >= 32 && c < 127 ? (char)c : '?');
    }
    out[len] = 0;
}

static void dump_children(uint64_t ib, void *tr, int depth, int maxdepth) {
    il_fni_t child_count = (il_fni_t)(uintptr_t)(ib + 0x1fb3a9c);
    il_fn2i_t get_child = (il_fn2i_t)(uintptr_t)(ib + 0x1fb3eec);
    il_fn1_t comp_go = (il_fn1_t)(uintptr_t)(ib + 0x1d64a8c);
    il_fni_t active = (il_fni_t)(uintptr_t)(ib + 0x1d6abcc);
    il_fn2p_t get_comp = (il_fn2p_t)(uintptr_t)(ib + 0x1d6a798);
    il_fn1_t lbl_text = (il_fn1_t)(uintptr_t)(ib + 0xe8d228);
    static void *s_uilabel = NULL;
    if (!s_uilabel) {
        il_str_new_t sn = (il_str_new_t)dlsym((void *)-1L, "il2cpp_string_new");
        if (!sn) {
            void *h = dlopen("/mnt/work/app/lib/libil2cpp.so", RTLD_NOW);
            if (h) sn = (il_str_new_t)dlsym(h, "il2cpp_string_new");
        }
        if (sn) s_uilabel = sn("UILabel");
    }
    int32_t n = child_count(tr, NULL);
    for (int32_t c = 0; c < n && c < 24; c++) {
        void *ct = get_child(tr, c, NULL);
        if (!ct) continue;
        void *go = comp_go(ct, NULL);
        char nm[64], txt[128];
        txt[0] = 0;
        il2cpp_obj_name(ib, (uint64_t)(uintptr_t)go, nm, sizeof(nm));
        int act = go ? (active(go, NULL) & 1) : 0;
        if (act && go && s_uilabel) {
            void *lbl = get_comp(go, s_uilabel, NULL);
            if (lbl) fmt_il2cpp_str(lbl_text(lbl, NULL), txt, sizeof(txt));
        }
        if (txt[0]) dprintf(1, "[tree] %*s%s = \"%s\"\n", depth * 2, "", nm, txt);
        else dprintf(1, "[tree] %*s%s%s\n", depth * 2, "", nm, act ? "" : " (off)");
        if (act && depth < maxdepth) dump_children(ib, ct, depth + 1, maxdepth);
    }
}

static void dump_sel_tree(uint64_t ib, uint64_t sel) {
    if (!ib || sel < 0x10000) return;
    il_fn1_t go_tr = (il_fn1_t)(uintptr_t)(ib + 0x1d6a9a4);
    il_fn1_t tr_parent = (il_fn1_t)(uintptr_t)(ib + 0x1fab5a8);
    il_fn1_t comp_go = (il_fn1_t)(uintptr_t)(ib + 0x1d64a8c);
    void *t = go_tr((void *)(uintptr_t)sel, NULL);
    void *chain[8];
    int nc = 0;
    char path[512]; path[0] = 0;
    while (t && nc < 8) {
        chain[nc++] = t;
        char nm[64];
        il2cpp_obj_name(ib, (uint64_t)(uintptr_t)comp_go(t, NULL), nm, sizeof(nm));
        size_t pl = strlen(path);
        snprintf(path + pl, sizeof(path) - pl, "%s%s", pl ? " < " : "", nm);
        t = tr_parent(t, NULL);
    }
    dprintf(1, "[tree] path: %s\n", path);
    void *root = chain[nc >= 3 ? 2 : nc - 1];
    char rn[64];
    il2cpp_obj_name(ib, (uint64_t)(uintptr_t)comp_go(root, NULL), rn, sizeof(rn));
    dprintf(1, "[tree] root=%s\n", rn);
    dump_children(ib, root, 1, 3);
}

static uint64_t g_last_tree_sel = 0;

static void log_ui_diag(uint64_t ib, int frame) {
    if (!ib) return;
    uint64_t uk = *(volatile uint64_t *)(uintptr_t)(ib + 0x2b97338);
    uint64_t usf = (uk > 0x10000) ? *(volatile uint64_t *)(uintptr_t)(uk + 0xa0) : 0;
    uint64_t sel = (usf > 0x10000) ? *(volatile uint64_t *)(uintptr_t)(usf + 0xa0) : 0;
    uint64_t hov = (usf > 0x10000) ? *(volatile uint64_t *)(uintptr_t)(usf + 0xf0) : 0;
    uint64_t bl = (usf > 0x10000) ? *(volatile uint64_t *)(uintptr_t)usf : 0;
    uint32_t cn = (bl > 0x10000) ? *(volatile uint32_t *)(uintptr_t)(bl + 0x18) : 0;
    int32_t mw = (usf > 0x10000) ? *(volatile int32_t *)(uintptr_t)(usf + 0xe0) : 0;
    int32_t mh = (usf > 0x10000) ? *(volatile int32_t *)(uintptr_t)(usf + 0xe4) : 0;
    float ltx = (usf > 0x10000) ? *(volatile float *)(uintptr_t)(usf + 0x1c) : 0.0f;
    float lty = (usf > 0x10000) ? *(volatile float *)(uintptr_t)(usf + 0x20) : 0.0f;
    uint64_t umk = *(volatile uint64_t *)(uintptr_t)(ib + 0x2b949b0);
    uint64_t umsf = (umk > 0x10000) ? *(volatile uint64_t *)(uintptr_t)(umk + 0xa0) : 0;
    uint64_t uinst = (umsf > 0x10000) ? *(volatile uint64_t *)(uintptr_t)umsf : 0;
    uint32_t ucnt = (uinst > 0x10000) ? *(volatile uint32_t *)(uintptr_t)(uinst + 0xa0) : 0;
    uint32_t utr = (uinst > 0x10000) ? (*(volatile uint32_t *)(uintptr_t)(uinst + 0xa4) & 0xff) : 0;
    char sname[64], hname[64];
    il2cpp_obj_name(ib, sel, sname, sizeof(sname));
    il2cpp_obj_name(ib, hov, hname, sizeof(hname));
    dprintf(1, "[ui@%d] cams=%u wh=%dx%d ltp=(%.1f,%.1f) sel=0x%lx(%s) hov=0x%lx(%s) mask=%u tr=%u\n",
            frame, cn, mw, mh, ltx, lty, sel, sname, hov, hname, ucnt, utr);
    if (sel > 0x10000 && sel != g_last_tree_sel) {
        g_last_tree_sel = sel;
        dump_sel_tree(ib, sel);
    }
}

#endif /* UNAPK_PROBE_TERRA_BATTLE_H */

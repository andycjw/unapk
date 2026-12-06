/* UniWebView (com.onevcat.uniwebview) bridge backed by a DOM iframe.
 * Extracted from unity_host.c — internal header, included once by unity_host.c.
 * Requires: host_common.h, the unity_jni.h object runtime (JObj, mk_str_utf8_locked,
 * intern_cls_locked, mk_array_locked, ref_dec_locked, get_obj, lock/unlock). */
#ifndef UNAPK_UNITY_WEBVIEW_H
#define UNAPK_UNITY_WEBVIEW_H


/* ---- UniWebView (com.onevcat.uniwebview) backed by a DOM iframe ---- */
#define WV_MAX 8
typedef struct {
    int used;
    char name[128];
    char url[1024];
    char ua[256];
    int x, y, w, h;
    float alpha;
    int shown;
} WvState;
static WvState g_wv[WV_MAX];
static char g_wv_cookie[1024];

static const char *wv_str_arg(void *ref) {
    JObj *o = get_obj(ref);
    return (o && o->kind == OBJ_STR && o->utf8) ? o->utf8 : "";
}

static WvState *wv_find(const char *name) {
    for (int i = 0; i < WV_MAX; i++)
        if (g_wv[i].used && strcmp(g_wv[i].name, name) == 0) return &g_wv[i];
    return NULL;
}
static WvState *wv_new(const char *name) {
    WvState *w = wv_find(name);
    if (w) return w;
    for (int i = 0; i < WV_MAX; i++) {
        if (!g_wv[i].used) {
            memset(&g_wv[i], 0, sizeof(g_wv[i]));
            g_wv[i].used = 1;
            g_wv[i].alpha = 1.0f;
            snprintf(g_wv[i].name, sizeof(g_wv[i].name), "%s", name);
            return &g_wv[i];
        }
    }
    return NULL;
}

/* Queued guest-side events (fired from inside dispatch_method_locked, which
 * already holds jni_mtx — UnitySendMessage must run outside it). The queue
 * holds ready-made OnJavaMessage args: "<name>@<method>@<param>". */
#define WV_EV_CAP 32
static char wv_ev_q[WV_EV_CAP][1024];
static int wv_ev_head = 0, wv_ev_tail = 0;
static void wv_event_locked(const char *name, const char *method, const char *param) {
    int next = (wv_ev_tail + 1) % WV_EV_CAP;
    if (next == wv_ev_head) return;
    snprintf(wv_ev_q[wv_ev_tail], sizeof(wv_ev_q[0]), "%s@%s@%s",
             name ? name : "", method ? method : "", param ? param : "");
    wv_ev_q[wv_ev_tail][sizeof(wv_ev_q[0]) - 1] = 0;
    wv_ev_tail = next;
}

/* Deliver one "<name>@<method>@<param>" message to
 * UniWebViewAndroidStaticListener.OnJavaMessage. Call WITHOUT holding jni_mtx. */
static void wv_deliver(const char *msg) {
    if (!fn_nativeUnitySendMessage || !msg || !msg[0]) return;
    size_t blen = strlen(msg);
    lock();
    void *up_cls = intern_cls_locked("com/unity3d/player/UnityPlayer");
    void *js_obj = mk_str_utf8_locked("UniWebViewAndroidStaticListener");
    void *js_mth = mk_str_utf8_locked("OnJavaMessage");
    void *jb_msg = mk_array_locked("[B", 1, blen);
    if (jb_msg && blen > 0) memcpy(get_obj(jb_msg)->arr_data, msg, blen);
    unlock();
    fn_nativeUnitySendMessage(&g_jni_env, up_cls, js_obj, js_mth, jb_msg);
    lock();
    ref_dec_locked(js_obj);
    ref_dec_locked(js_mth);
    ref_dec_locked(jb_msg);
    unlock();
}

static void wv_op_frame(WvState *w, const char *op) {
    char en[160];
    json_escape_str(w->name, en, sizeof(en));
    host_input_send_json("{\"t\":\"wv\",\"op\":\"%s\",\"name\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}",
                    op, en, w->x, w->y, w->w, w->h);
}
static void wv_op_name(WvState *w, const char *op) {
    char en[160];
    json_escape_str(w->name, en, sizeof(en));
    host_input_send_json("{\"t\":\"wv\",\"op\":\"%s\",\"name\":\"%s\"}", op, en);
}

/* Dispatch for com/onevcat/uniwebview/UniWebViewInterface methods.
 * Returns 1 (with *out set) when a case consumed the call, 0 to fall through.
 * Body moved verbatim out of dispatch_method_locked. */
static int unity_wv_iface_case(void *target, JObj *obj, const char *cls, const char *name, JMemberID *m, const jvalue *args, int nargs, jvalue *out) {
    jvalue res; res.u = 0;
    (void)target;
        /* global (nameless) methods — accept, no-op */
        if (strcmp(name, "prepare") == 0 || strcmp(name, "setLogLevel") == 0 ||
            strcmp(name, "clearCookies") == 0 || strcmp(name, "setJavaScriptEnabled") == 0 ||
            strcmp(name, "setAllowAutoPlay") == 0 || strcmp(name, "setAllowJavaScriptOpenWindow") == 0 ||
            strcmp(name, "setWebContentsDebuggingEnabled") == 0 ||
            strcmp(name, "clearHttpAuthUsernamePassword") == 0 || strcmp(name, "print") == 0) {
            { *out = res; return 1; }
        }
        if (strcmp(name, "setCookie") == 0 && nargs >= 2) {
            snprintf(g_wv_cookie, sizeof(g_wv_cookie), "%s", wv_str_arg(args[1].l));
            { *out = res; return 1; }
        }
        if (strcmp(name, "getCookie") == 0) {
            res.l = mk_str_utf8_locked(g_wv_cookie); { *out = res; return 1; }
        }
        const char *wvn = (nargs >= 1) ? wv_str_arg(args[0].l) : "";
        if (strcmp(name, "init") == 0 && nargs >= 5 && wvn[0]) {
            WvState *w = wv_new(wvn);
            if (!w) { *out = res; return 1; }
            w->x = args[1].i; w->y = args[2].i; w->w = args[3].i; w->h = args[4].i;
            char en[160]; json_escape_str(w->name, en, sizeof(en));
            host_input_send_json("{\"t\":\"wv\",\"op\":\"init\",\"name\":\"%s\",\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d}",
                            en, w->x, w->y, w->w, w->h);
            dprintf(2, "[wv] init %s %d,%d %dx%d\n", w->name, w->x, w->y, w->w, w->h);
            { *out = res; return 1; }
        }
        WvState *w = wvn[0] ? wv_find(wvn) : NULL;
        if (!w) { *out = res; return 1; }
        if (strcmp(name, "destroy") == 0) {
            wv_op_name(w, "destroy");
            dprintf(2, "[wv] destroy %s\n", w->name);
            w->used = 0;
            { *out = res; return 1; }
        }
        if (strcmp(name, "load") == 0 && nargs >= 2) {
            snprintf(w->url, sizeof(w->url), "%s", wv_str_arg(args[1].l));
            /* file:// loads outside apk_assets live on the guest fs — the
               server can't see them, so ship the bytes as an html op. */
            if (strncmp(w->url, "file:///", 8) == 0 &&
                strncmp(w->url, "file:///android_asset/", 22) != 0) {
                int fd = open(w->url + 7, 0 /* O_RDONLY */);
                if (fd >= 0) {
                    size_t cap = 1u << 20;
                    char *html = malloc(cap);
                    size_t nr = 0;
                    while (html && nr < cap - 1) {
                        ssize_t rd = read(fd, html + nr, cap - 1 - nr);
                        if (rd <= 0) break;
                        nr += (size_t)rd;
                    }
                    close(fd);
                    if (html && nr) {
                        html[nr] = 0;
                        char *eh = malloc(nr * 2 + 1);
                        if (eh) {
                            json_escape_str(html, eh, nr * 2 + 1);
                            char en[260], eb[2048];
                            json_escape_str(w->name, en, sizeof(en));
                            json_escape_str(w->url, eb, sizeof(eb));
                            host_input_send_json("{\"t\":\"wv\",\"op\":\"html\",\"name\":\"%s\",\"html\":\"%s\",\"base\":\"%s\"}",
                                            en, eh, eb);
                            free(eh);
                        }
                        free(html);
                        dprintf(2, "[wv] load %s -> %s (file %zuB)\n", w->name, w->url, nr);
                        { *out = res; return 1; }
                    }
                    free(html);
                }
            }
            char en[260], eu[2048];
            json_escape_str(w->name, en, sizeof(en));
            json_escape_str(w->url, eu, sizeof(eu));
            host_input_send_json("{\"t\":\"wv\",\"op\":\"load\",\"name\":\"%s\",\"url\":\"%s\"}", en, eu);
            dprintf(2, "[wv] load %s -> %s\n", w->name, w->url);
            { *out = res; return 1; }
        }
        if (strcmp(name, "loadHTMLString") == 0 && nargs >= 2) {
            const char *html = wv_str_arg(args[1].l);
            snprintf(w->url, sizeof(w->url), "%s", (nargs >= 3) ? wv_str_arg(args[2].l) : "");
            size_t hl = strlen(html);
            char *eh = malloc(hl * 2 + 1);
            if (eh) {
                json_escape_str(html, eh, hl * 2 + 1);
                char en[260], eb[2048];
                json_escape_str(w->name, en, sizeof(en));
                json_escape_str(w->url, eb, sizeof(eb));
                host_input_send_json("{\"t\":\"wv\",\"op\":\"html\",\"name\":\"%s\",\"html\":\"%s\",\"base\":\"%s\"}", en, eh, eb);
                free(eh);
            }
            { *out = res; return 1; }
        }
        if (strcmp(name, "getUrl") == 0) { res.l = mk_str_utf8_locked(w->url); { *out = res; return 1; } }
        if (strcmp(name, "getHTMLContent") == 0) { res.l = mk_str_utf8_locked(""); { *out = res; return 1; } }
        if (strcmp(name, "reload") == 0) { wv_op_name(w, "reload"); { *out = res; return 1; } }
        if (strcmp(name, "stop") == 0) { wv_op_name(w, "stop"); { *out = res; return 1; } }
        if (strcmp(name, "goBack") == 0) { wv_op_name(w, "goback"); { *out = res; return 1; } }
        if (strcmp(name, "goForward") == 0) { wv_op_name(w, "gofwd"); { *out = res; return 1; } }
        if (strcmp(name, "canGoBack") == 0 || strcmp(name, "canGoForward") == 0) {
            res.z = 0; { *out = res; return 1; }
        }
        if (strcmp(name, "setFrame") == 0 && nargs >= 5) {
            w->x = args[1].i; w->y = args[2].i; w->w = args[3].i; w->h = args[4].i;
            wv_op_frame(w, "frame"); { *out = res; return 1; }
        }
        if (strcmp(name, "setPosition") == 0 && nargs >= 3) {
            w->x = args[1].i; w->y = args[2].i;
            wv_op_frame(w, "frame"); { *out = res; return 1; }
        }
        if (strcmp(name, "setSize") == 0 && nargs >= 3) {
            w->w = args[1].i; w->h = args[2].i;
            wv_op_frame(w, "frame"); { *out = res; return 1; }
        }
        if (strcmp(name, "show") == 0) {
            w->shown = 1;
            wv_op_name(w, "show");
            wv_event_locked(w->name, "ShowTransitionFinished", (nargs >= 5) ? wv_str_arg(args[4].l) : "");
            res.z = 1; { *out = res; return 1; }
        }
        if (strcmp(name, "hide") == 0) {
            w->shown = 0;
            wv_op_name(w, "hide");
            wv_event_locked(w->name, "HideTransitionFinished", (nargs >= 5) ? wv_str_arg(args[4].l) : "");
            res.z = 1; { *out = res; return 1; }
        }
        if (strcmp(name, "showWebViewDialog") == 0 && nargs >= 2) {
            w->shown = args[1].z ? 1 : 0;
            wv_op_name(w, w->shown ? "show" : "hide");
            { *out = res; return 1; }
        }
        if (strcmp(name, "animateTo") == 0 && nargs >= 5) {
            w->x = args[1].i; w->y = args[2].i; w->w = args[3].i; w->h = args[4].i;
            wv_op_frame(w, "frame");
            const char *ident = "";
            for (int i = 5; i < nargs; i++) ident = wv_str_arg(args[i].l);
            wv_event_locked(w->name, "AnimateToFinished", ident);
            res.z = 1; { *out = res; return 1; }
        }
        if ((strcmp(name, "evaluateJavaScript") == 0 || strcmp(name, "addJavaScript") == 0) && nargs >= 2) {
            const char *js = wv_str_arg(args[1].l);
            const char *ident = (nargs >= 3) ? wv_str_arg(args[2].l) : "";
            size_t jl = strlen(js);
            char *ej = malloc(jl * 2 + 1);
            if (ej) {
                char en[260], ei[256];
                json_escape_str(w->name, en, sizeof(en));
                json_escape_str(js, ej, jl * 2 + 1);
                json_escape_str(ident, ei, sizeof(ei));
                host_input_send_json("{\"t\":\"wv\",\"op\":\"%s\",\"name\":\"%s\",\"id\":\"%s\",\"js\":\"%s\"}",
                                name[0] == 'e' ? "eval" : "addjs", en, ei, ej);
                free(ej);
            }
            { *out = res; return 1; }
        }
        if (strcmp(name, "setWebViewAlpha") == 0 && nargs >= 2) {
            w->alpha = args[1].f;
            char en[160]; json_escape_str(w->name, en, sizeof(en));
            host_input_send_json("{\"t\":\"wv\",\"op\":\"alpha\",\"name\":\"%s\",\"a\":%.3f}", en, w->alpha);
            { *out = res; return 1; }
        }
        if (strcmp(name, "getWebViewAlpha") == 0) { res.f = w->alpha; { *out = res; return 1; } }
        if (strcmp(name, "getUserAgent") == 0) {
            res.l = mk_str_utf8_locked(w->ua[0] ? w->ua :
                "Mozilla/5.0 (Linux; Android 10) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/120.0.0.0 Mobile Safari/537.36");
            { *out = res; return 1; }
        }
        if (strcmp(name, "setUserAgent") == 0 && nargs >= 2) {
            snprintf(w->ua, sizeof(w->ua), "%s", wv_str_arg(args[1].l));
            { *out = res; return 1; }
        }
        if (strcmp(name, "scrollTo") == 0 && nargs >= 3) {
            char en[160]; json_escape_str(w->name, en, sizeof(en));
            host_input_send_json("{\"t\":\"wv\",\"op\":\"scroll\",\"name\":\"%s\",\"x\":%d,\"y\":%d}", en, args[1].i, args[2].i);
            { *out = res; return 1; }
        }
        /* remaining setters / scheme & trust-list mutations — accept silently */
        if (strncmp(name, "set", 3) == 0 || strncmp(name, "add", 3) == 0 ||
            strncmp(name, "remove", 6) == 0 || strcmp(name, "cleanCache") == 0) {
            { *out = res; return 1; }
        }
        log_miss_locked("M", cls, name, m->sig);
        { *out = res; return 1; }
    return 0;
}

#endif /* UNAPK_UNITY_WEBVIEW_H */

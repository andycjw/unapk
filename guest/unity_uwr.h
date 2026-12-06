/* UnityWebRequest JNI + direct HOST_AF_VSOCK:5004 binary-framed streaming bridge.
 * Extracted from unity_host.c — internal header, included once by unity_host.c.
 * Requires: host_common.h, the unity_jni.h object runtime, unity fn-uwr callback globals. */
#ifndef UNAPK_UNITY_UWR_H
#define UNAPK_UNITY_UWR_H

/* com/unity3d/player/UnityWebRequest.run() — synchronous vsock:5004 round-trip
 * with streaming download callbacks. Body moved verbatim out of
 * dispatch_method_locked; returns 1 (with *out set) when consumed. */
static int unity_uwr_run_case(void *target, JObj *obj, const char *cls, const char *name, JMemberID *m, const jvalue *args, int nargs, jvalue *out) {
    jvalue res; res.u = 0;
    (void)target; (void)cls; (void)name; (void)m; (void)args; (void)nargs;
        KVPair *ck = obj_find_kv_locked(obj, "ctx");
        KVPair *uk = obj_find_kv_locked(obj, "url");
        KVPair *mk = obj_find_kv_locked(obj, "method");
        KVPair *hk = obj_find_kv_locked(obj, "headers");
        int64_t ctx = ck ? (int64_t)ck->val : 0;
        JObj *uo = uk ? get_obj((void *)(uintptr_t)uk->val) : NULL;
        JObj *mo = mk ? get_obj((void *)(uintptr_t)mk->val) : NULL;
        JObj *ho = hk ? get_obj((void *)(uintptr_t)hk->val) : NULL;
        char url[1024], method[32];
        snprintf(url, sizeof(url), "%s", (uo && uo->utf8) ? uo->utf8 : "");
        snprintf(method, sizeof(method), "%s", (mo && mo->utf8 && mo->utf8[0]) ? mo->utf8 : "GET");
        char hlines[2048]; hlines[0] = 0;
        if (ho) {
            for (int hi = 0; hi < ho->nkv; hi++) {
                JObj *vo = get_obj((void *)(uintptr_t)ho->kv[hi].val);
                if (ho->kv[hi].name && vo && vo->utf8) {
                    size_t hl = strlen(hlines);
                    snprintf(hlines + hl, sizeof(hlines) - hl, "%s: %s\r\n", ho->kv[hi].name, vo->utf8);
                }
            }
        }
        void *ucls = g_uwr_cls ? g_uwr_cls : intern_cls_locked("com/unity3d/player/UnityWebRequest");
        g_uwr_cls = ucls;
        unlock();

        /* Validate scheme only — the /uwr endpoint re-parses the verbatim URL
         * for host/port/portMap/TLS routing. */
        if (strncmp(url, "https://", 8) != 0 && strncmp(url, "http://", 7) != 0) {
            lock(); void *ms = mk_str_utf8_locked("Malformed URL"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 5, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }

        /* Optional upload body */
        uint8_t *upbuf = NULL;
        size_t uplen = 0;
        if (fn_uwrUploadCb && (strcmp(method, "POST") == 0 || strcmp(method, "PUT") == 0)) {
            uint8_t *tmp = (uint8_t *)malloc(65536);
            lock();
            void *bb = alloc_obj_locked(OBJ_STUB, "java/nio/ByteBuffer", "upbuf");
            JObj *bbo = get_obj(bb);
            bbo->arr_data = tmp; bbo->arr_len = 65536;
            unlock();
            for (;;) {
                int32_t got = fn_uwrUploadCb(&g_jni_env, ucls, ctx, bb);
                if (got <= 0) break;
                upbuf = (uint8_t *)realloc(upbuf, uplen + (size_t)got);
                memcpy(upbuf + uplen, tmp, (size_t)got);
                uplen += (size_t)got;
            }
            lock(); ref_dec_locked(bb); unlock();
        }

        /* Direct HOST_AF_VSOCK:5004 binary-framed UWR bridge (no inner/outer HTTP
         * framing, no per-asset WebSocket, no 2x body buffering):
         * request  [u32le methodLen][method][u32le urlLen][url][u32le hdrLen][hlines][u32le bodyLen][body]
         * response [u32le status][u32le hdrLen][hdr][raw body bytes to EOF] */
        size_t mlen = strlen(method), ulen = strlen(url), hlen = strlen(hlines);
        int fd = socket(HOST_AF_VSOCK, SOCK_STREAM, 0);
        struct host_sockaddr_vm svm;
        memset(&svm, 0, sizeof(svm));
        svm.svm_family = HOST_AF_VSOCK;
        svm.svm_cid = HOST_VMADDR_CID_HOST;
        svm.svm_port = 5004;
        if (fd < 0 || connect(fd, &svm, (uint32_t)sizeof(svm)) != 0) {
            if (fd >= 0) close(fd);
            if (upbuf) free(upbuf);
            dprintf(2, "[uwr] FAIL connect vsock:5004 %s\n", url);
            lock(); void *ms = mk_str_utf8_locked("connect failed"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }
        size_t fhlen = 16 + mlen + ulen + hlen;
        uint8_t *fh = (uint8_t *)malloc(fhlen);
        if (!fh) {
            close(fd);
            if (upbuf) free(upbuf);
            lock(); void *ms = mk_str_utf8_locked("out of memory"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }
        uint8_t *fp = fh;
        uint32_t lv;
        lv = (uint32_t)mlen; memcpy(fp, &lv, 4); fp += 4;
        memcpy(fp, method, mlen); fp += mlen;
        lv = (uint32_t)ulen; memcpy(fp, &lv, 4); fp += 4;
        memcpy(fp, url, ulen); fp += ulen;
        lv = (uint32_t)hlen; memcpy(fp, &lv, 4); fp += 4;
        memcpy(fp, hlines, hlen); fp += hlen;
        lv = (uint32_t)uplen; memcpy(fp, &lv, 4); fp += 4;
        int wfail = host_write_exact(fd, fh, fhlen);
        if (!wfail && uplen > 0) wfail = host_write_exact(fd, upbuf, uplen);
        free(fh);
        if (upbuf) free(upbuf);
        if (wfail) {
            close(fd);
            dprintf(2, "[uwr] FAIL write %s\n", url);
            lock(); void *ms = mk_str_utf8_locked("write failed"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }

        /* Response frame head: status + header block. status 0 = transport error. */
        uint8_t rh[8];
        if (host_read_exact(fd, rh, 8) != 0) {
            close(fd);
            dprintf(2, "[uwr] FAIL no response %s\n", url);
            lock(); void *ms = mk_str_utf8_locked("no response"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }
        uint32_t status, rhlen;
        memcpy(&status, rh, 4);
        memcpy(&rhlen, rh + 4, 4);
        if (rhlen > 262144) {
            close(fd);
            lock(); void *ms = mk_str_utf8_locked("bad response"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }
        char *rhdr = (char *)malloc((size_t)rhlen + 1);
        if (!rhdr || (rhlen > 0 && host_read_exact(fd, rhdr, rhlen) != 0)) {
            if (rhdr) free(rhdr);
            close(fd);
            lock(); void *ms = mk_str_utf8_locked("bad response"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }
        rhdr[rhlen] = 0;
        if (status == 0) {
            dprintf(2, "[uwr] FAIL transport %s\n", url);
            free(rhdr);
            close(fd);
            lock(); void *ms = mk_str_utf8_locked("transport error"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }
        if (fn_uwrRespCodeCb) fn_uwrRespCodeCb(&g_jni_env, ucls, ctx, (int32_t)status);

        /* Header block lines "Key: Value\r\n" */
        int32_t content_len = -1;
        size_t pos = 0;
        while (pos < rhlen) {
            size_t le = pos;
            while (le < rhlen && rhdr[le] != '\r' && rhdr[le] != '\n') le++;
            size_t col = pos;
            while (col < le && rhdr[col] != ':') col++;
            if (col < le) {
                char hkbuf[128], hvbuf[512];
                size_t kl = col - pos; if (kl >= sizeof(hkbuf)) kl = sizeof(hkbuf) - 1;
                memcpy(hkbuf, rhdr + pos, kl); hkbuf[kl] = 0;
                size_t vp = col + 1; while (vp < le && rhdr[vp] == ' ') vp++;
                size_t vl = le - vp; if (vl >= sizeof(hvbuf)) vl = sizeof(hvbuf) - 1;
                memcpy(hvbuf, rhdr + vp, vl); hvbuf[vl] = 0;
                if (strncasecmp(hkbuf, "content-length", 14) == 0) content_len = (int32_t)strtol(hvbuf, NULL, 10);
                lock(); void *kj = mk_str_utf8_locked(hkbuf), *vj = mk_str_utf8_locked(hvbuf); unlock();
                if (fn_uwrHeaderCb) fn_uwrHeaderCb(&g_jni_env, ucls, ctx, kj, vj);
                lock(); ref_dec_locked(kj); ref_dec_locked(vj); unlock();
            }
            pos = le;
            while (pos < rhlen && (rhdr[pos] == '\r' || rhdr[pos] == '\n')) pos++;
        }
        free(rhdr);
        if (content_len >= 0 && fn_uwrContentLenCb) fn_uwrContentLenCb(&g_jni_env, ucls, ctx, content_len);

        /* Stream body chunks through one reusable 64 KiB buffer + one wrapper object */
        uint8_t *dnbuf = (uint8_t *)malloc(65536);
        lock();
        void *bb = alloc_obj_locked(OBJ_STUB, "java/nio/ByteBuffer", "dnbuf");
        JObj *bbo = get_obj(bb);
        if (bbo && dnbuf) { bbo->arr_data = dnbuf; bbo->arr_len = 0; }
        unlock();
        if (!bbo || !dnbuf) {
            if (dnbuf && (!bbo || bbo->arr_data != dnbuf)) free(dnbuf);
            close(fd);
            if (bb) { lock(); ref_dec_locked(bb); unlock(); }
            lock(); void *ms = mk_str_utf8_locked("out of memory"); unlock();
            if (fn_uwrErrorCb) fn_uwrErrorCb(&g_jni_env, ucls, ctx, 2, ms);
            lock(); ref_dec_locked(ms); { *out = res; return 1; }
        }
        size_t total = 0;
        for (;;) {
            ssize_t n = recv(fd, dnbuf, 65536, 0);
            if (n <= 0) break;
            total += (size_t)n;
            if (fn_uwrDownloadCb) {
                lock();
                JObj *bj = get_obj(bb);
                if (bj) bj->arr_len = (size_t)n;
                unlock();
                fn_uwrDownloadCb(&g_jni_env, ucls, ctx, bb, (int32_t)n);
            }
        }
        close(fd);
        if (content_len < 0 && fn_uwrContentLenCb) fn_uwrContentLenCb(&g_jni_env, ucls, ctx, (int32_t)total);
        lock(); ref_dec_locked(bb); unlock();
        dprintf(2, "[uwr] done %s status=%u body=%zuB\n", url, status, total);
        lock();
        { *out = res; return 1; }
    return 0;
}

#endif /* UNAPK_UNITY_UWR_H */

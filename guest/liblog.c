#include <stdarg.h>
#include <stddef.h>

extern int vsnprintf(char *str, size_t size, const char *fmt, va_list ap);
extern int dprintf(int fd, const char *fmt, ...);

int __android_log_write(int prio, const char *tag, const char *text) {
    dprintf(2, "[android/%d %s] %s\n", prio, tag ? tag : "?", text ? text : "");
    return 0;
}

int __android_log_vprint(int prio, const char *tag, const char *fmt, va_list ap) {
    char buf[1024];
    vsnprintf(buf, sizeof(buf), fmt ? fmt : "", ap);
    return __android_log_write(prio, tag, buf);
}

int __android_log_print(int prio, const char *tag, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = __android_log_vprint(prio, tag, fmt, ap);
    va_end(ap);
    return r;
}

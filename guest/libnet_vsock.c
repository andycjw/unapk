#include <stddef.h>
#include <stdarg.h>

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef int int32_t;
typedef long ssize_t;

extern void *dlsym(void *handle, const char *symbol);
extern int dprintf(int fd, const char *fmt, ...);
extern int strcmp(const char *a, const char *b);
extern void *memcpy(void *d, const void *s, size_t n);
extern void *memset(void *d, int c, size_t n);
extern char *getenv(const char *name);
extern int socket(int domain, int type, int protocol);
extern int dup2(int oldfd, int newfd);
extern int close(int fd);
extern int fcntl(int fd, int cmd, ...);
extern ssize_t write(int fd, const void *buf, size_t count);

#define RTLD_NEXT ((void *)-1L)
#define AF_INET 2
#define AF_VSOCK 40
#define SOCK_STREAM 1
#define VMADDR_CID_HOST 2
#define F_GETFL 3
#define F_SETFL 4
#define O_NONBLOCK 0x800
#define SOL_SOCKET 1
#define SO_ERROR 4
#define NET_VSOCK_PORT 5001

typedef int (*fn_getaddrinfo_t)(const char *node, const char *svc, const void *hints, void **res);
typedef int (*fn_connect_t)(int fd, const void *addr, uint32_t addrlen);
typedef int (*fn_close_t)(int fd);
typedef int (*fn_setsockopt_t)(int fd, int level, int optname, const void *optval, uint32_t optlen);
typedef int (*fn_getsockopt_t)(int fd, int level, int optname, void *optval, uint32_t *optlen);
typedef int (*fn_getpeername_t)(int fd, void *addr, uint32_t *addrlen);
typedef int (*fn_getsockname_t)(int fd, void *addr, uint32_t *addrlen);

static fn_getaddrinfo_t real_getaddrinfo = NULL;
static fn_connect_t real_connect = NULL;
static fn_close_t real_close = NULL;
static fn_setsockopt_t real_setsockopt = NULL;
static fn_getsockopt_t real_getsockopt = NULL;
static fn_getpeername_t real_getpeername = NULL;
static fn_getsockname_t real_getsockname = NULL;

static uint16_t g_vsock_port[4096];

static int use_vsock(void) {
    const char *e = getenv("UNAPK_NET_VSOCK");
    return e && e[0] == '1';
}

struct my_hostent {
    char *h_name;
    char **h_aliases;
    int32_t h_addrtype;
    int32_t h_length;
    char **h_addr_list;
};
static uint8_t g_ip_10022[4] = {10, 0, 2, 2};
static char *g_addr_list[2] = {(char *)g_ip_10022, NULL};
static char *g_aliases[1] = {NULL};
static struct my_hostent g_he = {
    (char *)"10.0.2.2", g_aliases, AF_INET, 4, g_addr_list
};

void *gethostbyname(const char *name) {
    dprintf(2, "[net] gethostbyname(%s) -> 10.0.2.2\n", name ? name : "NULL");
    return &g_he;
}

int gethostbyname_r(const char *name, void *ret, char *buf, size_t buflen, void **result, int *h_errnop) {
    (void)buf; (void)buflen;
    dprintf(2, "[net] gethostbyname_r(%s) -> 10.0.2.2\n", name ? name : "NULL");
    if (ret) memcpy(ret, &g_he, sizeof(g_he));
    if (result) *result = ret ? ret : &g_he;
    if (h_errnop) *h_errnop = 0;
    return 0;
}

int getaddrinfo(const char *node, const char *service, const void *hints, void **res) {
    if (!real_getaddrinfo) real_getaddrinfo = (fn_getaddrinfo_t)dlsym(RTLD_NEXT, "getaddrinfo");
    const char *orig_node = node;
    const char *svc = service;
    if (svc) {
        if (strcmp(svc, "http") == 0) svc = "80";
        else if (strcmp(svc, "https") == 0) svc = "443";
    }
    if (node && strcmp(node, "127.0.0.1") != 0 && strcmp(node, "::1") != 0 && strcmp(node, "localhost") != 0) {
        node = use_vsock() ? "127.0.0.1" : "10.0.2.2";
    }
    uint8_t hcopy[64];
    const void *hp = hints;
    if (hints && use_vsock()) {
        memcpy(hcopy, hints, sizeof(hcopy));
        /* Clear AI_ADDRCONFIG (0x400) in ai_flags (first int32) */
        int32_t fl;
        memcpy(&fl, hcopy, 4);
        fl &= ~0x400;
        memcpy(hcopy, &fl, 4);
        hp = hcopy;
    }
    int r = real_getaddrinfo ? real_getaddrinfo(node, svc, hp, res) : -1;
    dprintf(2, "[net] getaddrinfo(%s, %s) -> %s:%s rc=%d\n",
            orig_node ? orig_node : "NULL", service ? service : "NULL",
            node ? node : "NULL", svc ? svc : "NULL", r);
    return r;
}

struct sockaddr_vm_s {
    uint16_t svm_family;
    uint16_t svm_reserved1;
    uint32_t svm_port;
    uint32_t svm_cid;
    uint8_t svm_flags;
    uint8_t svm_zero[3];
};

int connect(int fd, const void *addr, uint32_t addrlen) {
    if (!real_connect) real_connect = (fn_connect_t)dlsym(RTLD_NEXT, "connect");
    if (!real_close) real_close = (fn_close_t)dlsym(RTLD_NEXT, "close");
    uint8_t buf[128];
    if (addr && addrlen >= 8 && addrlen <= sizeof(buf)) {
        memcpy(buf, addr, addrlen);
        uint16_t fam = (uint16_t)(buf[0] | (buf[1] << 8));
        if (fam == AF_INET) {
            uint16_t port = (uint16_t)((buf[2] << 8) | buf[3]);
            if (use_vsock() && (port == 80 || port == 443 || port == 9500)) {
                int fl = fcntl(fd, F_GETFL, 0);
                int vfd = socket(AF_VSOCK, SOCK_STREAM, 0);
                if (vfd < 0) {
                    dprintf(2, "[net-vsock] socket(AF_VSOCK) failed for :%u\n", port);
                    return -1;
                }
                struct sockaddr_vm_s svm;
                memset(&svm, 0, sizeof(svm));
                svm.svm_family = AF_VSOCK;
                svm.svm_cid = VMADDR_CID_HOST;
                svm.svm_port = NET_VSOCK_PORT;
                int rc = real_connect(vfd, &svm, (uint32_t)sizeof(svm));
                if (rc != 0) {
                    dprintf(2, "[net-vsock] connect(cid=2,port=%u) failed rc=%d for :%u\n",
                            NET_VSOCK_PORT, rc, port);
                    real_close(vfd);
                    return rc;
                }
                uint8_t hdr[2] = { (uint8_t)(port >> 8), (uint8_t)(port & 0xff) };
                ssize_t w = write(vfd, hdr, 2);
                if (w != 2) {
                    real_close(vfd);
                    return -1;
                }
                if (dup2(vfd, fd) < 0) {
                    real_close(vfd);
                    return -1;
                }
                real_close(vfd);
                if (fl >= 0 && (fl & O_NONBLOCK)) {
                    fcntl(fd, F_SETFL, fl);
                }
                if (fd >= 0 && fd < 4096) g_vsock_port[fd] = port;
                dprintf(2, "[net-vsock] connect fd=%d :%u -> vsock:2:%u rc=0\n",
                        fd, port, NET_VSOCK_PORT);
                return 0;
            }
            uint16_t nport = port;
            if (port == 80) nport = 8080;
            else if (port == 443) nport = 9443;
            if (port == 80 || port == 443 || (buf[4] != 127)) {
                buf[4] = 10; buf[5] = 0; buf[6] = 2; buf[7] = 2;
                buf[2] = (uint8_t)(nport >> 8);
                buf[3] = (uint8_t)(nport & 0xff);
                int rc = real_connect ? real_connect(fd, buf, addrlen) : -1;
                dprintf(2, "[net] connect fd=%d :%u -> 10.0.2.2:%u rc=%d\n", fd, port, nport, rc);
                return rc;
            }
        }
    }
    return real_connect ? real_connect(fd, addr, addrlen) : -1;
}

int close(int fd) {
    if (!real_close) real_close = (fn_close_t)dlsym(RTLD_NEXT, "close");
    if (fd >= 0 && fd < 4096) g_vsock_port[fd] = 0;
    return real_close ? real_close(fd) : -1;
}

int setsockopt(int fd, int level, int optname, const void *optval, uint32_t optlen) {
    if (!real_setsockopt) real_setsockopt = (fn_setsockopt_t)dlsym(RTLD_NEXT, "setsockopt");
    int rc = real_setsockopt ? real_setsockopt(fd, level, optname, optval, optlen) : 0;
    if (rc < 0 && fd >= 0 && fd < 4096 && g_vsock_port[fd]) return 0;
    return rc;
}

int getsockopt(int fd, int level, int optname, void *optval, uint32_t *optlen) {
    if (!real_getsockopt) real_getsockopt = (fn_getsockopt_t)dlsym(RTLD_NEXT, "getsockopt");
    if (fd >= 0 && fd < 4096 && g_vsock_port[fd] && level == SOL_SOCKET && optname == SO_ERROR) {
        if (optval && optlen && *optlen >= 4) {
            int32_t zero = 0;
            memcpy(optval, &zero, 4);
            *optlen = 4;
        }
        return 0;
    }
    return real_getsockopt ? real_getsockopt(fd, level, optname, optval, optlen) : -1;
}

int getpeername(int fd, void *addr, uint32_t *addrlen) {
    if (!real_getpeername) real_getpeername = (fn_getpeername_t)dlsym(RTLD_NEXT, "getpeername");
    if (fd >= 0 && fd < 4096 && g_vsock_port[fd] && addr && addrlen && *addrlen >= 16) {
        uint8_t sa[16];
        memset(sa, 0, sizeof(sa));
        uint16_t p = g_vsock_port[fd];
        sa[0] = AF_INET; sa[1] = 0;
        sa[2] = (uint8_t)(p >> 8); sa[3] = (uint8_t)(p & 0xff);
        sa[4] = 10; sa[5] = 0; sa[6] = 2; sa[7] = 2;
        memcpy(addr, sa, 16);
        *addrlen = 16;
        return 0;
    }
    return real_getpeername ? real_getpeername(fd, addr, addrlen) : -1;
}

int getsockname(int fd, void *addr, uint32_t *addrlen) {
    if (!real_getsockname) real_getsockname = (fn_getsockname_t)dlsym(RTLD_NEXT, "getsockname");
    if (fd >= 0 && fd < 4096 && g_vsock_port[fd] && addr && addrlen && *addrlen >= 16) {
        uint8_t sa[16];
        memset(sa, 0, sizeof(sa));
        uint16_t p = (uint16_t)(40000 + (fd & 0xfff));
        sa[0] = AF_INET; sa[1] = 0;
        sa[2] = (uint8_t)(p >> 8); sa[3] = (uint8_t)(p & 0xff);
        sa[4] = 127; sa[5] = 0; sa[6] = 0; sa[7] = 1;
        memcpy(addr, sa, 16);
        *addrlen = 16;
        return 0;
    }
    return real_getsockname ? real_getsockname(fd, addr, addrlen) : -1;
}

#include <stddef.h>

typedef unsigned char uint8_t;
typedef signed short int16_t;
typedef unsigned short uint16_t;
typedef int int32_t;
typedef unsigned int uint32_t;
typedef unsigned long uint64_t;
typedef long ssize_t;
typedef long pthread_t;

struct timespec { long tv_sec; long tv_nsec; };

extern void *malloc(size_t sz);
extern void free(void *p);
extern void *memcpy(void *d, const void *s, size_t n);
extern void *memset(void *s, int c, size_t n);
extern int dprintf(int fd, const char *fmt, ...);
extern char *getenv(const char *name);
extern int socket(int domain, int type, int protocol);
extern int connect(int fd, const void *addr, uint32_t addrlen);
extern ssize_t write(int fd, const void *buf, size_t count);
extern int close(int fd);
extern int clock_gettime(int clk_id, struct timespec *tp);
extern int clock_nanosleep(int clk_id, int flags, const struct timespec *req, struct timespec *rem);
extern long sysconf(int name);
extern int sched_setaffinity(int pid, size_t cpusetsize, const void *mask);
extern int sched_getaffinity(int pid, size_t cpusetsize, void *mask);
extern int pthread_mutex_init(void *m, const void *attr);
extern int pthread_mutex_lock(void *m);
extern int pthread_mutex_unlock(void *m);
extern int pthread_cond_init(void *c, const void *attr);
extern int pthread_cond_wait(void *c, void *m);
extern int pthread_cond_signal(void *c);
extern int pthread_create(pthread_t *thr, const void *attr, void *(*fn)(void *), void *arg);

#define CLOCK_MONOTONIC 1
#define TIMER_ABSTIME 1
#define AF_VSOCK 40
#define SOCK_STREAM 1
#define VMADDR_CID_HOST 2
#define AUDIO_VSOCK_PORT 5003

#define SL_RESULT_SUCCESS            0
#define SL_RESULT_PARAMETER_INVALID  2
#define SL_RESULT_FEATURE_UNSUPPORTED 12
#define SL_OBJECT_STATE_UNREALIZED   1
#define SL_OBJECT_STATE_REALIZED     2
#define SL_PLAYSTATE_STOPPED         1
#define SL_PLAYSTATE_PAUSED          2
#define SL_PLAYSTATE_PLAYING         3
#define SL_DATAFORMAT_PCM            2

typedef uint32_t SLresult;
typedef uint32_t SLuint32;
typedef int32_t  SLint32;
typedef uint16_t SLuint16;
typedef int16_t  SLint16;
typedef uint32_t SLboolean;
typedef uint32_t SLmillisecond;
typedef uint8_t  SLchar;

typedef struct SLInterfaceID_ {
    uint32_t id;
} SLInterfaceID_;
typedef const SLInterfaceID_ *SLInterfaceID;

static const SLInterfaceID_ IID_OBJ_DATA    = { 1 };
static const SLInterfaceID_ IID_ENG_DATA    = { 2 };
static const SLInterfaceID_ IID_PLAY_DATA   = { 3 };
static const SLInterfaceID_ IID_BQ_DATA     = { 4 };
static const SLInterfaceID_ IID_CFG_DATA    = { 5 };
static const SLInterfaceID_ IID_REC_DATA    = { 6 };
static const SLInterfaceID_ IID_VOL_DATA    = { 7 };

const SLInterfaceID SL_IID_OBJECT                  = &IID_OBJ_DATA;
const SLInterfaceID SL_IID_ENGINE                  = &IID_ENG_DATA;
const SLInterfaceID SL_IID_PLAY                    = &IID_PLAY_DATA;
const SLInterfaceID SL_IID_ANDROIDSIMPLEBUFFERQUEUE = &IID_BQ_DATA;
const SLInterfaceID SL_IID_BUFFERQUEUE             = &IID_BQ_DATA;
const SLInterfaceID SL_IID_ANDROIDCONFIGURATION    = &IID_CFG_DATA;
const SLInterfaceID SL_IID_RECORD                  = &IID_REC_DATA;
const SLInterfaceID SL_IID_VOLUME                  = &IID_VOL_DATA;

typedef const struct SLObjectItf_ * const *SLObjectItf;
typedef const struct SLEngineItf_ * const *SLEngineItf;
typedef const struct SLPlayItf_ * const *SLPlayItf;
typedef const struct SLAndroidSimpleBufferQueueItf_ * const *SLAndroidSimpleBufferQueueItf;
typedef const struct SLAndroidConfigurationItf_ * const *SLAndroidConfigurationItf;

typedef void (*slObjectCallback)(SLObjectItf caller, const void *pContext, SLuint32 event, SLresult result, SLuint32 param, void *pInterface);
typedef void (*slPlayCallback)(SLPlayItf caller, void *pContext, SLuint32 event);
typedef void (*slAndroidSimpleBufferQueueCallback)(SLAndroidSimpleBufferQueueItf caller, void *pContext);

typedef struct {
    SLuint32 count;
    SLuint32 index;
} SLAndroidSimpleBufferQueueState;

typedef struct {
    void *pLocator;
    void *pFormat;
} SLDataSource;

typedef struct {
    void *pLocator;
    void *pFormat;
} SLDataSink;

typedef struct {
    SLuint32 formatType;
    SLuint32 numChannels;
    SLuint32 samplesPerSec; /* milliHertz! */
    SLuint32 bitsPerSample;
    SLuint32 containerSize;
    SLuint32 channelMask;
    SLuint32 endianness;
} SLDataFormat_PCM;

struct SLObjectItf_ {
    SLresult (*Realize)(SLObjectItf self, SLboolean async);
    SLresult (*Resume)(SLObjectItf self, SLboolean async);
    SLresult (*GetState)(SLObjectItf self, SLuint32 *pState);
    SLresult (*GetInterface)(SLObjectItf self, const SLInterfaceID iid, void *pInterface);
    SLresult (*RegisterCallback)(SLObjectItf self, slObjectCallback cb, void *pContext);
    void     (*AbortAsyncOperation)(SLObjectItf self);
    void     (*Destroy)(SLObjectItf self);
    SLresult (*SetPriority)(SLObjectItf self, SLint32 priority, SLboolean preemptable);
    SLresult (*GetPriority)(SLObjectItf self, SLint32 *pPriority, SLboolean *pPreemptable);
    SLresult (*SetLossOfControlInterfaces)(SLObjectItf self, SLint16 num, SLInterfaceID *pIds, SLboolean enabled);
};

struct SLEngineItf_ {
    SLresult (*CreateLEDDevice)(SLEngineItf self, SLObjectItf *pDevice, SLuint32 deviceID, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*CreateVibraDevice)(SLEngineItf self, SLObjectItf *pDevice, SLuint32 deviceID, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*CreateAudioPlayer)(SLEngineItf self, SLObjectItf *pPlayer, SLDataSource *pAudioSrc, SLDataSink *pAudioSnk, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*CreateAudioRecorder)(SLEngineItf self, SLObjectItf *pRecorder, SLDataSource *pAudioSrc, SLDataSink *pAudioSnk, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*CreateMidiPlayer)(SLEngineItf self, SLObjectItf *pPlayer, SLDataSource *pMIDISrc, SLDataSource *pBankSrc, SLDataSink *pAudioOutput, SLDataSink *pVibra, SLDataSink *pLEDArray, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*CreateListener)(SLEngineItf self, SLObjectItf *pListener, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*Create3DGroup)(SLEngineItf self, SLObjectItf *pGroup, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*CreateOutputMix)(SLEngineItf self, SLObjectItf *pMix, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*CreateMetadataExtractor)(SLEngineItf self, SLObjectItf *pMetadataExtractor, SLDataSource *pDataSource, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*CreateExtensionObject)(SLEngineItf self, SLObjectItf *pObject, void *pParameters, SLuint32 objectID, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req);
    SLresult (*QueryNumSupportedInterfaces)(SLEngineItf self, SLuint32 objectID, SLuint32 *pNumSupportedInterfaces);
    SLresult (*QuerySupportedInterfaces)(SLEngineItf self, SLuint32 objectID, SLuint32 index, SLInterfaceID *pInterfaceId);
    SLresult (*QueryNumSupportedExtensions)(SLEngineItf self, SLuint32 *pNumExtensions);
    SLresult (*QuerySupportedExtensions)(SLEngineItf self, SLuint32 index, SLchar *pExtensionName, SLint16 *pNameLength);
    SLresult (*IsExtensionSupported)(SLEngineItf self, const SLchar *pExtensionName, SLboolean *pSupported);
};

struct SLPlayItf_ {
    SLresult (*SetPlayState)(SLPlayItf self, SLuint32 state);
    SLresult (*GetPlayState)(SLPlayItf self, SLuint32 *pState);
    SLresult (*GetDuration)(SLPlayItf self, SLmillisecond *pMsec);
    SLresult (*GetPosition)(SLPlayItf self, SLmillisecond *pMsec);
    SLresult (*RegisterCallback)(SLPlayItf self, slPlayCallback cb, void *pContext);
    SLresult (*SetCallbackEventsMask)(SLPlayItf self, SLuint32 eventFlags);
    SLresult (*GetCallbackEventsMask)(SLPlayItf self, SLuint32 *pEventFlags);
    SLresult (*SetMarkerPosition)(SLPlayItf self, SLmillisecond mSec);
    SLresult (*ClearMarkerPosition)(SLPlayItf self);
    SLresult (*GetMarkerPosition)(SLPlayItf self, SLmillisecond *pMsec);
    SLresult (*SetPositionUpdatePeriod)(SLPlayItf self, SLmillisecond mSec);
    SLresult (*GetPositionUpdatePeriod)(SLPlayItf self, SLmillisecond *pMsec);
};

struct SLAndroidSimpleBufferQueueItf_ {
    SLresult (*Enqueue)(SLAndroidSimpleBufferQueueItf self, const void *pBuffer, SLuint32 size);
    SLresult (*Clear)(SLAndroidSimpleBufferQueueItf self);
    SLresult (*GetState)(SLAndroidSimpleBufferQueueItf self, SLAndroidSimpleBufferQueueState *pState);
    SLresult (*RegisterCallback)(SLAndroidSimpleBufferQueueItf self, slAndroidSimpleBufferQueueCallback callback, void *pContext);
};

struct SLAndroidConfigurationItf_ {
    SLresult (*SetConfiguration)(SLAndroidConfigurationItf self, const SLchar *configKey, const void *pConfigValue, SLuint32 valueSize);
    SLresult (*GetConfiguration)(SLAndroidConfigurationItf self, const SLchar *configKey, SLuint32 *pValueSize, void *pConfigValue);
};

struct sockaddr_vm_sl {
    uint16_t svm_family;
    uint16_t svm_reserved1;
    uint32_t svm_port;
    uint32_t svm_cid;
    uint8_t svm_flags;
    uint8_t svm_zero[3];
};

/* ---- Player state (hardware-style fixed DMA ring + burst TX) ---- */
#define BQ_CAP 16
#define BQ_INLINE_MAX 4096
#define AUDIO_BURST_BYTES 8192 /* 2048 frames @ 48kHz stereo 16-bit = 42.7ms */

typedef struct {
    uint8_t *heap_data;
    uint32_t size;
    uint8_t inline_data[BQ_INLINE_MAX];
} BqBuf;

typedef struct PlayerObj {
    const struct SLObjectItf_ *obj_vt;
    const struct SLPlayItf_ *play_vt;
    const struct SLAndroidSimpleBufferQueueItf_ *bq_vt;
    const struct SLAndroidConfigurationItf_ *cfg_vt;
    SLuint32 obj_state;
    SLuint32 play_state;
    uint32_t sample_rate;
    uint16_t channels;
    uint16_t bits;
    uint32_t pos_ms;
    slAndroidSimpleBufferQueueCallback bq_cb;
    void *bq_ctx;
    BqBuf q[BQ_CAP];
    int q_head, q_tail, q_count;
    uint32_t played_index;
    int alive;
    int thread_started;
    int vsock_fd;
    uint64_t mtx[8];
    uint64_t cond[8];
    pthread_t tid;
    uint8_t tx_pkt[12 + 32768];
} PlayerObj;

typedef struct EngineObj {
    const struct SLObjectItf_ *obj_vt;
    const struct SLEngineItf_ *eng_vt;
    SLuint32 obj_state;
} EngineObj;

typedef struct MixObj {
    const struct SLObjectItf_ *obj_vt;
    SLuint32 obj_state;
} MixObj;

static uint64_t mono_us(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000ULL + (uint64_t)ts.tv_nsec / 1000ULL;
}

static int vsock_write_all(int fd, const void *p, size_t n) {
    const uint8_t *b = (const uint8_t *)p;
    size_t off = 0;
    while (off < n) {
        ssize_t w = write(fd, b + off, n - off);
        if (w <= 0) return -1;
        off += (size_t)w;
    }
    return 0;
}

static void open_audio_vsock(PlayerObj *pl) {
    if (pl->vsock_fd >= 0) return;
    const char *e = getenv("UNAPK_AUDIO_VSOCK");
    if (!e || e[0] != '1') return;
    int fd = socket(AF_VSOCK, SOCK_STREAM, 0);
    if (fd < 0) return;
    struct sockaddr_vm_sl svm;
    memset(&svm, 0, sizeof(svm));
    svm.svm_family = AF_VSOCK;
    svm.svm_cid = VMADDR_CID_HOST;
    svm.svm_port = AUDIO_VSOCK_PORT;
    if (connect(fd, &svm, (uint32_t)sizeof(svm)) != 0) {
        dprintf(2, "[sles] vsock connect cid=2 port=%u failed\n", AUDIO_VSOCK_PORT);
        close(fd);
        return;
    }
    pl->vsock_fd = fd;
    dprintf(2, "[sles] audio vsock connected fd=%d rate=%u ch=%u bits=%u\n",
            fd, pl->sample_rate, pl->channels, pl->bits);
}

static void *audio_pump_thread(void *arg) {
    PlayerObj *pl = (PlayerObj *)arg;
    /* Pin audio pump to the second allowed cpu so UnityMain keeps its vCPU's JIT cache warm */
    {
        unsigned long allowed = 0;
        if (sched_getaffinity(0, sizeof(allowed), &allowed) == 0 && allowed) {
            int seen = -1;
            for (int i = 0; i < 64; i++) {
                if (!(allowed & (1UL << i))) continue;
                if (++seen == 1) {
                    unsigned long mask = 1UL << i;
                    sched_setaffinity(0, sizeof(mask), &mask);
                    break;
                }
            }
        }
    }
    open_audio_vsock(pl);
    uint64_t next_us = mono_us();
    uint64_t total_chunks = 0;
    uint32_t burst_bytes = 0;

    for (;;) {
        pthread_mutex_lock(pl->mtx);
        while (pl->alive && (pl->play_state != SL_PLAYSTATE_PLAYING || pl->q_count == 0)) {
            if (burst_bytes > 0) {
                uint32_t r0 = pl->sample_rate ? pl->sample_rate : 48000;
                uint16_t c0 = pl->channels ? pl->channels : 2;
                uint16_t b0 = pl->bits ? pl->bits : 16;
                if (pl->vsock_fd >= 0) {
                    memcpy(pl->tx_pkt + 0, &r0, 4);
                    memcpy(pl->tx_pkt + 4, &c0, 2);
                    memcpy(pl->tx_pkt + 6, &b0, 2);
                    memcpy(pl->tx_pkt + 8, &burst_bytes, 4);
                    if (vsock_write_all(pl->vsock_fd, pl->tx_pkt, 12 + burst_bytes) != 0) {
                        close(pl->vsock_fd);
                        pl->vsock_fd = -1;
                    }
                }
                burst_bytes = 0;
            }
            pthread_cond_wait(pl->cond, pl->mtx);
            next_us = mono_us();
        }
        if (!pl->alive) {
            pthread_mutex_unlock(pl->mtx);
            break;
        }
        BqBuf *slot = &pl->q[pl->q_head];
        uint32_t sz = slot->size;
        uint8_t *heap = slot->heap_data;
        slot->heap_data = NULL;
        const uint8_t *src = heap ? heap : slot->inline_data;
        uint32_t rate = pl->sample_rate ? pl->sample_rate : 48000;
        uint16_t ch = pl->channels ? pl->channels : 2;
        uint16_t bits = pl->bits ? pl->bits : 16;
        slAndroidSimpleBufferQueueCallback cb = pl->bq_cb;
        void *ctx = pl->bq_ctx;
        if (burst_bytes + sz <= sizeof(pl->tx_pkt) - 12) {
            memcpy(pl->tx_pkt + 12 + burst_bytes, src, sz);
            burst_bytes += sz;
        } else if (pl->vsock_fd >= 0 && burst_bytes > 0) {
            memcpy(pl->tx_pkt + 0, &rate, 4);
            memcpy(pl->tx_pkt + 4, &ch, 2);
            memcpy(pl->tx_pkt + 6, &bits, 2);
            memcpy(pl->tx_pkt + 8, &burst_bytes, 4);
            if (vsock_write_all(pl->vsock_fd, pl->tx_pkt, 12 + burst_bytes) != 0) {
                close(pl->vsock_fd);
                pl->vsock_fd = -1;
            }
            burst_bytes = 0;
            if (sz <= sizeof(pl->tx_pkt) - 12) {
                memcpy(pl->tx_pkt + 12, src, sz);
                burst_bytes = sz;
            }
        }
        pl->q_head = (pl->q_head + 1) % BQ_CAP;
        pl->q_count--;
        pl->played_index++;
        pthread_mutex_unlock(pl->mtx);

        if (heap) free(heap);

        uint32_t bpf = (uint32_t)ch * ((uint32_t)bits / 8u);
        if (bpf == 0) bpf = 4;
        uint32_t frames = sz / bpf;
        uint64_t dur_us = ((uint64_t)frames * 1000000ULL) / (uint64_t)rate;
        if (dur_us < 2000) dur_us = 2000;
        if (dur_us > 100000) dur_us = 100000;
        pl->pos_ms += (uint32_t)(dur_us / 1000ULL);
        next_us += dur_us;
        total_chunks++;
        if (total_chunks == 1 || total_chunks == 50) {
            dprintf(2, "[sles] pumped chunk #%lu (%uB, %u frames, %luus)\n",
                    (unsigned long)total_chunks, sz, frames, (unsigned long)dur_us);
        }

        /* Flush once per ~42.7ms DMA burst (8x fewer vsock syscalls) */
        if (burst_bytes >= AUDIO_BURST_BYTES) {
            if (pl->vsock_fd >= 0) {
                memcpy(pl->tx_pkt + 0, &rate, 4);
                memcpy(pl->tx_pkt + 4, &ch, 2);
                memcpy(pl->tx_pkt + 6, &bits, 2);
                memcpy(pl->tx_pkt + 8, &burst_bytes, 4);
                if (vsock_write_all(pl->vsock_fd, pl->tx_pkt, 12 + burst_bytes) != 0) {
                    close(pl->vsock_fd);
                    pl->vsock_fd = -1;
                }
            }
            burst_bytes = 0;
        }

        /* Pace to real-time wall clock before invoking FMOD's buffer-done callback.
           The callback must fire at the buffer-consumption rate: firing it in
           bursts starves FMOD's mixer, which then resubmits stale buffers. */
        uint64_t now = mono_us();
        if (next_us > now) {
            if (next_us > now + 100000) next_us = now + 100000;
            /* clock_nanosleep(TIMER_ABSTIME) takes unkernel's fast timer path:
               ~1us overhead vs ~800us for a relative nanosleep/usleep. */
            struct timespec ts = { (long)(next_us / 1000000), (long)((next_us % 1000000) * 1000) };
            while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) != 0 && mono_us() < next_us) {}
        } else if (now - next_us > 200000) {
            next_us = now;
        }

        if (cb && pl->alive) {
            cb((SLAndroidSimpleBufferQueueItf)&pl->bq_vt, ctx);
        }
    }
    if (pl->vsock_fd >= 0) { close(pl->vsock_fd); pl->vsock_fd = -1; }
    return NULL;
}

/* ---- Forward declarations of vtables ---- */
static const struct SLObjectItf_ g_eng_obj_vt;
static const struct SLEngineItf_ g_eng_vt;
static const struct SLObjectItf_ g_mix_obj_vt;
static const struct SLObjectItf_ g_pl_obj_vt;
static const struct SLPlayItf_ g_play_vt;
static const struct SLAndroidSimpleBufferQueueItf_ g_bq_vt;
static const struct SLAndroidConfigurationItf_ g_cfg_vt;

/* ---- PlayerObj helpers from sub-interface pointer ---- */
static PlayerObj *pl_from_play(SLPlayItf self) {
    return (PlayerObj *)((uint8_t *)self - offsetof(PlayerObj, play_vt));
}
static PlayerObj *pl_from_bq(SLAndroidSimpleBufferQueueItf self) {
    return (PlayerObj *)((uint8_t *)self - offsetof(PlayerObj, bq_vt));
}

/* ---- SLAndroidConfigurationItf ---- */
static SLresult cfg_SetConfiguration(SLAndroidConfigurationItf self, const SLchar *k, const void *v, SLuint32 sz) {
    (void)self; (void)k; (void)v; (void)sz;
    return SL_RESULT_SUCCESS;
}
static SLresult cfg_GetConfiguration(SLAndroidConfigurationItf self, const SLchar *k, SLuint32 *psz, void *v) {
    (void)self; (void)k; (void)v;
    if (psz) *psz = 0;
    return SL_RESULT_SUCCESS;
}
static const struct SLAndroidConfigurationItf_ g_cfg_vt = {
    cfg_SetConfiguration, cfg_GetConfiguration
};

/* ---- SLAndroidSimpleBufferQueueItf ---- */
static SLresult bq_Enqueue(SLAndroidSimpleBufferQueueItf self, const void *pBuffer, SLuint32 size) {
    PlayerObj *pl = pl_from_bq(self);
    if (!pBuffer || size == 0 || size > (1 << 20)) return SL_RESULT_PARAMETER_INVALID;
    uint8_t *heap = NULL;
    if (size > BQ_INLINE_MAX) {
        heap = (uint8_t *)malloc(size);
        if (!heap) return SL_RESULT_PARAMETER_INVALID;
        memcpy(heap, pBuffer, size);
    }
    pthread_mutex_lock(pl->mtx);
    if (pl->q_count < BQ_CAP) {
        BqBuf *slot = &pl->q[pl->q_tail];
        if (heap) {
            slot->heap_data = heap;
        } else {
            slot->heap_data = NULL;
            memcpy(slot->inline_data, pBuffer, size);
        }
        slot->size = size;
        pl->q_tail = (pl->q_tail + 1) % BQ_CAP;
        pl->q_count++;
        pthread_cond_signal(pl->cond);
    } else if (heap) {
        free(heap);
    }
    pthread_mutex_unlock(pl->mtx);
    return SL_RESULT_SUCCESS;
}
static SLresult bq_Clear(SLAndroidSimpleBufferQueueItf self) {
    PlayerObj *pl = pl_from_bq(self);
    pthread_mutex_lock(pl->mtx);
    while (pl->q_count > 0) {
        if (pl->q[pl->q_head].heap_data) {
            free(pl->q[pl->q_head].heap_data);
            pl->q[pl->q_head].heap_data = NULL;
        }
        pl->q_head = (pl->q_head + 1) % BQ_CAP;
        pl->q_count--;
    }
    pthread_mutex_unlock(pl->mtx);
    return SL_RESULT_SUCCESS;
}
static SLresult bq_GetState(SLAndroidSimpleBufferQueueItf self, SLAndroidSimpleBufferQueueState *pState) {
    PlayerObj *pl = pl_from_bq(self);
    if (!pState) return SL_RESULT_PARAMETER_INVALID;
    pthread_mutex_lock(pl->mtx);
    pState->count = (SLuint32)pl->q_count;
    pState->index = pl->played_index;
    pthread_mutex_unlock(pl->mtx);
    return SL_RESULT_SUCCESS;
}
static SLresult bq_RegisterCallback(SLAndroidSimpleBufferQueueItf self, slAndroidSimpleBufferQueueCallback cb, void *ctx) {
    PlayerObj *pl = pl_from_bq(self);
    pthread_mutex_lock(pl->mtx);
    pl->bq_cb = cb;
    pl->bq_ctx = ctx;
    pthread_mutex_unlock(pl->mtx);
    return SL_RESULT_SUCCESS;
}
static const struct SLAndroidSimpleBufferQueueItf_ g_bq_vt = {
    bq_Enqueue, bq_Clear, bq_GetState, bq_RegisterCallback
};

/* ---- SLPlayItf ---- */
static SLresult play_SetPlayState(SLPlayItf self, SLuint32 state) {
    PlayerObj *pl = pl_from_play(self);
    pthread_mutex_lock(pl->mtx);
    pl->play_state = state;
    if (state == SL_PLAYSTATE_PLAYING && !pl->thread_started) {
        pl->thread_started = 1;
        pthread_create(&pl->tid, NULL, audio_pump_thread, pl);
    }
    pthread_cond_signal(pl->cond);
    pthread_mutex_unlock(pl->mtx);
    dprintf(2, "[sles] SetPlayState(%u)\n", state);
    return SL_RESULT_SUCCESS;
}
static SLresult play_GetPlayState(SLPlayItf self, SLuint32 *pState) {
    PlayerObj *pl = pl_from_play(self);
    if (pState) *pState = pl->play_state;
    return SL_RESULT_SUCCESS;
}
static SLresult play_GetDuration(SLPlayItf self, SLmillisecond *pMsec) { (void)self; if (pMsec) *pMsec = 0xffffffffu; return SL_RESULT_SUCCESS; }
static SLresult play_GetPosition(SLPlayItf self, SLmillisecond *pMsec) {
    PlayerObj *pl = pl_from_play(self);
    if (pMsec) *pMsec = pl->pos_ms;
    return SL_RESULT_SUCCESS;
}
static SLresult play_RegisterCallback(SLPlayItf self, slPlayCallback cb, void *ctx) { (void)self; (void)cb; (void)ctx; return SL_RESULT_SUCCESS; }
static SLresult play_SetCallbackEventsMask(SLPlayItf self, SLuint32 f) { (void)self; (void)f; return SL_RESULT_SUCCESS; }
static SLresult play_GetCallbackEventsMask(SLPlayItf self, SLuint32 *f) { (void)self; if (f) *f = 0; return SL_RESULT_SUCCESS; }
static SLresult play_SetMarkerPosition(SLPlayItf self, SLmillisecond m) { (void)self; (void)m; return SL_RESULT_SUCCESS; }
static SLresult play_ClearMarkerPosition(SLPlayItf self) { (void)self; return SL_RESULT_SUCCESS; }
static SLresult play_GetMarkerPosition(SLPlayItf self, SLmillisecond *m) { (void)self; if (m) *m = 0; return SL_RESULT_SUCCESS; }
static SLresult play_SetPositionUpdatePeriod(SLPlayItf self, SLmillisecond m) { (void)self; (void)m; return SL_RESULT_SUCCESS; }
static SLresult play_GetPositionUpdatePeriod(SLPlayItf self, SLmillisecond *m) { (void)self; if (m) *m = 1000; return SL_RESULT_SUCCESS; }

static const struct SLPlayItf_ g_play_vt = {
    play_SetPlayState, play_GetPlayState, play_GetDuration, play_GetPosition,
    play_RegisterCallback, play_SetCallbackEventsMask, play_GetCallbackEventsMask,
    play_SetMarkerPosition, play_ClearMarkerPosition, play_GetMarkerPosition,
    play_SetPositionUpdatePeriod, play_GetPositionUpdatePeriod
};

/* ---- SLVolumeItf (stub) ---- */
static SLresult vol_SetLevel(void *s, SLint16 lv) { (void)s; (void)lv; return SL_RESULT_SUCCESS; }
static SLresult vol_GetLevel(void *s, SLint16 *lv) { (void)s; if (lv) *lv = 0; return SL_RESULT_SUCCESS; }
static SLresult vol_GetMax(void *s, SLint16 *lv) { (void)s; if (lv) *lv = 0; return SL_RESULT_SUCCESS; }
static SLresult vol_SetMute(void *s, SLboolean m) { (void)s; (void)m; return SL_RESULT_SUCCESS; }
static SLresult vol_GetMute(void *s, SLboolean *m) { (void)s; if (m) *m = 0; return SL_RESULT_SUCCESS; }
static SLresult vol_EnStereo(void *s, SLboolean e) { (void)s; (void)e; return SL_RESULT_SUCCESS; }
static SLresult vol_IsStereo(void *s, SLboolean *e) { (void)s; if (e) *e = 0; return SL_RESULT_SUCCESS; }
static SLresult vol_SetStereo(void *s, SLint16 p) { (void)s; (void)p; return SL_RESULT_SUCCESS; }
static SLresult vol_GetStereo(void *s, SLint16 *p) { (void)s; if (p) *p = 0; return SL_RESULT_SUCCESS; }
struct SLVolumeItf_ {
    SLresult (*SetVolumeLevel)(void *, SLint16);
    SLresult (*GetVolumeLevel)(void *, SLint16 *);
    SLresult (*GetMaxVolumeLevel)(void *, SLint16 *);
    SLresult (*SetMute)(void *, SLboolean);
    SLresult (*GetMute)(void *, SLboolean *);
    SLresult (*EnableStereoPosition)(void *, SLboolean);
    SLresult (*IsEnabledStereoPosition)(void *, SLboolean *);
    SLresult (*SetStereoPosition)(void *, SLint16);
    SLresult (*GetStereoPosition)(void *, SLint16 *);
};
static const struct SLVolumeItf_ g_vol_vt = {
    vol_SetLevel, vol_GetLevel, vol_GetMax, vol_SetMute, vol_GetMute,
    vol_EnStereo, vol_IsStereo, vol_SetStereo, vol_GetStereo
};
static const struct SLVolumeItf_ * const g_vol_iface_ptr = &g_vol_vt;

/* ---- Player SLObjectItf ---- */
static SLresult pl_Realize(SLObjectItf self, SLboolean async) { (void)async; ((PlayerObj *)self)->obj_state = SL_OBJECT_STATE_REALIZED; return SL_RESULT_SUCCESS; }
static SLresult pl_Resume(SLObjectItf self, SLboolean async) { (void)self; (void)async; return SL_RESULT_SUCCESS; }
static SLresult pl_GetState(SLObjectItf self, SLuint32 *pState) { if (pState) *pState = ((PlayerObj *)self)->obj_state; return SL_RESULT_SUCCESS; }
static SLresult pl_GetInterface(SLObjectItf self, const SLInterfaceID iid, void *pIface) {
    PlayerObj *pl = (PlayerObj *)self;
    if (!iid || !pIface) return SL_RESULT_PARAMETER_INVALID;
    if (iid->id == IID_PLAY_DATA.id) { *(SLPlayItf *)pIface = (SLPlayItf)&pl->play_vt; return SL_RESULT_SUCCESS; }
    if (iid->id == IID_BQ_DATA.id)   { *(SLAndroidSimpleBufferQueueItf *)pIface = (SLAndroidSimpleBufferQueueItf)&pl->bq_vt; return SL_RESULT_SUCCESS; }
    if (iid->id == IID_CFG_DATA.id)  { *(SLAndroidConfigurationItf *)pIface = (SLAndroidConfigurationItf)&pl->cfg_vt; return SL_RESULT_SUCCESS; }
    if (iid->id == IID_VOL_DATA.id)  { *(const struct SLVolumeItf_ * const **)pIface = &g_vol_iface_ptr; return SL_RESULT_SUCCESS; }
    if (iid->id == IID_OBJ_DATA.id)  { *(SLObjectItf *)pIface = self; return SL_RESULT_SUCCESS; }
    return SL_RESULT_FEATURE_UNSUPPORTED;
}
static SLresult obj_RegCb(SLObjectItf s, slObjectCallback c, void *ctx) { (void)s; (void)c; (void)ctx; return SL_RESULT_SUCCESS; }
static void obj_Abort(SLObjectItf s) { (void)s; }
static SLresult obj_SetPrio(SLObjectItf s, SLint32 p, SLboolean pr) { (void)s; (void)p; (void)pr; return SL_RESULT_SUCCESS; }
static SLresult obj_GetPrio(SLObjectItf s, SLint32 *p, SLboolean *pr) { (void)s; if (p) *p = 0; if (pr) *pr = 0; return SL_RESULT_SUCCESS; }
static SLresult obj_SetLoss(SLObjectItf s, SLint16 n, SLInterfaceID *ids, SLboolean e) { (void)s; (void)n; (void)ids; (void)e; return SL_RESULT_SUCCESS; }
static void pl_Destroy(SLObjectItf self) {
    PlayerObj *pl = (PlayerObj *)self;
    pthread_mutex_lock(pl->mtx);
    pl->alive = 0;
    pl->play_state = SL_PLAYSTATE_STOPPED;
    pthread_cond_signal(pl->cond);
    pthread_mutex_unlock(pl->mtx);
}
static const struct SLObjectItf_ g_pl_obj_vt = {
    pl_Realize, pl_Resume, pl_GetState, pl_GetInterface,
    obj_RegCb, obj_Abort, pl_Destroy, obj_SetPrio, obj_GetPrio, obj_SetLoss
};

/* ---- OutputMix SLObjectItf ---- */
static SLresult mix_Realize(SLObjectItf s, SLboolean a) { (void)a; ((MixObj *)s)->obj_state = SL_OBJECT_STATE_REALIZED; return SL_RESULT_SUCCESS; }
static SLresult mix_GetState(SLObjectItf s, SLuint32 *p) { if (p) *p = ((MixObj *)s)->obj_state; return SL_RESULT_SUCCESS; }
static SLresult mix_GetInterface(SLObjectItf s, const SLInterfaceID iid, void *p) { (void)s; (void)iid; (void)p; return SL_RESULT_FEATURE_UNSUPPORTED; }
static void mix_Destroy(SLObjectItf s) { free((void *)s); }
static const struct SLObjectItf_ g_mix_obj_vt = {
    mix_Realize, pl_Resume, mix_GetState, mix_GetInterface,
    obj_RegCb, obj_Abort, mix_Destroy, obj_SetPrio, obj_GetPrio, obj_SetLoss
};

/* ---- Engine SLEngineItf ---- */
static SLresult eng_CreateAudioPlayer(SLEngineItf self, SLObjectItf *pPlayer, SLDataSource *pSrc, SLDataSink *pSnk, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req) {
    (void)self; (void)pSnk; (void)n; (void)ids; (void)req;
    if (!pPlayer) return SL_RESULT_PARAMETER_INVALID;
    PlayerObj *pl = (PlayerObj *)malloc(sizeof(PlayerObj));
    if (!pl) return SL_RESULT_PARAMETER_INVALID;
    memset(pl, 0, sizeof(*pl));
    pl->obj_vt = &g_pl_obj_vt;
    pl->play_vt = &g_play_vt;
    pl->bq_vt = &g_bq_vt;
    pl->cfg_vt = &g_cfg_vt;
    pl->obj_state = SL_OBJECT_STATE_UNREALIZED;
    pl->play_state = SL_PLAYSTATE_STOPPED;
    pl->sample_rate = 48000;
    pl->channels = 2;
    pl->bits = 16;
    pl->alive = 1;
    pl->vsock_fd = -1;
    if (pSrc && pSrc->pFormat) {
        SLDataFormat_PCM *fmt = (SLDataFormat_PCM *)pSrc->pFormat;
        dprintf(2, "[sles] fmt type=%u ch=%u rate_mHz=%u bits=%u\n",
                fmt->formatType, fmt->numChannels, fmt->samplesPerSec, fmt->bitsPerSample);
        if (fmt->formatType == SL_DATAFORMAT_PCM || fmt->formatType == 4u) {
            if (fmt->samplesPerSec >= 8000000) pl->sample_rate = fmt->samplesPerSec / 1000u;
            else if (fmt->samplesPerSec >= 8000) pl->sample_rate = fmt->samplesPerSec;
            if (fmt->numChannels >= 1 && fmt->numChannels <= 2) pl->channels = (uint16_t)fmt->numChannels;
            if (fmt->bitsPerSample == 8 || fmt->bitsPerSample == 16 || fmt->bitsPerSample == 32) pl->bits = (uint16_t)fmt->bitsPerSample;
        }
    }
    pthread_mutex_init(pl->mtx, NULL);
    pthread_cond_init(pl->cond, NULL);
    *pPlayer = (SLObjectItf)&pl->obj_vt;
    dprintf(2, "[sles] CreateAudioPlayer rate=%u ch=%u bits=%u\n", pl->sample_rate, pl->channels, pl->bits);
    return SL_RESULT_SUCCESS;
}

static SLresult eng_CreateOutputMix(SLEngineItf self, SLObjectItf *pMix, SLuint32 n, const SLInterfaceID *ids, const SLboolean *req) {
    (void)self; (void)n; (void)ids; (void)req;
    if (!pMix) return SL_RESULT_PARAMETER_INVALID;
    MixObj *m = (MixObj *)malloc(sizeof(MixObj));
    if (!m) return SL_RESULT_PARAMETER_INVALID;
    m->obj_vt = &g_mix_obj_vt;
    m->obj_state = SL_OBJECT_STATE_UNREALIZED;
    *pMix = (SLObjectItf)&m->obj_vt;
    return SL_RESULT_SUCCESS;
}

static SLresult eng_Unsupported(void) { return SL_RESULT_FEATURE_UNSUPPORTED; }

static const struct SLEngineItf_ g_eng_vt = {
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    eng_CreateAudioPlayer,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    eng_CreateOutputMix,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported,
    (void *)eng_Unsupported
};

/* ---- Engine SLObjectItf ---- */
static SLresult eng_Realize(SLObjectItf s, SLboolean a) { (void)a; ((EngineObj *)s)->obj_state = SL_OBJECT_STATE_REALIZED; return SL_RESULT_SUCCESS; }
static SLresult eng_GetState(SLObjectItf s, SLuint32 *p) { if (p) *p = ((EngineObj *)s)->obj_state; return SL_RESULT_SUCCESS; }
static SLresult eng_GetInterface(SLObjectItf s, const SLInterfaceID iid, void *p) {
    EngineObj *e = (EngineObj *)s;
    if (!iid || !p) return SL_RESULT_PARAMETER_INVALID;
    if (iid->id == IID_ENG_DATA.id) { *(SLEngineItf *)p = (SLEngineItf)&e->eng_vt; return SL_RESULT_SUCCESS; }
    if (iid->id == IID_OBJ_DATA.id) { *(SLObjectItf *)p = s; return SL_RESULT_SUCCESS; }
    return SL_RESULT_FEATURE_UNSUPPORTED;
}
static void eng_Destroy(SLObjectItf s) { free((void *)s); }
static const struct SLObjectItf_ g_eng_obj_vt = {
    eng_Realize, pl_Resume, eng_GetState, eng_GetInterface,
    obj_RegCb, obj_Abort, eng_Destroy, obj_SetPrio, obj_GetPrio, obj_SetLoss
};

SLresult slCreateEngine(SLObjectItf *pEngine, SLuint32 numOptions, const void *pEngineOptions,
                        SLuint32 numInterfaces, const SLInterfaceID *pInterfaceIds, const SLboolean *pInterfaceRequired) {
    (void)numOptions; (void)pEngineOptions; (void)numInterfaces; (void)pInterfaceIds; (void)pInterfaceRequired;
    if (!pEngine) return SL_RESULT_PARAMETER_INVALID;
    EngineObj *e = (EngineObj *)malloc(sizeof(EngineObj));
    if (!e) return SL_RESULT_PARAMETER_INVALID;
    e->obj_vt = &g_eng_obj_vt;
    e->eng_vt = &g_eng_vt;
    e->obj_state = SL_OBJECT_STATE_UNREALIZED;
    *pEngine = (SLObjectItf)&e->obj_vt;
    dprintf(2, "[sles] slCreateEngine -> %p\n", e);
    return SL_RESULT_SUCCESS;
}

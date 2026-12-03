/*
 * carplay_mirror.c - Universal Wireless CarPlay Virtual Cockpit Mirror hook for MHI2.
 *
 * Designed for wireless CarPlay dongles (such as SmartBox / generic adapters)
 * that choke on CarPlay altScreen/viewAreas in /info or only send stream 110.
 *
 * Leaves CarPlay /info and libairplay.so 100% stock (no ARM trampolines, no
 * firmware-specific offsets). Intercepts libnvss_video.so's NvSSVideoDecode
 * and NvSSVideoClose via LD_PRELOAD + dlsym(RTLD_NEXT, ...), forwards every
 * Annex-B H.264 frame non-blockingly to 127.0.0.1:19820 for mib-cluster-map's
 * stream-player, and drives /tmp/mibr-carplay111.state for carplay_cluster.sh.
 *
 * License: GPL-3.0-or-later.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

/*
 * CARPLAY_MIRROR_HYBRID: linked into libcarplay_hybrid.so beside harman-f's
 * cluster-stream hook. That hook owns port 19820 and mibr-carplay111.state
 * (the iPhone's own cockpit map, which a wired iPhone opens), and its launcher
 * starts carplay_cluster.sh. The mirror then only serves the main screen on
 * its own port and state file; cluster_screen.sh shows it when no cockpit
 * stream comes, which is the case behind a wireless dongle.
 */
#ifdef CARPLAY_MIRROR_HYBRID
#define MIRROR_PORT       19823
#define MIRROR_STATE_PATH "/tmp/mibr-carplay110.state"
#else
#define MIRROR_PORT       19820
#define MIRROR_STATE_PATH "/tmp/mibr-carplay111.state"
#endif
#define MIRROR_LOG_PATH   "/tmp/carplay_mirror.log"
#define CLUSTER_SCRIPT    "/mnt/app/eso/lib/gal_dualscreen/carplay_cluster.sh"

#define MAX_FRAME_BYTES   (512 * 1024)
#define MAX_PARAM_BYTES   4096
#define RING_SLOTS        8
/*
 * Every frame since the last keyframe. The player connects after the stream
 * has started (cluster_screen.sh starts it once the state file says
 * streaming), and CarPlay sends a keyframe only now and then: on the RS3 a
 * wired iPhone sent none in 6 s and a dongle took 19 s (logs 03-3), so the
 * cockpit stayed on the car's map. Sending this first lets the player draw
 * the current picture at once. Past GOP_MAX_BYTES it is dropped until the
 * next keyframe, and a late player waits as before.
 */
#define GOP_MAX_BYTES     (3 * 1024 * 1024)

struct NvssInput {
    void* data;
    uint32_t length;
    uint64_t timestamp;
    uint8_t flag;
    uint8_t pad[7];
};

typedef int (*nvss_decode_fn)(void*, const struct NvssInput*, int);
typedef int (*nvss_close_fn)(void*);

static nvss_decode_fn real_nvss_decode = NULL;
static nvss_close_fn  real_nvss_close  = NULL;

struct FrameSlot {
    uint8_t* buf;
    size_t   len;
    int      is_idr;
};

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  g_cond = PTHREAD_COND_INITIALIZER;
static struct FrameSlot g_ring[RING_SLOTS];
static int g_head = 0;
static int g_tail = 0;
static int g_count = 0;

static uint8_t g_sps[MAX_PARAM_BYTES];
static size_t  g_sps_len = 0;
static uint8_t g_pps[MAX_PARAM_BYTES];
static size_t  g_pps_len = 0;

static uint8_t* g_gop = NULL;
static size_t   g_gop_len = 0;
static int      g_gop_valid = 0;

static volatile int g_streaming = 0;
static volatile int g_started = 0;
static uint64_t g_frame_count = 0;

static void mirror_log(const char* msg) {
    FILE* f = fopen(MIRROR_LOG_PATH, "a");
    if (!f) return;
    fprintf(f, "[carplay_mirror] %s\n", msg);
    fclose(f);
}

static void write_state(const char* st) {
    /* Write directly without rename(): QNX /tmp (/dev/shmem) does not support rename() */
    int fd = open(MIRROR_STATE_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) {
        char msg[128];
        snprintf(msg, sizeof(msg), "write_state(%s) open failed errno=%d", st, errno);
        mirror_log(msg);
        return;
    }
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%s\n", st);
    if (n > 0) {
        (void)write(fd, buf, (size_t)n);
    }
    close(fd);
}

/* Scan Annex-B buffer for SPS (7), PPS (8) and IDR (5). */
static int scan_annexb(const uint8_t* data, size_t len) {
    int has_idr = 0;
    size_t i = 0;
    while (i + 4 < len) {
        size_t sc = 0;
        if (data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1) {
            sc = 3;
        } else if (data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 0 && data[i + 3] == 1) {
            sc = 4;
        } else {
            i++;
            continue;
        }
        size_t nal_start = i + sc;
        if (nal_start >= len) break;
        uint8_t nal_type = data[nal_start] & 0x1F;
        size_t next = nal_start + 1;
        while (next + 3 < len) {
            if (data[next] == 0 && data[next + 1] == 0 &&
                (data[next + 2] == 1 || (data[next + 2] == 0 && data[next + 3] == 1))) {
                break;
            }
            next++;
        }
        if (next + 3 >= len) next = len;
        size_t full_len = next - i;
        if (nal_type == 7 && full_len <= MAX_PARAM_BYTES) {
            memcpy(g_sps, data + i, full_len);
            g_sps_len = full_len;
        } else if (nal_type == 8 && full_len <= MAX_PARAM_BYTES) {
            memcpy(g_pps, data + i, full_len);
            g_pps_len = full_len;
        } else if (nal_type == 5) {
            has_idr = 1;
        }
        i = next;
    }
    return has_idr;
}

static int send_all(int fd, const uint8_t* buf, size_t len) {
    size_t off = 0;
    while (off < len) {
        ssize_t n = send(fd, buf + off, len - off, 0);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) continue;
            return -1;
        }
        off += (size_t)n;
    }
    return 0;
}

static void* tcp_server_thread(void* arg) {
    (void)arg;
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) {
        mirror_log("socket() failed");
        return NULL;
    }
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(MIRROR_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(srv, (struct sockaddr*)&addr, sizeof(addr)) < 0 || listen(srv, 2) < 0) {
        mirror_log("bind/listen on the mirror port failed");
        close(srv);
        return NULL;
    }
    {
        char msg[64];
        snprintf(msg, sizeof(msg), "listening on 127.0.0.1:%d", MIRROR_PORT);
        mirror_log(msg);
    }

    uint8_t* local_buf = (uint8_t*)malloc(MAX_FRAME_BYTES);
    uint8_t* gop_copy = (uint8_t*)malloc(GOP_MAX_BYTES);
    if (!local_buf) {
        free(gop_copy);
        close(srv);
        return NULL;
    }

    for (;;) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) {
            if (errno == EINTR) continue;
            usleep(100000);
            continue;
        }
        setsockopt(cli, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
        struct timeval tv;
        tv.tv_sec = 2;
        tv.tv_usec = 0;
        setsockopt(cli, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        mirror_log("stream-player connected");

        /* Start this player at the last keyframe: parameter sets, then every
         * frame since. Frames queued before now are in that copy already. */
        int sent_params = 0;
        size_t gop_n = 0, sps0 = 0, pps0 = 0;
        uint8_t sps0_copy[MAX_PARAM_BYTES];
        uint8_t pps0_copy[MAX_PARAM_BYTES];
        pthread_mutex_lock(&g_lock);
        if (gop_copy && g_gop_valid && g_gop_len > 0 && g_sps_len > 0 && g_pps_len > 0) {
            gop_n = g_gop_len;
            memcpy(gop_copy, g_gop, gop_n);
            sps0 = g_sps_len;
            pps0 = g_pps_len;
            memcpy(sps0_copy, g_sps, sps0);
            memcpy(pps0_copy, g_pps, pps0);
            g_head = g_tail;
            g_count = 0;
        }
        pthread_mutex_unlock(&g_lock);
        if (gop_n > 0) {
            if (send_all(cli, sps0_copy, sps0) < 0 || send_all(cli, pps0_copy, pps0) < 0 ||
                send_all(cli, gop_copy, gop_n) < 0) {
                close(cli);
                mirror_log("stream-player disconnected");
                continue;
            }
            sent_params = 1;
            char msg[96];
            snprintf(msg, sizeof(msg), "sent the picture since the last keyframe (%u KB)", (unsigned)(gop_n / 1024));
            mirror_log(msg);
        }
        for (;;) {
            size_t flen = 0;
            uint8_t sps_copy[MAX_PARAM_BYTES];
            uint8_t pps_copy[MAX_PARAM_BYTES];
            size_t sps_n = 0, pps_n = 0;

            pthread_mutex_lock(&g_lock);
            while (g_count == 0) {
                pthread_cond_wait(&g_cond, &g_lock);
            }
            struct FrameSlot* slot = &g_ring[g_head];
            flen = slot->len;
            if (flen > 0 && flen <= MAX_FRAME_BYTES && slot->buf) {
                memcpy(local_buf, slot->buf, flen);
            } else {
                flen = 0;
            }
            g_head = (g_head + 1) % RING_SLOTS;
            g_count--;
            if (!sent_params && g_sps_len > 0 && g_pps_len > 0) {
                sps_n = g_sps_len;
                pps_n = g_pps_len;
                memcpy(sps_copy, g_sps, sps_n);
                memcpy(pps_copy, g_pps, pps_n);
            }
            pthread_mutex_unlock(&g_lock);

            if (!sent_params && sps_n > 0 && pps_n > 0) {
                if (send_all(cli, sps_copy, sps_n) < 0 || send_all(cli, pps_copy, pps_n) < 0) {
                    break;
                }
                sent_params = 1;
            }
            if (flen > 0) {
                if (send_all(cli, local_buf, flen) < 0) {
                    break;
                }
            }
        }
        close(cli);
        mirror_log("stream-player disconnected");
    }
    free(local_buf);
    free(gop_copy);
    close(srv);
    return NULL;
}

#ifndef CARPLAY_MIRROR_HYBRID
static void launch_supervisor(void) {
    pid_t owner = getpid();
    pid_t pid = fork();
    if (pid == 0) {
        unsetenv("LD_PRELOAD");
        char pid_str[32];
        snprintf(pid_str, sizeof(pid_str), "%d", (int)owner);
        int fd = open("/tmp/carplay_cluster.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0) {
            dup2(fd, 1);
            dup2(fd, 2);
            close(fd);
        }
        execl("/bin/ksh", "ksh", CLUSTER_SCRIPT, pid_str, (char*)NULL);
        execl("/bin/sh", "sh", CLUSTER_SCRIPT, pid_str, (char*)NULL);
        _exit(127);
    }
}
#endif

__attribute__((constructor))
static void carplay_mirror_init(void) {
    if (g_started) return;
    g_started = 1;

    /* Only activate inside dio_manager, never in child processes */
    char path[128];
    FILE* f = fopen("/proc/self/exefile", "r");
    if (f) {
        if (fgets(path, sizeof(path), f)) {
            if (!strstr(path, "dio_manager")) {
                fclose(f);
                return;
            }
        }
        fclose(f);
    }

    signal(SIGPIPE, SIG_IGN);
    write_state("idle");
#ifdef CARPLAY_MIRROR_HYBRID
    mirror_log("initialized in dio_manager (hybrid: main-screen mirror beside the cockpit-map hook)");
#else
    mirror_log("initialized in dio_manager (stock /info, stream 110 NvSS mirror)");
#endif

    for (int i = 0; i < RING_SLOTS; i++) {
        g_ring[i].buf = (uint8_t*)malloc(MAX_FRAME_BYTES);
        g_ring[i].len = 0;
        g_ring[i].is_idr = 0;
    }
    g_gop = (uint8_t*)malloc(GOP_MAX_BYTES);

    pthread_t th;
    if (pthread_create(&th, NULL, tcp_server_thread, NULL) == 0) {
        pthread_detach(th);
    }
#ifndef CARPLAY_MIRROR_HYBRID
    launch_supervisor();
#endif
}

int NvSSVideoDecode(void* handle, const struct NvssInput* input, int flags) {
    if (!real_nvss_decode) {
        real_nvss_decode = (nvss_decode_fn)dlsym(RTLD_NEXT, "NvSSVideoDecode");
        if (!real_nvss_decode) return -1;
    }

    /* Decode on center screen first so center MMI has zero extra latency */
    int rc = real_nvss_decode(handle, input, flags);

    if (input && input->data && input->length > 4 && input->length <= MAX_FRAME_BYTES) {
        const uint8_t* bytes = (const uint8_t*)input->data;
        size_t len = (size_t)input->length;

        pthread_mutex_lock(&g_lock);
        int is_idr = scan_annexb(bytes, len);
        if (g_count == RING_SLOTS) {
            /* Drop oldest frame if player is behind; never block dio_manager */
            g_head = (g_head + 1) % RING_SLOTS;
            g_count--;
        }
        struct FrameSlot* slot = &g_ring[g_tail];
        if (slot->buf) {
            memcpy(slot->buf, bytes, len);
            slot->len = len;
            slot->is_idr = is_idr;
            g_tail = (g_tail + 1) % RING_SLOTS;
            g_count++;
            pthread_cond_signal(&g_cond);
        }
        if (is_idr) {
            g_gop_len = 0;
            g_gop_valid = g_gop != NULL;
        }
        if (g_gop_valid) {
            if (g_gop_len + len <= GOP_MAX_BYTES) {
                memcpy(g_gop + g_gop_len, bytes, len);
                g_gop_len += len;
            } else {
                g_gop_valid = 0;
                g_gop_len = 0;
            }
        }
        g_frame_count++;
        int first = !g_streaming;
        if (first) g_streaming = 1;
        pthread_mutex_unlock(&g_lock);

        if (first) {
            write_state("streaming");
            mirror_log("first H.264 frame captured -> state=streaming");
        }
    }
    return rc;
}

int NvSSVideoClose(void* handle) {
    if (!real_nvss_close) {
        real_nvss_close = (nvss_close_fn)dlsym(RTLD_NEXT, "NvSSVideoClose");
        if (!real_nvss_close) return 0;
    }
    pthread_mutex_lock(&g_lock);
    g_gop_valid = 0;
    g_gop_len = 0;
    pthread_mutex_unlock(&g_lock);
    if (g_streaming) {
        g_streaming = 0;
        write_state("idle");
        mirror_log("NvSSVideoClose -> state=idle");
    }
    return real_nvss_close(handle);
}

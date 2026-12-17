#include "w64.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#import <AVFoundation/AVFoundation.h>
#include <os/proc.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

extern int w64_gles, w64_glcheck, w64_trace;
static char g_boot_log[1200];
static char g_run_log[1200];
static pthread_mutex_t g_boot_mu = PTHREAD_MUTEX_INITIALIZER;

#define MAX_TRACKED_THREADS 32
typedef struct {
    uint64_t tid;
    char op[128];
    uint64_t since_ms;
} mew_thread_state_t;

static mew_thread_state_t g_tstates[MAX_TRACKED_THREADS];
static pthread_mutex_t g_ts_mu = PTHREAD_MUTEX_INITIALIZER;

static uint64_t now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ull + (uint64_t)(ts.tv_nsec / 1000000L);
}

extern int g_mew_ctx_count;
void mew_boot_log(const char *fmt, ...);
void mew_set_thread_op(const char *op)
{
    if (g_mew_ctx_count >= 2) {
        static int post_cnt = 0;
        if (post_cnt < 50) {
            post_cnt++;
            mew_boot_log("[post-ctx2 #%d] %s", post_cnt, op ? op : "(null)");
        }
    }
    uint64_t tid = (uint64_t)(uintptr_t)pthread_self();
    uint64_t t = now_ms();
    pthread_mutex_lock(&g_ts_mu);
    int slot = -1;
    for (int i = 0; i < MAX_TRACKED_THREADS; i++) {
        if (g_tstates[i].tid == tid) { slot = i; break; }
        if (slot < 0 && g_tstates[i].tid == 0) slot = i;
    }
    if (slot >= 0) {
        g_tstates[slot].tid = tid;
        snprintf(g_tstates[slot].op, sizeof g_tstates[slot].op, "%s", op ? op : "(null)");
        g_tstates[slot].since_ms = t;
    }
    pthread_mutex_unlock(&g_ts_mu);
}

void mew_boot_log(const char *fmt, ...)
{
    if (!g_boot_log[0]) return;
    pthread_mutex_lock(&g_boot_mu);
    FILE *f = fopen(g_boot_log, "a");
    if (f) {
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        fprintf(f, "[%lld.%03ld] ", (long long)ts.tv_sec, ts.tv_nsec / 1000000L);
        va_list ap;
        va_start(ap, fmt);
        vfprintf(f, fmt, ap);
        va_end(ap);
        fputc('\n', f);
        fflush(f);
        fclose(f);
    }
    pthread_mutex_unlock(&g_boot_mu);
}

static void dump_thread_states(void)
{
    uint64_t t = now_ms();
    pthread_mutex_lock(&g_ts_mu);
    mew_boot_log("=== WATCHDOG THREAD SNAPSHOT ===");
    for (int i = 0; i < MAX_TRACKED_THREADS; i++) {
        if (g_tstates[i].tid != 0) {
            mew_boot_log("  thread[%d] pthread=%#llx | in '%s' for %llu ms",
                i, (unsigned long long)g_tstates[i].tid, g_tstates[i].op,
                (unsigned long long)(t - g_tstates[i].since_ms));
        }
    }
    pthread_mutex_unlock(&g_ts_mu);
}

static void crash_handler(int sig)
{
    mew_boot_log("[CRASH] Caught signal %d (%s)", sig, strsignal(sig));
    dump_thread_states();
    _exit(128 + sig);
}

__attribute__((constructor))
static void mew_early_init(void)
{
    const char *home = getenv("HOME");
    char docs[1024];
    snprintf(docs, sizeof docs, "%s/Documents", home ? home : "/tmp");
    mkdir(docs, 0755);

    snprintf(g_boot_log, sizeof g_boot_log, "%s/mewgenics_boot.log", docs);
    snprintf(g_run_log, sizeof g_run_log, "%s/full_system.log", docs);
    unlink(g_boot_log);
    unlink(g_run_log);

    setenv("W64_LOGFILE", g_run_log, 1);
    freopen(g_run_log, "a", stderr);
    setvbuf(stderr, NULL, _IONBF, 0);

    signal(SIGSEGV, crash_handler);
    signal(SIGBUS, crash_handler);
    signal(SIGABRT, crash_handler);
    signal(SIGILL, crash_handler);

    mew_boot_log("[boot] constructor initialized | full unbuffered logging enabled");
}

void w64_shutdown(int code)
{
    mew_boot_log("[ios] shutdown exit=%d", code);
    w64_log("[ios] exit %d", code);
    _exit(code);
}

static char g_exe[1100];
static int g_rc;
static atomic_int g_game_done = 0;

static void *game_thread(void *arg)
{
    (void)arg;
    mew_set_thread_op("w64_load");
    if (w64_load(g_exe)) {
        mew_boot_log("[game_thread] ERROR: w64_load failed!");
        g_rc = 2;
        atomic_store(&g_game_done, 1);
        return NULL;
    }
    mew_set_thread_op("w64_run_entry");
    g_rc = w64_run_entry();
    mew_boot_log("[game_thread] w64_run_entry returned %d", g_rc);
    atomic_store(&g_game_done, 1);
    return NULL;
}

static int file_exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static void mew_activate_audio_session(void)
{
    AVAudioSession *s = [AVAudioSession sharedInstance];
    NSError *err = nil;
    [s setCategory:AVAudioSessionCategoryPlayback error:&err];
    [s setActive:YES error:&err];
}

int SDL_main(int argc, char *argv[])
{
    (void)argc; (void)argv;
    mew_boot_log("[SDL_main] entered");
    mew_activate_audio_session();

    size_t avail_mem = os_proc_available_memory();
    unsigned long long avail_mb = (unsigned long long)(avail_mem >> 20);
    int is_lowmem = (avail_mem == 0 || avail_mb < 5120);
    const char *tex_scale = is_lowmem ? "0.25" : (avail_mb >= 7168 ? "1.0" : "0.5");
    setenv("W64_LOWMEM", is_lowmem ? "1" : "0", 1);
    mew_boot_log("[ios] available Jetsam memory: %llu MB -> W64_LOWMEM=%d (texture_scale_big=%s)",
                 avail_mb, is_lowmem, tex_scale);
    {
        CGSize sz = [UIScreen mainScreen].bounds.size;
        int rw = (int)(sz.width > sz.height ? sz.width : sz.height);
        int rh = (int)(sz.width > sz.height ? sz.height : sz.width);
        if (rw < 320 || rh < 240) { rw = 1180; rh = 820; }
        char rbuf[64];
        snprintf(rbuf, sizeof rbuf, "%dx%d", rw, rh);
        setenv("W64_RENDER_SIZE", rbuf, 1);
        mew_boot_log("[ios] dynamic 1x render size: %s", rbuf);
    }
    setenv("W64_FULLSCREEN", "1", 1);
    setenv("W64_TOUCH", "1", 1);
    setenv("W64_TRACE", "0", 1);

    SDL_SetHint(SDL_HINT_OPENGL_ES_DRIVER, "1");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");

    const char *home = getenv("HOME");
    char docs[1024];
    snprintf(docs, sizeof docs, "%s/Documents", home ? home : "/tmp");
    mkdir(docs, 0755);

    snprintf(w64_userdir, sizeof w64_userdir, "%s/save_data", docs);
    mkdir(w64_userdir, 0755);
    {
        char sdir[1200], spath[1300];
        snprintf(sdir, sizeof sdir, "%s/pref/Glaiel Games/Mewgenics/76561197960265729", w64_userdir);
        [[NSFileManager defaultManager] createDirectoryAtPath:[NSString stringWithUTF8String:sdir]
                                  withIntermediateDirectories:YES
                                                   attributes:nil
                                                        error:nil];
        snprintf(spath, sizeof spath, "%s/settings.txt", sdir);
        FILE *sf = fopen(spath, "w");
        if (sf) {
            fprintf(sf, "texture_scale_big %s\ncurve_resolution 2.5\nsoundeffect_cache_size_mb %d\nantialias 0\n",
                    tex_scale, is_lowmem ? 32 : 64);
            fclose(sf);
            mew_boot_log("[ios] wrote settings.txt (texture_scale_big %s, lowmem=%d)", tex_scale, is_lowmem);
        }
    }

    char cand[1200];
    const char *subdirs[] = { "/game_files", "/game", "", NULL };
    int found = 0;
    for (int i = 0; subdirs[i]; i++) {
        snprintf(cand, sizeof cand, "%s%s/Mewgenics.exe", docs, subdirs[i]);
        if (file_exists(cand)) {
            snprintf(w64_gamedir, sizeof w64_gamedir, "%s%s", docs, subdirs[i]);
            found = 1;
            break;
        }
    }
    if (!found) {
        const char *base = SDL_GetBasePath();
        snprintf(w64_gamedir, sizeof w64_gamedir, "%s", base ? base : docs);
    }

    w64_gles = 1;
    w64_glcheck = 1;
    w64_trace = 0;
    if (chdir(w64_gamedir)) {}
    snprintf(g_exe, sizeof g_exe, "%s/Mewgenics.exe", w64_gamedir);
    w64_log("[ios] startup ok | game=%s | user=%s", w64_gamedir, w64_userdir);

    if (!file_exists(g_exe)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
            "Mewgenics Data Missing",
            "Copy Mewgenics.exe and resources.gpak into On My iPad -> Mewgenics in the Files app, then restart.",
            NULL);
        return 1;
    }

    pthread_attr_t at;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 256u << 20);
    pthread_t th;
    if (pthread_create(&th, &at, game_thread, NULL)) {
        return 1;
    }

    uint64_t last_snap = now_ms();
    while (!atomic_load(&g_game_done)) {
        @autoreleasepool {
            [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
        }
        uint64_t t = now_ms();
        if (t - last_snap >= 2000) {
            last_snap = t;
            dump_thread_states();
        }
    }
    pthread_join(th, NULL);
    w64_shutdown(g_rc);
    return g_rc;
}

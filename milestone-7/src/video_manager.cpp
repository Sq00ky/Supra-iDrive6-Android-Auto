// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "video_manager.hpp"
#include "log_privacy.hpp"
#include "nbt_env.hpp"
#include "car_config.hpp"
#include "lm_geometry.hpp"
#include "lm_client.hpp"
#include "favourite_strip.hpp"
#include "favourite_composition.hpp"
#include "usb_offer.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <dlfcn.h>
#include <dirent.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>
#include <sys/time.h>
#include <time.h>

// Experiment overrides (defaults keep the proven 1280x480 behaviour):
//   NBT_VID_SRC_H = height declared to mdev (default: the video canvas height, 720 at 720p; PR #66)
//   NBT_VID_DST_H = MM-Renderer destination height (default derived from the canvas and panel aspect ratios)
// At 720p on 1280x480, the default 720 destination height shows the top 480 rows at 1:1; forcing 480 squashes the
// canvas. These manual overrides still allow older calibrations. The decoder rate is NBT_VID_FPS (default 60).
// Seconds since the head unit booted (QNX CLOCK_MONOTONIC; the same clock as the log's [ t ] stamps).
static double uptimeS() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int vidEnvInt(const char* name, int def) {
    const char* e = getenv(name);
    return (e && *e) ? atoi(e) : def;
}

// ---- Android Auto's own LayerManager surface (v1.9.20-aa1282) -------------------------------------------------------
// Until v1.9.19 Android Auto drew on surface 1280, the one the factory CarPlay window uses (carplay.ini WindowName),
// and had to hand CarPlay its geometry back on every hide. LayerManagerService makes a surface for ANY window whose id
// string is an unused number, on that window's first post (decompiled 2026-11-05; car-verified with surface 1281 for
// the volume pill), so Android Auto gets a surface of its own and never writes CarPlay's 1280 or its layer 0x800d0000.
// NBT_AA_SURFACE=1280 brings the shared path back for a run. The id of the iDrive app's crash cleanup is in kAaSurfaceFile.
static const char* const kAaSurfaceFile = "/dev/shmem/nbt-aad-surface";

int nbt::VideoManager::aaSurface() {
    static int s = 0;
    if (!s) {
        int v = vidEnvInt("NBT_AA_SURFACE", 1282);
        if (v != 1280 && (v < 1282 || v > 65535)) {   // 256 is iDrive's, 1281 the volume pill's
            printf("[VideoManager] NBT_AA_SURFACE=%d is not usable (1280, or 1282-65535): surface 1282\n", v);
            v = 1282;
        }
        s = v;
    }
    return s;
}

const char* nbt::VideoManager::aaWindowId() {
    static char id[12] = "";
    if (!id[0]) snprintf(id, sizeof(id), "%d", aaSurface());
    return id;
}

// ---- factory CarPlay geometry of LayerManager surface 1280 (see lm_geometry.hpp) ------------------------------------
// Only with NBT_AA_SURFACE=1280, where Android Auto shares that surface.
static const char* const kLmSaved = "/dev/shmem/nbt-aad-lm1280";
static nbt::LmGeometry g_lmFactory;
static bool g_lmHave = false;

static void captureFactoryGeometry() {
    const nbt::CarConfig& cc = nbt::carConfig();
    const char* from = NULL;
    nbt::LmGeometry g;
    if (nbt::lmLoad(kLmSaved, g)) {
        from = kLmSaved;
    } else {
        char out[4096];
        size_t n = 0;
        FILE* p = popen("/opt/sys/bin/LayerManagerControl get surface 1280 2>&1", "r");
        if (p) {
            n = fread(out, 1, sizeof(out) - 1, p);
            pclose(p);
        }
        out[n] = 0;
        for (char* line = strtok(out, "\n"); line; line = strtok(NULL, "\n"))   // log what the car reports
            if (strstr(line, "region") || strstr(line, "size") || strstr(line, "visib") || strstr(line, "opacity") ||
                strstr(line, "rror") || strstr(line, "not"))
                printf("[VideoManager] LayerManager surface 1280 at start:%s\n", line);
        // re-parse: strtok cut the buffer into lines, so join them back
        for (size_t i = 0; i < n; ++i) if (out[i] == 0) out[i] = '\n';
        g = nbt::lmParseSurface(out);
        // A daemon that died while Android Auto was shown leaves OUR panel geometry behind: never take that for the
        // factory one when carplay.ini says the CarPlay picture is a different size.
        bool ours = g.src.valid && g.src.w == cc.screenW && g.src.h == cc.screenH &&
                    cc.iniW > 0 && (cc.iniW != cc.screenW || cc.iniH != cc.screenH);
        if (g.src.valid && g.dst.valid && !ours) {
            from = "LayerManager";
            nbt::lmSave(kLmSaved, g);
        }
    }
    if (!from && cc.iniW > 0 && cc.iniH > 0) {
        g.src.x = g.src.y = g.dst.x = g.dst.y = 0;
        g.src.w = g.dst.w = cc.iniW;
        g.src.h = g.dst.h = cc.iniH;
        g.src.valid = g.dst.valid = true;
        from = "carplay.ini";
    }
    if (!from) {
        printf("[VideoManager] Factory CarPlay geometry of surface 1280 unknown: left as is when Android Auto hides.\n");
        return;
    }
    g_lmFactory = g;
    g_lmHave = true;
    // Also for the iDrive app: if nbt-aad is killed (SIGKILL) or crashes, it restores this geometry itself.
    if (strcmp(from, kLmSaved) != 0) nbt::lmSave(kLmSaved, g);
    printf("[VideoManager] Factory CarPlay geometry of surface 1280 (%s): source %d,%d %dx%d, destination %d,%d %dx%d; "
           "restored whenever Android Auto hides.\n", from, g.src.x, g.src.y, g.src.w, g.src.h, g.dst.x, g.dst.y, g.dst.w, g.dst.h);
}

// Hands surface 1280 back to the factory CarPlay with its own regions (ours are set again by setVisible(true)).
static void restoreFactoryGeometry() {
    if (!g_lmHave || !nbt::VideoManager::sharesCarPlaySurface()) return;
    char cmd[160];
    snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl set surface 1280 source region %d %d %d %d 2>/dev/null",
             g_lmFactory.src.x, g_lmFactory.src.y, g_lmFactory.src.w, g_lmFactory.src.h);
    system(cmd);
    snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl set surface 1280 destination region %d %d %d %d 2>/dev/null",
             g_lmFactory.dst.x, g_lmFactory.dst.y, g_lmFactory.dst.w, g_lmFactory.dst.h);
    system(cmd);
}

namespace nbt {

VideoManager::VideoManager()
    : is_initialized_(false),
      mdev_initialized_(false),
      mdev_fd_(-1),
      mmr_lib_(NULL),
      mmr_cnx_(NULL),
      mmr_ctxt_(NULL),
      mmr_output_id_(-1),
      mmr_input_id_(-1),
      worker_thread_(0),
      worker_running_(false),
      accepting_(false),
      reset_pending_(false),
      worker_busy_(false),
      strm_lib_(NULL),
      cp_mode_(false),
      parked_(false),
      wait_idr_(false),
      screen_ev_(0),
      mmr_win_(0),
      mmr_hidden_(false),
      mmr_saved_vis_(1),
      mmr_saved_z_(0),
      screen_events_logged_(0),
      idr_dropped_(0),
      idr_wanted_(false),
      decoder_gen_(0), frames_in_gen_(0), window_ready_(false), overlay_surface_(0), overlay_verified_(false),
      overlay_failed_(false), offer_surface_(0), favourite_preview_(false), favourite_verified_(false), favourite_failed_(false),
      aa_surface_seen_(false), aa_surface_logged_(false), aa_surface_ticks_(0),
      cp_ctx_(NULL), cp_detached_(false), frame_queue_(nbt::videoQueueCapacity()) {
    memset(&sink_, 0, sizeof(sink_));
    pthread_mutex_init(&queue_mutex_, NULL);
    pthread_mutex_init(&decoder_mutex_, NULL);
    pthread_cond_init(&queue_cond_, NULL);
    printf("[VideoManager] video queue capacity=%u frames (NBT_VIDEO_QUEUE; default 15)\n",
           static_cast<unsigned int>(frame_queue_.capacity()));
}

VideoManager::~VideoManager() {
    stop();
    pthread_mutex_destroy(&queue_mutex_);
    pthread_cond_destroy(&queue_cond_);
}

void* VideoManager::workerThreadStub(void* arg) {
    VideoManager* self = reinterpret_cast<VideoManager*>(arg);
    if (self) {
        self->workerLoop();
    }
    return NULL;
}

// Steps 1-13 of the old init(): QNX Screen context + window aaWindowId() ("1282") in our window group, one black
// buffer, hidden.
bool VideoManager::createWindow() {
    if (window_ready_) return true;
    const screen_config_t config = sink_.config;
    const uint32_t width = config.width;
    const uint32_t height = config.height;
    // 1. Create QNX Screen Application Context
    if (screen_create_context(&sink_.ctx, SCREEN_APPLICATION_CONTEXT) != 0) {
        perror("[VideoManager] Failed to create screen context");
        return false;
    }

    // 2. Create Window (SCREEN_APPLICATION_WINDOW = 0)
    if (screen_create_window_type(&sink_.win, sink_.ctx, SCREEN_APPLICATION_WINDOW) != 0) {
        perror("[VideoManager] Failed to create screen window");
        screen_destroy_context(sink_.ctx);
        sink_.ctx = NULL;
        return false;
    }

    // 2b. Query Display and explicitly bind Window to Display 0
    // Solves QNX MM-Renderer error: "screen_get_window_property_pv(SCREEN_PROPERTY_DISPLAY) failed errno = 2"
    int num_displays = 0;
    screen_get_context_property_iv(sink_.ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &num_displays);
    if (num_displays > 0) {
        screen_display_t* displays = new screen_display_t[num_displays];
        screen_get_context_property_pv(sink_.ctx, SCREEN_PROPERTY_DISPLAYS, reinterpret_cast<void**>(displays));
        screen_display_t disp = displays[0];
        screen_set_window_property_pv(sink_.win, SCREEN_PROPERTY_DISPLAY, reinterpret_cast<void**>(&disp));
        delete[] displays;
    }

    // 3. Set Window Group (matches factory BMW CarPlay: "cpvideogrp<pid>")
    screen_create_window_group(sink_.win, grp_name_.c_str());

    // 4. Set Usage matching factory CarPlay/MM-Renderer screen_writer path.
    // CPU-writable/native buffers worked for test patterns, but screen_writer's
    // hardware video path expects a VIDEO usage window for decoded-frame scanout.
    int usage = SCREEN_USAGE_VIDEO;
    screen_set_window_property_iv(sink_.win, SCREEN_PROPERTY_USAGE, &usage);

    // 5. Set Window ID String: aaWindowId(), "1282" (Android Auto's own LayerManager surface; "1280", the carplay.ini
    //    WindowName, with NBT_AA_SURFACE=1280)
    screen_set_window_property_cv(sink_.win, SCREEN_PROPERTY_ID_STRING,
                                  strlen(config.window_id), config.window_id);

    // 6. Set Source Dimensions & Position (1280x480 at 0, 0)
    int size[2] = { static_cast<int>(width), static_cast<int>(height) };
    screen_set_window_property_iv(sink_.win, SCREEN_PROPERTY_SOURCE_SIZE, size);
    int pos[2] = { 0, 0 };
    screen_set_window_property_iv(sink_.win, SCREEN_PROPERTY_POSITION, pos);

    // 7. Set Pixel Format (RGBA8888 = 8, matching factory CarPlay)
    int format = SCREEN_FORMAT_RGBA8888;
    screen_set_window_property_iv(sink_.win, SCREEN_PROPERTY_FORMAT, &format);

    int z_order = 2000;

    // 8. Allocate 1 Window Render Buffer
    if (screen_create_window_buffers(sink_.win, 1) != 0) {
        perror("[VideoManager] Failed to allocate screen buffer");
        screen_destroy_window(sink_.win);
        screen_destroy_context(sink_.ctx);
        sink_.win = NULL;
        sink_.ctx = NULL;
        return false;
    }

    // 9. Retrieve Render Buffer Handle and direct memory pointer
    screen_get_window_property_pv(sink_.win, SCREEN_PROPERTY_RENDER_BUFFERS, reinterpret_cast<void**>(&sink_.buf));

    void* ptr = NULL;
    screen_get_buffer_property_pv(sink_.buf, SCREEN_PROPERTY_POINTER, &ptr);
    // Factory CarPlay uses screen_fill on the hardware video buffer; CPU pointers
    // can be NULL/invalid for VIDEO usage buffers, so use the blitter path.
    int fill_attribs[] = { 0x0c, 0x01000000, 0 };
    screen_fill(sink_.ctx, sink_.buf, fill_attribs);

    // 11. Post Window FIRST using factory full-buffer flush rect.
    int rect[4] = { 0, 0, 0, 0 };
    errno = 0;
    int post_res = screen_post_window(sink_.win, sink_.buf, 1, rect, 0);

    // 12. Set Visibility/Z-order after the initial post, matching factory ordering. The window starts HIDDEN: it
    //     holds only the black fill until the phone's first frame, and showing it here put a black screen over
    //     iDrive for the whole start-up (mm-renderer attach, Bluetooth, DSI) before the main loop hid it again.
    //     The main loop shows it when a phone session is up (setVisible()). mm-renderer attaches to the hidden
    //     window fine: the NBT_MMR_WAIT_S path has hidden it before the attach since v1.5.9 (car-verified).
    int vis = 0;
    z_order = NBT_SCREEN_ZORDER_BACKGROUND;
    int vis_res = screen_set_window_property_iv(sink_.win, SCREEN_PROPERTY_VISIBLE, &vis);
    screen_set_window_property_iv(sink_.win, SCREEN_PROPERTY_ZORDER, &z_order);

    // 13. Android Auto's surface in GENIVI LayerManagerService: invisible, and the stock iDrive Surface 256 left alone.
    //     With our own surface (default 1282) it may not exist yet: LayerManager makes it ~1 s after the post above,
    //     and serviceAaSurface() applies the current visibility once it is there. With NBT_AA_SURFACE=1280 this is the
    //     factory CarPlay window's surface (carplay.ini WindowName=1280): its regions are NOT touched here.
    {
        char lm[256];
        snprintf(lm, sizeof(lm),
                 "/opt/sys/bin/LayerManagerControl set surface %d visibility 0 2>/dev/null; "
                 "/opt/sys/bin/LayerManagerControl set surface %d opacity 1.0 2>/dev/null; "
                 "/opt/sys/bin/LayerManagerControl set surface %d zorder 2000 2>/dev/null",
                 aaSurface(), aaSurface(), aaSurface());
        system(lm);
    }
    aa_surface_ticks_ = 0;

    printf("[VideoManager] QNX Screen window prepared (buf: %p, ptr: %p, post: %d, zorder: %d, vis: %d [%d]).\n",
           sink_.buf, ptr, post_res, z_order, vis, vis_res);
    if (post_res != 0) {
        printf("[VideoManager] Warning: screen_post_window errno = %d (%s)\n", errno, strerror(errno));
    }

    window_ready_ = true;
    return true;
}

bool VideoManager::init(uint32_t width, uint32_t height, uint32_t fps, bool (*stopRequested)()) {
    if (stopRequested && stopRequested()) return false;
    printf("[VideoManager] Initializing QNX Screen context for window '%s' (%ux%u @ %ufps)...\n",
           aaWindowId(), width, height, fps);

    screen_config_t config;
    config.width     = width;
    config.height    = height;
    config.fps       = fps;
    config.window_id = aaWindowId();
    config.z_order   = NBT_SCREEN_ZORDER_ACTIVE; // 2000: Forces window above HmiMain3D (order 999)

    sink_.config = config;
    sink_.is_visible = false;
    grp_name_.clear();
    {
        char g[64];
        snprintf(g, sizeof(g), "cpvideogrp%d", getpid());   // window group, matches factory CarPlay "cpvideogrp<pid>"
        grp_name_ = g;
    }
    // stop() owns partial startup too, including a context/window created before an initialization failure.
    is_initialized_ = true;
    if (sharesCarPlaySurface()) {
        // Surface 1280's factory CarPlay geometry (read-only) and the repair of what a SIGKILLed daemon left behind.
        captureFactoryGeometry();
        restoreFactoryGeometry();   // no-op normally
        unlink(kAaSurfaceFile);
    } else {
        printf("[VideoManager] Android Auto uses its own LayerManager surface %d (NBT_AA_SURFACE; 1280 = shared with "
               "CarPlay as before v1.9.20): surface 1280 and CarPlay's layer 0x800d0000 are never written\n",
               aaSurface());
        FILE* f = fopen(kAaSurfaceFile, "w");   // for the iDrive app's cleanup after a SIGKILL or crash
        if (f) { fprintf(f, "%d\n", aaSurface()); fclose(f); }
    }
    // CarPlay hand-off: the window is created only when an Android Auto phone connects. With NBT_AA_SURFACE=1280 its
    // id string "1280" is the one Connectivity's CarPlay window uses, and LayerManager binds surface 1280 to the newest window with that id:
    // created at start ("Start automatically" + an iPhone first after boot), it took surface 1280 away from CarPlay,
    // whose picture then stayed black, and after a Force Stop the surface was left without a window until the next
    // reboot (MINI tester, 2026-10-29). NBT_CP_HANDOFF=0 keeps the old order (window at start).
    if (!cpHandoff()) {
        if (!createWindow()) { stop(); return false; }
    } else {
        printf("[VideoManager] screen window '%s' is created when an Android Auto phone connects (surface 1280 stays "
               "with the factory CarPlay until then)\n", aaWindowId());
    }

    // 14. Preload libstrm.so (RTLD_GLOBAL) so strm_dict_* symbols are available to libmmrndclient.so
    const char* strm_paths[] = {
        "/opt/conn/lib/carplay/libstrm.so.1",
        "/opt/conn/lib/carplay/libstrm.so",
        "/opt/mm/lib/libstrm.so.1",
        "/opt/mm/lib/libstrm.so",
        "/fs/sda0/opt/conn/lib/carplay/libstrm.so.1",
        "/fs/sda0/opt/mm/lib/libstrm.so.1",
        NULL
    };
    void* strm_h = NULL;
    for (int i = 0; strm_paths[i]; ++i) {
        strm_h = dlopen(strm_paths[i], RTLD_NOW | RTLD_GLOBAL);
        if (strm_h) {
            printf("[VideoManager] Preloaded stream dictionary symbols: %s\n", strm_paths[i]);
            break;
        }
    }

    // 15. Initialize MM-Renderer Hardware Decoder Pipeline
    const char* mmr_paths[] = {
        "/opt/conn/lib/carplay/libmmrndclient.so.1",
        "/opt/conn/lib/carplay/libmmrndclient.so",
        "/fs/sda0/opt/conn/lib/carplay/libmmrndclient.so.1",
        "/fs/sda0/opt/conn/lib/carplay/libmmrndclient.so",
        "/fs/sda0/repository/istep/opt/conn/lib/carplay/libmmrndclient.so",
        NULL
    };

    for (int i = 0; mmr_paths[i]; ++i) {
        mmr_lib_ = dlopen(mmr_paths[i], RTLD_NOW);
        if (mmr_lib_) {
            printf("[VideoManager] Loaded MM-Renderer client library: %s\n", mmr_paths[i]);
            break;
        }
    }

    if (mmr_lib_ && strm_h) {
        typedef void* (*mmr_connect_t)(const char*);
        mmr_connect_t fn_connect = (mmr_connect_t)dlsym(mmr_lib_, "mmr_connect");
        strm_lib_ = strm_h;

        if (fn_connect) {
            mmr_launch_.adopt();   // a renderer an earlier nbt-aad started (crash / SIGKILL): ours to stop on exit
            mmr_cnx_ = fn_connect(NULL);
            if (!mmr_cnx_) {
                // Started from the iDrive entry shortly after boot, mm-renderer may not be up yet: mmr_connect()
                // then fails, no decoder context is created, /dev/name/local/mdev never appears and every frame
                // is dropped (black screen for the whole session, car-seen 2026-10-24). Wait for it, with the
                // overlay hidden so iDrive and the reverse camera stay usable. NBT_MMR_WAIT_S (default 90, 0 = no wait).
                // HMood starts it only with CONN_CARPLAY (mmr_launch.hpp). On a car without CarPlay coded (no
                // carplay.ini) nobody else ever will, so start it ourselves if no mm-renderer process exists
                // (NBT_MMR_SPAWN=0: never). A coded car whose CarPlay is not active (activation removed by a software
                // update, carplay.ini left on /var) gets none from HMood either (issue #118): there, start it once the
                // head unit has been up NBT_MMR_BOOT_S (default 60) with no mm-renderer process (mmr::spawnStep).
                int err0 = errno;
                const int wait_s = vidEnvInt("NBT_MMR_WAIT_S", 90);
                const int spawn = vidEnvInt("NBT_MMR_SPAWN", 1);
                const int boot_s = vidEnvInt("NBT_MMR_BOOT_S", 60);
                const bool coded = mmr::carPlayCoded();
                printf("[VideoManager] mm-renderer not reachable yet (mmr_connect failed, errno=%d): waiting up to %d s, overlay hidden.\n",
                       err0, wait_s);
                if (spawn == 0) {
                    printf("[VideoManager] NBT_MMR_SPAWN=0: only waiting for one, never starting it.\n");
                } else if (coded) {
                    printf("[VideoManager] CarPlay coded (carplay.ini): the head unit starts mm-renderer with CarPlay. If none "
                           "runs %d s after boot (head unit up %.0f s now), CarPlay is not active and nbt-aad starts it "
                           "(NBT_MMR_BOOT_S).\n", boot_s, uptimeS());
                }
                fflush(stdout);
                bool tried = false;    // started one (or tried to) in this run
                int waited_for = 0;    // the other mm-renderer pid already logged
                for (int t = 0; !mmr_cnx_ && t < wait_s * 2 && !(stopRequested && stopRequested()); ++t) {
                    mmr_launch_.alive();   // reaps ours if it died (logged, marker removed)
                    if (spawn != 0 && !tried && t % 4 == 0) {   // every 2 s: a walk over /proc
                        const int other = mmr::Launcher::findRunning();
                        if (other > 0 && other != waited_for) {
                            printf("[VideoManager] mm-renderer pid %d is running but not reachable yet: waiting for it.\n", other);
                            waited_for = other;
                        }
                        const double up = uptimeS();
                        if (mmr::spawnStep(spawn, coded, other > 0, tried, up, boot_s) == mmr::kSpawnStart) {
                            if (!coded) {
                                printf("[VideoManager] CarPlay not coded (no carplay.ini): the head unit never starts mm-renderer, "
                                       "starting it now.\n");
                            } else {
                                const int helper = mmr::Launcher::findCarPlayHelper();
                                printf("[VideoManager] CarPlay coded, but no mm-renderer %.0f s after boot, and CarPlay's own "
                                       "processes (acpd, mdnsd) %s: starting mm-renderer ourselves (stopped when nbt-aad exits; "
                                       "NBT_MMR_SPAWN=0 turns this off).\n", up,
                                       helper > 0 ? "are running, so only its renderer is gone"
                                                  : "are not running either: CarPlay is not active on this head unit");
                            }
                            tried = true;
                            if (!mmr_launch_.start()) printf("[VideoManager] Could not start mm-renderer.\n");
                            fflush(stdout);
                        }
                    }
                    usleep(500000);
                    if (stopRequested && stopRequested()) break;
                    mmr_cnx_ = fn_connect(NULL);
                    if (mmr_cnx_)
                        printf("[VideoManager] mm-renderer reachable after %d.%d s.\n", (t + 1) / 2, ((t + 1) % 2) * 5);
                }
                if (stopRequested && stopRequested()) {
                    printf("[VideoManager] Initialization cancelled while waiting for mm-renderer.\n");
                    stop();
                    return false;
                }
                if (!mmr_cnx_) printf("[VideoManager] Error: mm-renderer still unreachable: no hardware decoder, video will stay black.\n");
            }
            if (mmr_cnx_) {
                if (cpHandoff()) {
                    printf("[VideoManager] decoder context is created when an Android Auto phone connects "
                           "(the factory CarPlay keeps its own until then; NBT_CP_HANDOFF=0: create it now)\n");
                } else {
                    pthread_mutex_lock(&decoder_mutex_);
                    createDecoder();
                    pthread_mutex_unlock(&decoder_mutex_);
                }
            }
        }
    } else {
        printf("[VideoManager] Notice: libmmrndclient.so not found via dlopen\n");
    }

    if (stopRequested && stopRequested()) { stop(); return false; }
    // 16. Start Asynchronous Video Ingestion Worker Thread
    pthread_mutex_lock(&queue_mutex_);
    worker_running_ = true;
    pthread_mutex_unlock(&queue_mutex_);
    if (pthread_create(&worker_thread_, NULL, &VideoManager::workerThreadStub, this) != 0) {
        perror("[VideoManager] Warning: Failed to spawn video worker thread");
        pthread_mutex_lock(&queue_mutex_);
        worker_running_ = false;
        pthread_mutex_unlock(&queue_mutex_);
    } else {
        printf("[VideoManager] Asynchronous video ingestion thread active.\n");
    }
    pthread_mutex_lock(&queue_mutex_);
    accepting_ = (mdev_fd_ >= 0);   // false until the decoder exists (created on connect with the CarPlay hand-off)
    pthread_mutex_unlock(&queue_mutex_);

    printf("[VideoManager] QNX Screen window prepared successfully.\n");
    return true;
}

void VideoManager::start() {
    // Nothing to show yet: the main loop owns visibility and raises the overlay for a phone session.
}

void VideoManager::stop() {
    if (!is_initialized_) return;
    // From here on post*() / onVideoFrameReceived() are no-ops, so a late session thread can
    // neither queue work nor touch the objects destroyed below.
    pthread_mutex_lock(&queue_mutex_);
    accepting_ = false;
    pthread_mutex_unlock(&queue_mutex_);

    if (window_ready_) {   // never created (no Android Auto phone this run): surface 1280 belongs to CarPlay, leave it
        setVisible(false);
        system("/opt/sys/bin/LayerManagerControl set surface 256 visibility 1 2>/dev/null");
    }

    pthread_mutex_lock(&queue_mutex_);
    bool had_worker = worker_running_;
    worker_running_ = false;
    pthread_cond_broadcast(&queue_cond_);
    pthread_mutex_unlock(&queue_mutex_);
    if (had_worker) {
        pthread_join(worker_thread_, NULL);
        worker_thread_ = 0;
    }
    pthread_mutex_lock(&queue_mutex_);
    frame_queue_.clear();
    pthread_mutex_unlock(&queue_mutex_);

    // Reverse order of init(): first the MM-Renderer pipeline (its screen_writer renders into our
    // window group), then the mdev connection, and only then the Screen window/context.
    if (mmr_lib_) {
        typedef int (*mmr_stop_t)(void*);
        typedef int (*mmr_context_destroy_t)(void*);
        typedef void (*mmr_disconnect_t)(void*);
        mmr_stop_t fn_stop = (mmr_stop_t)dlsym(mmr_lib_, "mmr_stop");
        mmr_context_destroy_t fn_destroy = (mmr_context_destroy_t)dlsym(mmr_lib_, "mmr_context_destroy");
        mmr_disconnect_t fn_disconn = (mmr_disconnect_t)dlsym(mmr_lib_, "mmr_disconnect");
        if (mmr_ctxt_) {
            if (fn_stop) fn_stop(mmr_ctxt_);
            if (fn_destroy) fn_destroy(mmr_ctxt_);   // also closes the context handle
            mmr_ctxt_ = NULL;
        }
        pthread_mutex_lock(&decoder_mutex_);
        if (cp_ctx_) {
            if (cp_detached_) {
                if (mdev_fd_ >= 0) { name_close(mdev_fd_); mdev_fd_ = -1; }   // mdev is CarPlay's again
                usleep(50000);
                reattachFactoryContext("nbt-aad stops");
            }
            typedef int (*mmr_context_close_t)(void*);
            mmr_context_close_t fn_close = (mmr_context_close_t)dlsym(mmr_lib_, "mmr_context_close");
            if (fn_close) fn_close(cp_ctx_);         // our handle only: mmr_context_close() never destroys the context
            cp_ctx_ = NULL;
        }
        pthread_mutex_unlock(&decoder_mutex_);
        if (fn_disconn && mmr_cnx_) fn_disconn(mmr_cnx_);
        dlclose(mmr_lib_);
        mmr_lib_ = NULL;
        mmr_ctxt_ = NULL;
        mmr_cnx_ = NULL;
    }
    if (mdev_fd_ >= 0) {
        name_close(mdev_fd_);
        mdev_fd_ = -1;
    }
    window_ready_ = false;
    if (sink_.win) {
        screen_destroy_window(sink_.win);
        sink_.win = NULL;
    }
    if (sink_.ctx) {
        screen_destroy_context(sink_.ctx);
        sink_.ctx = NULL;
    }
    sink_.buf = NULL;
    // Last: the renderer we (or an earlier nbt-aad) started, once nothing of ours uses it any more (context, mdev
    // and the window group its screen_writer drew into are gone). The head unit's own is left alone.
    mmr_launch_.stop();
    is_initialized_ = false;
    printf("[VideoManager] Video sink destroyed (iDrive restored).\n");
}


// ---- decoder context (MM-Renderer + mdev) ------------------------------------------------------------------------
// Created when an Android Auto phone connects (not at start), so the factory CarPlay keeps its own cpvideoctx until
// Android Auto really needs the decoder: an iPhone connecting first after boot gets the factory picture. Our context
// has to replace cpvideoctx (see the purge below), and the factory cannot create it again for the rest of the boot
// (contextCreate err 17 / contextOpen err 3, MINI tester): from then on CarPlay plays through OUR context and window
// 1280. So when an Android Auto session is over, retuneForCarPlay() gives it CarPlay's factory settings, and the next
// Android Auto connection rebuilds it (prepareForSession): mdev otherwise never answers Message 5 again after CarPlay.
// NBT_CP_HANDOFF=0: the old behaviour (context created at start, kept as is).
bool VideoManager::cpHandoff() {
    const char* e = getenv("NBT_CP_HANDOFF");
    return !(e && e[0] == '0');
}

// ---- factory CarPlay context: detach / re-attach (v1.9.50-cpdetach, issue #156) -----------------------------------
// Destroying cpvideoctx<pid> (the purge in createDecoder) took CarPlay's decoder away for the rest of the boot: the
// factory creates it once and cannot create it again (err 17), so after the full yield (v1.9.49-cpgroup3) CarPlay had
// no context at all (#156 log: no cpvideoctx left at the next start). Instead we now open it, stop it and detach its
// input and outputs - which frees mdev and its window exactly like the purge did - but the context and the factory's
// own handle on it stay valid. The PPS objects (output<N>, input, param) are read first, and when Android Auto is done
// (session over and idle, CarPlay taking the screen, or nbt-aad stopping) our context is destroyed and CarPlay's is
// rebuilt from that snapshot: the factory's own URL, window id 1280 and window group cpvideogrp<pid>.
// NBT_CP_PURGE=1 destroys it as before.
// v1.9.57-cpcompat: only with the "CarPlay compatibility" checkbox (nbt_env.hpp); NBT_CP_PURGE=1 / 0 wins.
bool VideoManager::cpPurge() { return nbt::cpPurgeOn(); }

static const char* kMmrCtxDir = "/pps/services/multimedia/renderer/context";

static std::string ppsOneLine(const std::string& text) {
    std::string s;
    for (size_t i = 0; i < text.size() && s.size() < 400; ++i) {
        char c = text[i];
        if (c == '\r') continue;
        if (c == '\n') { if (i + 1 < text.size()) s += " | "; continue; }
        s += c;
    }
    return s;
}

static void readCtxSnapshot(const std::string& name, nbt::MmrCtxSnapshot& snap) {
    snap.clear();
    std::string dir = std::string(kMmrCtxDir) + "/" + name;
    DIR* d = opendir(dir.c_str());
    if (!d) {
        printf("[VideoManager] %s: PPS directory %s not readable (errno=%d)\n", name.c_str(), dir.c_str(), errno);
        return;
    }
    struct dirent* de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        std::string text;
        if (!nbt::ppsReadFile((dir + "/" + de->d_name).c_str(), text)) continue;
        snap.add(de->d_name, text);
        printf("[VideoManager] %s/%s: %s\n", name.c_str(), de->d_name, ppsOneLine(text).c_str());
    }
    closedir(d);
}

void* VideoManager::makeDict(const std::vector<PpsAttr>& attrs) {
    if (attrs.empty() || !strm_lib_) return NULL;
    typedef void* (*strm_dict_new_t)();
    typedef void* (*strm_dict_set_t)(void*, const char*, const char*);
    strm_dict_new_t fn_new = (strm_dict_new_t)dlsym(strm_lib_, "strm_dict_new");
    strm_dict_set_t fn_set = (strm_dict_set_t)dlsym(strm_lib_, "strm_dict_set");
    if (!fn_new || !fn_set) return NULL;
    void* d = fn_new();
    for (size_t i = 0; d && i < attrs.size(); ++i) d = fn_set(d, attrs[i].name.c_str(), attrs[i].value.c_str());
    return d;   // mm-renderer takes ownership in mmr_*_parameters()
}

bool VideoManager::detachFactoryContext(const char* name) {
    if (!mmr_lib_ || !mmr_cnx_ || !name) return false;
    typedef void* (*mmr_context_open_t)(void*, const char*);
    typedef int (*mmr_context_close_t)(void*);
    typedef int (*mmr_stop_t)(void*);
    typedef int (*mmr_input_detach_t)(void*);
    typedef int (*mmr_output_detach_t)(void*, unsigned);
    mmr_context_open_t fn_open = (mmr_context_open_t)dlsym(mmr_lib_, "mmr_context_open");
    mmr_context_close_t fn_close = (mmr_context_close_t)dlsym(mmr_lib_, "mmr_context_close");
    mmr_stop_t fn_stop = (mmr_stop_t)dlsym(mmr_lib_, "mmr_stop");
    mmr_input_detach_t fn_in_det = (mmr_input_detach_t)dlsym(mmr_lib_, "mmr_input_detach");
    mmr_output_detach_t fn_out_det = (mmr_output_detach_t)dlsym(mmr_lib_, "mmr_output_detach");
    if (!fn_open || !fn_in_det || !fn_out_det) {
        printf("[VideoManager] %s: MM-Renderer detach API missing\n", name);
        return false;
    }
    if (cp_ctx_ && cp_name_ != name) {             // a different factory context (CarPlay engine restarted)
        if (fn_close) fn_close(cp_ctx_);
        cp_ctx_ = NULL;
        cp_detached_ = false;
        cp_snap_.clear();
    }
    if (cp_ctx_ && cp_detached_) {
        printf("[VideoManager] CarPlay's decoder context %s is still detached\n", name);
        return true;
    }
    nbt::MmrCtxSnapshot snap;
    readCtxSnapshot(name, snap);
    if (snap.hasOutput() || snap.hasInput()) cp_snap_ = snap;
    else if (cp_snap_.hasOutput()) printf("[VideoManager] %s lists nothing attached: keeping the earlier snapshot\n", name);
    else printf("[VideoManager] %s lists nothing attached: re-attach will use the factory window URL\n", name);
    if (!cp_ctx_) {
        cp_ctx_ = fn_open(mmr_cnx_, name);
        cp_name_ = name;
        if (!cp_ctx_) {
            printf("[VideoManager] could not open CarPlay's decoder context %s (errno=%d)\n", name, errno);
            return false;
        }
    }
    int r_stop = fn_stop ? fn_stop(cp_ctx_) : -9999;
    int r_in = fn_in_det(cp_ctx_);
    std::vector<int> ids = snap.outputIds;
    if (ids.empty()) ids.push_back(0);
    std::string outs;
    for (size_t i = 0; i < ids.size(); ++i) {
        char b[32];
        snprintf(b, sizeof(b), "%s%d:%d", i ? " " : "", ids[i], fn_out_det(cp_ctx_, (unsigned)ids[i]));
        outs += b;
    }
    cp_detached_ = true;
    printf("[VideoManager] CarPlay's decoder context %s detached, not destroyed (stop %d, input detach %d, output detach "
           "%s): handed back when Android Auto is done (NBT_CP_PURGE=1: destroy it as before)\n",
           name, r_stop, r_in, outs.c_str());
    return true;
}

bool VideoManager::reattachFactoryContext(const char* why) {
    if (!cp_ctx_ || !cp_detached_ || !mmr_lib_) return false;
    typedef int (*mmr_context_parameters_t)(void*, void*);
    typedef int (*mmr_output_attach_t)(void*, const char*, const char*);
    typedef int (*mmr_output_parameters_t)(void*, int, void*);
    typedef int (*mmr_input_parameters_t)(void*, void*);
    typedef int (*mmr_input_attach_t)(void*, const char*, const char*);
    typedef int (*mmr_play_t)(void*);
    mmr_context_parameters_t fn_ctx_params = (mmr_context_parameters_t)dlsym(mmr_lib_, "mmr_context_parameters");
    mmr_output_attach_t fn_out_attach = (mmr_output_attach_t)dlsym(mmr_lib_, "mmr_output_attach");
    mmr_output_parameters_t fn_out_params = (mmr_output_parameters_t)dlsym(mmr_lib_, "mmr_output_parameters");
    mmr_input_parameters_t fn_in_params = (mmr_input_parameters_t)dlsym(mmr_lib_, "mmr_input_parameters");
    mmr_input_attach_t fn_in_attach = (mmr_input_attach_t)dlsym(mmr_lib_, "mmr_input_attach");
    mmr_play_t fn_play = (mmr_play_t)dlsym(mmr_lib_, "mmr_play");
    if (!fn_out_attach) {
        printf("[VideoManager] CarPlay's decoder context %s: mmr_output_attach missing, not re-attached\n", cp_name_.c_str());
        return false;
    }
    int r_ctx = -9999;
    if (fn_ctx_params) {
        void* d = makeDict(cp_snap_.param);
        if (d) r_ctx = fn_ctx_params(cp_ctx_, d);
    }
    std::vector<std::vector<PpsAttr> > outs = cp_snap_.outputs;
    if (!cp_snap_.hasOutput()) {
        // Nothing captured: the factory's own URL (Supra capture in tests/test_mmr_pps.cpp), group cpvideogrp<pid>.
        const nbt::CarConfig& cc = nbt::carConfig();
        int w = cc.iniW > 0 ? cc.iniW : cc.screenW;
        int h = cc.iniH > 0 ? cc.iniH : cc.screenH;
        char url[256];
        snprintf(url, sizeof(url), "screen:/any?winid=%s&nodstviewport=0&dstx=0&dsty=0&dstw=%d&dsth=%d&wingrp=cpvideogrp%s",
                 NBT_SCREEN_WINDOW_ID, w, h, cp_name_.size() > 10 ? cp_name_.c_str() + 10 : "");
        std::vector<PpsAttr> o;
        PpsAttr a;
        a.name = "mmf.SCREEN_WRITER_DISABLE_CADENCE"; a.value = "1"; o.push_back(a);
        a.name = "mmf.SCREEN_WRITER_DISABLE_MEDIACLOCK"; o.push_back(a);
        a.name = "mmf.SCREEN_WRITER_POST_BUFFER_NOSYNC"; o.push_back(a);
        a.name = "type"; a.value = "video"; o.push_back(a);
        a.name = "url"; a.value = url; o.push_back(a);
        outs.clear();
        outs.push_back(o);
    }
    std::string res;
    int attached = 0;
    for (size_t i = 0; i < outs.size(); ++i) {
        std::string url = ppsGet(outs[i], "url");
        if (url.empty()) continue;
        std::string type = ppsGet(outs[i], "type", "video");
        int r = fn_out_attach(cp_ctx_, url.c_str(), type.c_str());
        int rp = -9999;
        if (r >= 0 && fn_out_params) {
            void* d = makeDict(ppsSettings(outs[i]));
            if (d) rp = fn_out_params(cp_ctx_, r, d);
        }
        if (r >= 0) ++attached;
        char b[400];
        snprintf(b, sizeof(b), "%s%s -> %d (params %d)", res.empty() ? "" : "; ", url.c_str(), r, rp);
        res += b;
    }
    int r_in = -9999, r_inp = -9999, r_play = -9999;
    if (cp_snap_.hasInput() && fn_in_attach) {
        std::string url = ppsGet(cp_snap_.input, "url");
        std::string type = ppsGet(cp_snap_.input, "type", "track");
        r_in = fn_in_attach(cp_ctx_, url.c_str(), type.c_str());
        if (r_in >= 0 && fn_in_params) {
            void* d = makeDict(ppsSettings(cp_snap_.input));
            if (d) r_inp = fn_in_params(cp_ctx_, d);
        }
        if (r_in >= 0 && fn_play) r_play = fn_play(cp_ctx_);
    }
    cp_detached_ = false;
    printf("[VideoManager] CarPlay's decoder context %s re-attached (%s): params %d, output %s, input %d (params %d), "
           "play %d%s\n", cp_name_.c_str(), why, r_ctx, res.c_str(), r_in, r_inp, r_play,
           cp_snap_.hasInput() ? "" : " (no input was attached: CarPlay attaches its own)");
    return attached > 0;
}

void VideoManager::quiesceWorker() {
    pthread_mutex_lock(&queue_mutex_);
    accepting_ = false;
    frame_queue_.clear();
    pthread_mutex_unlock(&queue_mutex_);
    for (int i = 0; i < 300; ++i) {                    // a stuck mdev send gives up after 1 s
        pthread_mutex_lock(&queue_mutex_);
        bool busy = worker_busy_;
        pthread_mutex_unlock(&queue_mutex_);
        if (!busy) return;
        usleep(10000);
    }
    printf("[VideoManager] Warning: video worker still busy after 3 s\n");
}

void VideoManager::destroyDecoder() {
    quiesceWorker();
    if (mmr_lib_ && mmr_ctxt_) {
        typedef int (*mmr_stop_t)(void*);
        typedef int (*mmr_context_destroy_t)(void*);
        mmr_stop_t fn_stop = (mmr_stop_t)dlsym(mmr_lib_, "mmr_stop");
        mmr_context_destroy_t fn_destroy = (mmr_context_destroy_t)dlsym(mmr_lib_, "mmr_context_destroy");
        if (fn_stop) fn_stop(mmr_ctxt_);
        if (fn_destroy) fn_destroy(mmr_ctxt_);       // also closes the handle
    }
    mmr_ctxt_ = NULL;
    if (mdev_fd_ >= 0) {
        name_close(mdev_fd_);
        mdev_fd_ = -1;
    }
    mdev_initialized_ = false;
}

bool VideoManager::createDecoder() {
    if (!mmr_lib_ || !strm_lib_ || !mmr_cnx_) return false;
    typedef void* (*mmr_connect_t)(const char*);
    typedef void* (*mmr_context_create_t)(void*, const char*, uint32_t, uint32_t);
    typedef void* (*mmr_context_open_t)(void*, const char*);
    typedef int (*mmr_context_close_t)(void*);
    typedef int (*mmr_context_destroy_t)(void*);
    typedef int (*mmr_context_parameters_t)(void*, void*);
    typedef int (*mmr_output_attach_t)(void*, const char*, const char*);
    typedef int (*mmr_output_parameters_t)(void*, int, void*);
    typedef int (*mmr_input_parameters_t)(void*, void*);
    typedef int (*mmr_input_attach_t)(void*, const char*, const char*);
    typedef int (*mmr_play_t)(void*);
    typedef int (*mmr_speed_set_t)(void*, int);
    typedef int (*mmr_seek_t)(void*, const char*);
    typedef int (*mmr_stop_t)(void*);
    typedef const void* (*mmr_error_info_t)(void*);

    typedef void* (*strm_dict_new_t)();
    typedef void (*strm_dict_destroy_t)(void*);
    typedef void* (*strm_dict_set_t)(void*, const char*, const char*);

    mmr_connect_t fn_connect = (mmr_connect_t)dlsym(mmr_lib_, "mmr_connect");
    mmr_context_create_t fn_ctx_create = (mmr_context_create_t)dlsym(mmr_lib_, "mmr_context_create");
    mmr_context_open_t fn_ctx_open = (mmr_context_open_t)dlsym(mmr_lib_, "mmr_context_open");
    mmr_context_close_t fn_ctx_close = (mmr_context_close_t)dlsym(mmr_lib_, "mmr_context_close");
    mmr_context_destroy_t fn_ctx_destroy = (mmr_context_destroy_t)dlsym(mmr_lib_, "mmr_context_destroy");
    mmr_context_parameters_t fn_ctx_params = (mmr_context_parameters_t)dlsym(mmr_lib_, "mmr_context_parameters");
    mmr_output_attach_t fn_out_attach = (mmr_output_attach_t)dlsym(mmr_lib_, "mmr_output_attach");
    mmr_output_parameters_t fn_out_params = (mmr_output_parameters_t)dlsym(mmr_lib_, "mmr_output_parameters");
    mmr_input_parameters_t fn_in_params = (mmr_input_parameters_t)dlsym(mmr_lib_, "mmr_input_parameters");
    mmr_input_attach_t fn_in_attach = (mmr_input_attach_t)dlsym(mmr_lib_, "mmr_input_attach");
    mmr_play_t fn_play = (mmr_play_t)dlsym(mmr_lib_, "mmr_play");
    mmr_speed_set_t fn_speed_set = (mmr_speed_set_t)dlsym(mmr_lib_, "mmr_speed_set");
    mmr_seek_t fn_seek = (mmr_seek_t)dlsym(mmr_lib_, "mmr_seek");
    mmr_stop_t fn_stop = (mmr_stop_t)dlsym(mmr_lib_, "mmr_stop");
    mmr_error_info_t fn_err = (mmr_error_info_t)dlsym(mmr_lib_, "mmr_error_info");

    strm_dict_new_t fn_dict_new = (strm_dict_new_t)dlsym(strm_lib_, "strm_dict_new");
    strm_dict_destroy_t fn_dict_destroy = (strm_dict_destroy_t)dlsym(strm_lib_, "strm_dict_destroy");
    strm_dict_set_t fn_dict_set = (strm_dict_set_t)dlsym(strm_lib_, "strm_dict_set");

    if (!(fn_ctx_create && fn_out_attach && fn_in_attach && fn_play)) return false;
    (void)fn_connect;
    (void)fn_seek;
    // Purge any stale contexts currently holding /dev/name/local/mdev
    DIR* pps_dir = opendir("/pps/services/multimedia/renderer/context");
    if (pps_dir) {
        struct dirent* de;
        while ((de = readdir(pps_dir)) != NULL) {
            if (de->d_name[0] == '.') continue;
            // The factory CarPlay video engine creates "cpvideoctx<pid>" at boot and keeps it
            // attached to the (single) hardware decoder /dev/name/local/mdev. While it exists our
            // frames are accepted by mdev (ret=0) but are rendered into ITS window group, not
            // ours: nothing appears. The known-good build destroyed it at startup (every run
            // logged "Purging stale MM-Renderer context: cpvideoctx<pid>"). The v1.3.35 audit
            // restricted the purge to our own contexts and thereby broke video.
            // Reclaim: our own leftovers + the factory CarPlay video context. Everything else
            // is only listed (NBT_PURGE_ALL=1 restores the old destroy-everything behaviour).
            bool mine = (strncmp(de->d_name, "aadvideoctx", 11) == 0) ||
                        (strncmp(de->d_name, "cpvideoctx", 10) == 0) ||
                        (getenv("NBT_PURGE_ALL") != NULL);
            if (!mine) {
                printf("[VideoManager] Leaving MM-Renderer context alone: %s\n", de->d_name);
                continue;
            }
            if (strncmp(de->d_name, "cpvideoctx", 10) == 0 && !cpPurge() && getenv("NBT_PURGE_ALL") == NULL) {
                if (detachFactoryContext(de->d_name)) continue;
                printf("[VideoManager] could not detach %s: destroying it as before\n", de->d_name);
            }
            printf("[VideoManager] Purging stale MM-Renderer context: %s\n", de->d_name);
            if (fn_ctx_open) {
                void* old_ctx = fn_ctx_open(mmr_cnx_, de->d_name);
                if (old_ctx) {
                    if (fn_stop) fn_stop(old_ctx);
                    // mmr_context_destroy() also closes the handle; calling
                    // mmr_context_close() on it afterwards is a double close.
                    if (fn_ctx_destroy) fn_ctx_destroy(old_ctx);
                    else if (fn_ctx_close) fn_ctx_close(old_ctx);
                }
            }
        }
        closedir(pps_dir);
    }
    usleep(50000); // Allow QNX kernel to complete unregistration

    // Create unique hardware video context
    char ctx_name[64];
    snprintf(ctx_name, sizeof(ctx_name), "aadvideoctx%d", getpid());
    mmr_ctxt_ = fn_ctx_create(mmr_cnx_, ctx_name, 0, 0x1ff);
    if (mmr_ctxt_) {
        // Disable MMF prefetch for mdevpush live input. In mmr-mmf-routing,
        // FUN_00014a38 skips MmResume() while prefetch is active
        // (prefetch_mode >= 0) until the prefetch state reaches 4. For mdev,
        // that deadlocks because mdev_streamer's NextBuffer will not drain
        // until MmResume() promotes its state from 0x40 to 0x100.
        if (fn_ctx_params && fn_dict_new && fn_dict_set && fn_dict_destroy) {
            void* ctx_dict = fn_dict_new();
            ctx_dict = fn_dict_set(ctx_dict, "prefetch_mode", "-1");
            ctx_dict = fn_dict_set(ctx_dict, "VideoDecoderLowLatencyMode", "1");
            ctx_dict = fn_dict_set(ctx_dict, "ColorSpaceMode", "1");
            int ctx_param_res = ctx_dict ? fn_ctx_params(mmr_ctxt_, ctx_dict) : -1;
            printf("[VideoManager] MMR context parameters (prefetch=-1, lowlat=1, colorspace=1) -> %d\n", ctx_param_res);
            // libmmrndcore takes ownership of the dictionary on success and
            // destroys it internally on failure. Do not destroy it here.
        } else {
            printf("[VideoManager] Warning: MMR context parameter API unavailable; prefetch_mode not set.\n");
        }

        // Step 1: Attach Output to Screen Window aaWindowId() ("1282": Android Auto's own LayerManager surface) and
        // the exact window group registered above, matching factory CarPlay's libconn_carplay_video_mmr.so behavior.
        char out_url[256];
        snprintf(out_url, sizeof(out_url),
                 "screen:/any?winid=%s&nodstviewport=0&dstx=0&dsty=0&dstw=%d&dsth=%d&wingrp=%s",
                 aaWindowId(), vidEnvInt("NBT_VID_DST_W", nbt::mmrDstWidth()),
                 vidEnvInt("NBT_VID_DST_H", nbt::mmrDstHeight()), grp_name_.c_str());
        printf("[VideoManager] MM-Renderer output URL: %s\n", out_url);
        mmr_output_id_ = fn_out_attach(mmr_ctxt_, out_url, "video");

        // Step 2: Configure Output Parameters (Low-latency direct scanout)
        if (fn_out_params && fn_dict_new && fn_dict_set && fn_dict_destroy) {
            void* out_dict = fn_dict_new();
            out_dict = fn_dict_set(out_dict, "mmf.SCREEN_WRITER_DISABLE_CADENCE", "1");
            out_dict = fn_dict_set(out_dict, "mmf.SCREEN_WRITER_DISABLE_MEDIACLOCK", "1");
            out_dict = fn_dict_set(out_dict, "mmf.SCREEN_WRITER_POST_BUFFER_NOSYNC", "1");
            int out_param_res = out_dict ? fn_out_params(mmr_ctxt_, mmr_output_id_, out_dict) : -1;
            printf("[VideoManager] MMR output low-latency params -> %d\n", out_param_res);
            // libmmrndcore owns/destroys the dictionary after this call.
        }

        // Step 3: Configure Input Parameters (TI IVA-HD Low Latency Decoder Mode)
        if (fn_in_params && fn_dict_new && fn_dict_set && fn_dict_destroy) {
            void* in_dict = fn_dict_new();
            in_dict = fn_dict_set(in_dict, "VideoDecoderLowLatencyMode", "1");
            in_dict = fn_dict_set(in_dict, "ColorSpaceMode", "1");
            int in_param_res = in_dict ? fn_in_params(mmr_ctxt_, in_dict) : -1;
            printf("[VideoManager] MMR input decoder params -> %d\n", in_param_res);
            // libmmrndcore owns/destroys the dictionary after this call.
        }

        // Seed context speed BEFORE input attach creates the track engine.
        // mmr-track-engine start reads mmr_context_speed_get() and passes it
        // to the MMF routing rate() callback. If this is left at 0, routing
        // starts mdev at 1000 internally but stores requested speed 0, and
        // its start() path skips MmResume(), leaving mdev stuck at 0x40.
        int seed_speed_res = -9999;
        if (fn_speed_set) {
            seed_speed_res = fn_speed_set(mmr_ctxt_, 1000);
        }

        // Step 4: Attach Input to Hardware Video Push Engine ('H264' FourCC)
        // Match the coded stream advertised to the phone (the video canvas, NBT_VID_RES), not the physical panel:
        // the renderer scales the whole canvas evenly and the panel clips its reserved margins (PR #66).
        char in_url[256];
        snprintf(in_url, sizeof(in_url),
                 "mdevpush:/dev/name/local/mdev?fourcc=H264&queue_capacity=60&video.frame_rate=%u&video.depth=16&video.width=%d&video.height=%d",
                 (unsigned)sink_.config.fps, nbt::videoCanvasWidth(), vidEnvInt("NBT_VID_SRC_H", nbt::videoCanvasHeight()));
        mmr_input_id_ = fn_in_attach(mmr_ctxt_, in_url, "track");

        // Re-apply parameters AFTER input_attach creates the track engine.
        // libmmrndcore routes post-attach parameter calls through the engine
        // callbacks; pre-attach PPS/default params returned 0 but slog still
        // showed VideoDecoderLowLatencyMode disabled and prefetch active.
        int post_ctx_param_res = -9999;
        if (fn_ctx_params && fn_dict_new && fn_dict_set && fn_dict_destroy) {
            void* post_ctx_dict = fn_dict_new();
            post_ctx_dict = fn_dict_set(post_ctx_dict, "prefetch_mode", "-1");
            post_ctx_dict = fn_dict_set(post_ctx_dict, "VideoDecoderLowLatencyMode", "1");
            post_ctx_dict = fn_dict_set(post_ctx_dict, "ColorSpaceMode", "1");
            post_ctx_param_res = post_ctx_dict ? fn_ctx_params(mmr_ctxt_, post_ctx_dict) : -1;
        }
        printf("[VideoManager] MMR post-attach context params -> %d\n", post_ctx_param_res);

        int post_in_param_res = -9999;
        if (fn_in_params && fn_dict_new && fn_dict_set && fn_dict_destroy) {
            void* post_in_dict = fn_dict_new();
            post_in_dict = fn_dict_set(post_in_dict, "VideoDecoderLowLatencyMode", "1");
            post_in_dict = fn_dict_set(post_in_dict, "ColorSpaceMode", "1");
            post_in_param_res = post_in_dict ? fn_in_params(mmr_ctxt_, post_in_dict) : -1;
        }
        printf("[VideoManager] MMR post-attach input decoder params -> %d\n", post_in_param_res);

        // Step 5: Seed normal speed BEFORE playback, then start playback.
        // mmr-track-engine's start path reads the context speed and calls
        // the routing plugin's rate callback before start(); setting speed
        // only after mmr_play() reaches a different speed() callback and
        // does not promote mdev_streamer from buffering into playing.
        int pre_speed_res = -9999;
        if (fn_speed_set) {
            pre_speed_res = fn_speed_set(mmr_ctxt_, 1000);
        }
        int play_res = fn_play(mmr_ctxt_);
        int post_speed_res = -9999;
        if (fn_speed_set) {
            post_speed_res = fn_speed_set(mmr_ctxt_, 1000);
        }
        printf("[VideoManager] Hardware decoder pipeline active (ctxt: '%s', out: %d, in: %d, seed-speed: %d, pre-speed: %d, play: %d, post-speed: %d)!\n",
               ctx_name, mmr_output_id_, mmr_input_id_, seed_speed_res, pre_speed_res, play_res, post_speed_res);
        frames_in_gen_ = 0;
        ++decoder_gen_;                  // mm-renderer's video window is new: the volume overlay must follow it
        if ((mmr_input_id_ < 0 || play_res < 0) && fn_err) {
            const void* err_info = fn_err(mmr_ctxt_);
            if (err_info) {
                printf("[VideoManager] MM-Renderer error info: %s\n", (const char*)err_info + 0x20);
            }
        }
    } else {
        printf("[VideoManager] Notice: mmr_context_create returned NULL\n");
    }

    // Connect to hardware video engine (/dev/name/local/mdev)
    mdev_fd_ = name_open("/dev/name/local/mdev", 0);
    if (mdev_fd_ >= 0) {
        printf("[VideoManager] Connected to hardware video engine (/dev/name/local/mdev, fd: %d)\n", mdev_fd_);
    } else {
        printf("[VideoManager] Notice: /dev/name/local/mdev not available (errno=%d: %s)\n", errno, strerror(errno));
    }
    pthread_mutex_lock(&queue_mutex_);
    reset_pending_ = true;
    accepting_ = (mdev_fd_ >= 0);
    if (parked_) { wait_idr_ = true; idr_dropped_ = 0; }   // rebuilt mid-stream: nothing decodes before an IDR
    pthread_mutex_unlock(&queue_mutex_);
    cp_mode_ = false;
    parked_ = false;
    return mmr_ctxt_ != NULL && mdev_fd_ >= 0;
}

bool VideoManager::prepareForSession() {
    if (!is_initialized_) return false;
    if (!window_ready_) {
        printf("[VideoManager] Android Auto phone connected: creating the screen window '%s' now\n", aaWindowId());
        if (!createWindow()) printf("[VideoManager] Error: screen window could not be created: video will stay black\n");
    }
    if (!mmr_cnx_) return false;
    pthread_mutex_lock(&decoder_mutex_);
    bool ok = true;
    if (!mmr_ctxt_) {
        if (parked_) printf("[VideoManager] Android Auto back on screen: creating a new decoder context (the old one was "
                            "closed while iDrive had the screen)\n");
        else printf("[VideoManager] Android Auto phone connected: creating the decoder context now\n");
        ok = createDecoder();
    } else if (cp_mode_) {
        printf("[VideoManager] Android Auto phone connected: rebuilding the decoder context (it carried CarPlay's settings)\n");
        destroyDecoder();
        usleep(50000);
        ok = createDecoder();
    }
    pthread_mutex_unlock(&decoder_mutex_);
    return ok;
}

// CarPlay's factory settings (cpvideoctx on the MINI F56, carplay.ini 1180x480): input AVC1 at the carplay.ini size
// without queue, output at that size, prefetch 0. Without this CarPlay after Android Auto is zoomed (1280x720 output)
// and lags (60-frame queue). The output can only change with the input detached (else err 7).
bool VideoManager::retuneForCarPlay() {
    if (!is_initialized_ || !cpHandoff()) return false;
    pthread_mutex_lock(&decoder_mutex_);
    if (cp_ctx_ && cp_detached_ && !cp_mode_) {
        // v1.9.50-cpdetach: CarPlay's own context still exists (detached, not destroyed): destroy ours - it frees mdev
        // and the window - and give CarPlay back exactly what it had. The next Android Auto connection detaches it again.
        destroyDecoder();
        usleep(50000);
        bool ok = reattachFactoryContext("Android Auto handed the decoder back");
        cp_mode_ = true;             // prepareForSession() / the main loop: rebuild ours when Android Auto returns
        parked_ = false;
        pthread_mutex_unlock(&decoder_mutex_);
        return ok;
    }
    if (!mmr_ctxt_ || cp_mode_ || !mmr_lib_ || !strm_lib_) { pthread_mutex_unlock(&decoder_mutex_); return false; }
    typedef int (*mmr_input_detach_t)(void*);
    typedef int (*mmr_output_detach_t)(void*, unsigned);
    typedef int (*mmr_context_parameters_t)(void*, void*);
    typedef int (*mmr_output_attach_t)(void*, const char*, const char*);
    typedef int (*mmr_output_parameters_t)(void*, int, void*);
    typedef int (*mmr_input_parameters_t)(void*, void*);
    typedef int (*mmr_input_attach_t)(void*, const char*, const char*);
    typedef int (*mmr_play_t)(void*);
    typedef void* (*strm_dict_new_t)();
    typedef void* (*strm_dict_set_t)(void*, const char*, const char*);
    mmr_input_detach_t fn_in_detach = (mmr_input_detach_t)dlsym(mmr_lib_, "mmr_input_detach");
    mmr_output_detach_t fn_out_detach = (mmr_output_detach_t)dlsym(mmr_lib_, "mmr_output_detach");
    mmr_context_parameters_t fn_ctx_params = (mmr_context_parameters_t)dlsym(mmr_lib_, "mmr_context_parameters");
    mmr_output_attach_t fn_out_attach = (mmr_output_attach_t)dlsym(mmr_lib_, "mmr_output_attach");
    mmr_output_parameters_t fn_out_params = (mmr_output_parameters_t)dlsym(mmr_lib_, "mmr_output_parameters");
    mmr_input_parameters_t fn_in_params = (mmr_input_parameters_t)dlsym(mmr_lib_, "mmr_input_parameters");
    mmr_input_attach_t fn_in_attach = (mmr_input_attach_t)dlsym(mmr_lib_, "mmr_input_attach");
    mmr_play_t fn_play = (mmr_play_t)dlsym(mmr_lib_, "mmr_play");
    strm_dict_new_t fn_dict_new = (strm_dict_new_t)dlsym(strm_lib_, "strm_dict_new");
    strm_dict_set_t fn_dict_set = (strm_dict_set_t)dlsym(strm_lib_, "strm_dict_set");
    if (!(fn_in_detach && fn_out_detach && fn_out_attach && fn_in_attach && fn_play)) {
        printf("[VideoManager] CarPlay settings: MM-Renderer detach API missing, skipped\n");
        pthread_mutex_unlock(&decoder_mutex_);
        return false;
    }
    const nbt::CarConfig& cc = nbt::carConfig();
    int w = cc.iniW > 0 ? cc.iniW : cc.screenW;
    int h = cc.iniH > 0 ? cc.iniH : cc.screenH;
    // Our mdev connection belongs to the Android Auto stream: CarPlay's sender opens its own.
    quiesceWorker();
    if (mdev_fd_ >= 0) { name_close(mdev_fd_); mdev_fd_ = -1; }
    mdev_initialized_ = false;

    int r_in_det = fn_in_detach(mmr_ctxt_);
    int r_out_det = fn_out_detach(mmr_ctxt_, (unsigned)(mmr_output_id_ >= 0 ? mmr_output_id_ : 0));
    int r_ctx = -9999;
    if (fn_ctx_params && fn_dict_new && fn_dict_set) {
        void* d = fn_dict_new();
        d = fn_dict_set(d, "prefetch_mode", "0");
        r_ctx = d ? fn_ctx_params(mmr_ctxt_, d) : -1;
    }
    // CarPlay plays through this context with CarPlay's own window id (carplay.ini WindowName=1280), so iDrive shows
    // it on surface 1280 as usual - never on Android Auto's surface.
    // No wingrp (v1.9.49, issue #156): with "&wingrp=<our group>" CarPlay's window 1280 was created as a CHILD of our
    // window, which is hidden whenever Android Auto is not shown, so CarPlay stayed black ("mm-renderer's video window
    // joined our group ... vis 0") until the head unit restarted - after a clean Android Auto disconnect as well as
    // over a live session. carplay.ini's own VideoURL has no wingrp: the factory window is top-level. NBT_CP_WINGRP=1
    // restores the old URL.
    char out_url[256];
    const bool inGroup = nbt::cpWinGroupOn();   // v1.9.57: top-level only with CarPlay compatibility; NBT_CP_WINGRP wins
    if (inGroup)
        snprintf(out_url, sizeof(out_url), "screen:/any?winid=%s&nodstviewport=0&dstx=0&dsty=0&dstw=%d&dsth=%d&wingrp=%s",
                 NBT_SCREEN_WINDOW_ID, w, h, grp_name_.c_str());
    else
        snprintf(out_url, sizeof(out_url), "screen:/any?winid=%s&nodstviewport=0&dstx=0&dsty=0&dstw=%d&dsth=%d",
                 NBT_SCREEN_WINDOW_ID, w, h);
    printf("[VideoManager] CarPlay output window: %s (%s)\n", out_url,
           inGroup ? "in our window group: CarPlay compatibility off / NBT_CP_WINGRP=1" : "top-level, like carplay.ini's VideoURL");
    int r_out = fn_out_attach(mmr_ctxt_, out_url, "video");
    if (r_out >= 0) mmr_output_id_ = r_out;
    int r_outp = -9999;
    if (fn_out_params && fn_dict_new && fn_dict_set && r_out >= 0) {
        void* d = fn_dict_new();
        d = fn_dict_set(d, "mmf.SCREEN_WRITER_DISABLE_CADENCE", "1");
        d = fn_dict_set(d, "mmf.SCREEN_WRITER_DISABLE_MEDIACLOCK", "1");
        d = fn_dict_set(d, "mmf.SCREEN_WRITER_POST_BUFFER_NOSYNC", "1");
        r_outp = d ? fn_out_params(mmr_ctxt_, r_out, d) : -1;
    }
    int r_inp = -9999;
    if (fn_in_params && fn_dict_new && fn_dict_set) {
        void* d = fn_dict_new();
        d = fn_dict_set(d, "ColorSpaceMode", "1");
        d = fn_dict_set(d, "VideoDecoderLowLatencyMode", "1");
        r_inp = d ? fn_in_params(mmr_ctxt_, d) : -1;
    }
    char in_url[256];
    snprintf(in_url, sizeof(in_url),
             "mdevpush:/dev/name/local/mdev?fourcc=AVC1&video.frame_rate=60&video.depth=16&video.width=%d&video.height=%d", w, h);
    int r_in = fn_in_attach(mmr_ctxt_, in_url, "track");
    if (r_in >= 0) mmr_input_id_ = r_in;
    int r_play = fn_play(mmr_ctxt_);
    cp_mode_ = true;
    printf("[VideoManager] decoder context set to CarPlay's settings %dx%d (input detach %d, output detach %d, prefetch 0 %d, "
           "output %d, out params %d, in params %d, input %d, play %d): CarPlay can use it; the next Android Auto "
           "connection rebuilds it\n", w, h, r_in_det, r_out_det, r_ctx, r_out, r_outp, r_inp, r_in, r_play);
    pthread_mutex_unlock(&decoder_mutex_);
    return r_out >= 0 && r_in >= 0;
}

void VideoManager::parkDecoder() {
    if (!is_initialized_) return;
    pthread_mutex_lock(&decoder_mutex_);
    if (mmr_ctxt_ && !cp_mode_) {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        destroyDecoder();            // stops the worker (accepting_ = false) and closes mm-renderer's window
        parked_ = true;
        clock_gettime(CLOCK_MONOTONIC, &t1);
        long ms = (long)(t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;
        printf("[VideoManager] decoder context closed while iDrive has the screen (%ld ms): the Android Auto picture is "
               "gone; a new context is built when Android Auto comes back\n", ms);
    }
    pthread_mutex_unlock(&decoder_mutex_);
}

bool VideoManager::waitingForKeyframe() {
    pthread_mutex_lock(&queue_mutex_);
    bool w = wait_idr_;
    pthread_mutex_unlock(&queue_mutex_);
    return w;
}

bool VideoManager::keyframeWanted() {
    pthread_mutex_lock(&queue_mutex_);
    bool w = idr_wanted_;
    pthread_mutex_unlock(&queue_mutex_);
    return w;
}

void VideoManager::clearKeyframeWanted() {
    pthread_mutex_lock(&queue_mutex_);
    idr_wanted_ = false;
    pthread_mutex_unlock(&queue_mutex_);
}

void VideoManager::releaseKeyframeWait() {
    pthread_mutex_lock(&queue_mutex_);
    if (wait_idr_) printf("[VideoManager] no keyframe after the decoder rebuild (%u frames dropped): passing frames on\n",
                          idr_dropped_);
    wait_idr_ = false;
    pthread_mutex_unlock(&queue_mutex_);
}

bool VideoManager::decoderParked() {
    pthread_mutex_lock(&decoder_mutex_);
    bool p = parked_ && !mmr_ctxt_;
    pthread_mutex_unlock(&decoder_mutex_);
    return p;
}

bool VideoManager::decoderInCarPlayMode() {
    pthread_mutex_lock(&decoder_mutex_);
    bool c = cp_mode_;
    pthread_mutex_unlock(&decoder_mutex_);
    return c;
}

// LayerManager layer 0x800d0000 holds surface 1280 once CarPlay has been used since boot. After a CarPlay session
// iDrive leaves it at visibility 0 and offset (x=54 y=-46 on the MINI F56): Android Auto then stays black or only
// covers part of the screen. Not present before the first CarPlay use (the command then just fails).
void VideoManager::fixCarPlayLayer() {
    if (!sharesCarPlaySurface()) return;   // on its own surface Android Auto never draws through CarPlay's layer
    const nbt::CarConfig& cc = nbt::carConfig();
    char cmd[160];
    snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl set layer 0x800d0000 source region 0 0 %d %d >/dev/null 2>&1",
             cc.screenW, cc.screenH);
    system(cmd);
    snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl set layer 0x800d0000 destination region 0 0 %d %d >/dev/null 2>&1",
             cc.screenW, cc.screenH);
    system(cmd);
    system("/opt/sys/bin/LayerManagerControl set layer 0x800d0000 visibility 1 >/dev/null 2>&1");
}

// ---- session lifecycle ------------------------------------------------------------------------
// Called from the AASession end-of-session callback (session thread). Memory-only and quick: it never
// touches the screen (setVisible() runs 3-5 system() calls and is owned by the main thread).
void VideoManager::endSession() {
    if (!is_initialized_) return;
    pthread_mutex_lock(&queue_mutex_);
    frame_queue_.clear();            // frames of the finished session must never reach the decoder
    cached_codec_config_.clear();    // the next session brings its own SPS/PPS
    reset_pending_ = true;           // worker redoes Sync/Format before the next frame it sends
    pthread_mutex_unlock(&queue_mutex_);
}

bool VideoManager::isAccepting() {
    pthread_mutex_lock(&queue_mutex_);
    bool a = accepting_;
    pthread_mutex_unlock(&queue_mutex_);
    return a;
}

bool VideoManager::workerRunning() {
    pthread_mutex_lock(&queue_mutex_);
    bool r = worker_running_;
    pthread_mutex_unlock(&queue_mutex_);
    return r;
}

void VideoManager::pollScreenEvents() {
    if (!window_ready_ || !sink_.ctx) return;
    if (!screen_ev_ && screen_create_event(&screen_ev_) != 0) {
        static bool s_logged = false;
        if (!s_logged) { s_logged = true; printf("[VideoManager] screen_create_event failed errno=%d: no window events\n", errno); }
        screen_ev_ = 0;
        return;
    }
    for (int n = 0; n < 32; ++n) {
        if (screen_get_event(sink_.ctx, screen_ev_, 0) != 0) {
            static bool s_logged = false;
            if (!s_logged) { s_logged = true; printf("[VideoManager] screen_get_event failed errno=%d\n", errno); }
            return;
        }
        int type = 0;
        screen_get_event_property_iv(screen_ev_, SCREEN_PROPERTY_TYPE, &type);
        if (type == 0) return;                           // SCREEN_EVENT_NONE: queue empty
        void* w = 0;
        if (type == SCREEN_EVENT_CREATE || type == SCREEN_EVENT_CLOSE)
            screen_get_event_property_pv(screen_ev_, SCREEN_PROPERTY_WINDOW, &w);
        char id[64] = "";
        int vis = -1, z = 0;
        if (w && type == SCREEN_EVENT_CREATE) {
            screen_get_window_property_cv((screen_window_t)w, SCREEN_PROPERTY_ID_STRING, sizeof(id) - 1, id);
            screen_get_window_property_iv((screen_window_t)w, SCREEN_PROPERTY_VISIBLE, &vis);
            screen_get_window_property_iv((screen_window_t)w, SCREEN_PROPERTY_ZORDER, &z);
        }
        if (screen_events_logged_ < 40 || type == SCREEN_EVENT_CREATE || type == SCREEN_EVENT_CLOSE) {
            ++screen_events_logged_;
            printf("[VideoManager] screen event %d%s window %p id '%s' vis %d z %d\n", type,
                   type == SCREEN_EVENT_CREATE ? " (create)" : type == SCREEN_EVENT_CLOSE ? " (close)" : "", w, id, vis, z);
        }
        // Only windows that join our group cpvideogrp<pid> reach this context: mm-renderer's output window. Its id
        // string may still be empty at join time, so it is not required to be ours (logged above either way); "1280"
        // is the same context retuned for CarPlay.
        if (type == SCREEN_EVENT_CREATE && w && w != sink_.win &&
            (!id[0] || !strcmp(id, aaWindowId()) || !strcmp(id, NBT_SCREEN_WINDOW_ID))) {
            if (mmr_win_ && mmr_win_ != w) screen_destroy_window((screen_window_t)mmr_win_);   // stale handle
            mmr_win_ = w;
            mmr_hidden_ = false;
            printf("[VideoManager] mm-renderer's video window joined our group (%p): it can be hidden without closing "
                   "the decoder\n", w);
        } else if (type == SCREEN_EVENT_CLOSE && w && w == mmr_win_) {
            printf("[VideoManager] mm-renderer's video window closed (%p)\n", w);
            screen_destroy_window((screen_window_t)w);   // releases our handle only
            mmr_win_ = 0;
            mmr_hidden_ = false;
        }
    }
}

bool VideoManager::hideVideoWindow() {
    if (!mmr_win_) return false;
    screen_window_t w = (screen_window_t)mmr_win_;
    if (!mmr_hidden_) {
        mmr_saved_vis_ = 1;
        mmr_saved_z_ = 0;
        screen_get_window_property_iv(w, SCREEN_PROPERTY_VISIBLE, &mmr_saved_vis_);
        screen_get_window_property_iv(w, SCREEN_PROPERTY_ZORDER, &mmr_saved_z_);
    }
    int v = 0, z = NBT_SCREEN_ZORDER_BACKGROUND;
    int r1 = screen_set_window_property_iv(w, SCREEN_PROPERTY_VISIBLE, &v);
    int e1 = errno;
    int r2 = screen_set_window_property_iv(w, SCREEN_PROPERTY_ZORDER, &z);
    int e2 = errno;
    int rv = -1, rz = 0;
    screen_get_window_property_iv(w, SCREEN_PROPERTY_VISIBLE, &rv);
    screen_get_window_property_iv(w, SCREEN_PROPERTY_ZORDER, &rz);
    printf("[VideoManager] video window hidden, decoder kept open: visible rc=%d errno=%d, z rc=%d errno=%d | was vis %d "
           "z %d, got vis %d z %d\n", r1, e1, r2, e2, mmr_saved_vis_, mmr_saved_z_, rv, rz);
    mmr_hidden_ = true;
    return r1 == 0;
}

bool VideoManager::setFavouritePreview(bool active) {
    // The shared CarPlay path has different geometry ownership; leave AA intact on that legacy path.
    bool wanted = active && !favourite_failed_ && !sharesCarPlaySurface();
    if (wanted == favourite_preview_) return false;
    favourite_preview_ = wanted;
    return true;
}

// The daemon's one libilmClient connection (main thread).
static nbt::LmClient& lmClient() {
    static nbt::LmClient client;
    return client;
}

// NBT_LM_DIRECT=0 turns the library off. Until LayerManager has made our surface (about 1 s after the window), changes
// go through LayerManagerControl: errors for the missing surface must not count towards giving the library up.
bool VideoManager::lmDirect() const {
    return vidEnvInt("NBT_LM_DIRECT", 1) != 0 && (aa_surface_seen_ || sharesCarPlaySurface());
}

void VideoManager::setVisible(bool visible) {
    sink_.is_visible = visible;
    if (visible && mmr_hidden_ && mmr_win_) {
        screen_window_t w = (screen_window_t)mmr_win_;
        int r2 = screen_set_window_property_iv(w, SCREEN_PROPERTY_ZORDER, &mmr_saved_z_);
        int r1 = screen_set_window_property_iv(w, SCREEN_PROPERTY_VISIBLE, &mmr_saved_vis_);
        printf("[VideoManager] video window shown again: vis %d rc=%d, z %d rc=%d\n", mmr_saved_vis_, r1, mmr_saved_z_, r2);
        mmr_hidden_ = false;
    }
    // No window yet (CarPlay hand-off, no Android Auto phone so far): there is nothing of ours to show or hide (and
    // with NBT_AA_SURFACE=1280 every LayerManager call below would act on the factory CarPlay's surface).
    if (!window_ready_) return;
    int32_t z_order = visible ? NBT_SCREEN_ZORDER_ACTIVE : NBT_SCREEN_ZORDER_BACKGROUND;
    int vis = visible ? 1 : 0;
    if (sink_.win) {
        screen_set_window_property_iv(sink_.win, SCREEN_PROPERTY_ZORDER, &z_order);
        screen_set_window_property_iv(sink_.win, SCREEN_PROPERTY_VISIBLE, &vis);
    }
    // LayerManagerControl steps go in ONE shell. Each system() is /bin/sh plus LayerManagerControl, and both load the
    // inherited LD_PRELOAD graphics stack (one 'unknown symbol: kdMain' per process): 5-7 shells per change made the
    // driving-mode step-aside visibly late (Supra, 2026-10-29). What the driver sees goes first; the CarPlay
    // bookkeeping (layer 0x800d0000, factory geometry of surface 1280) runs after the switch.
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    const nbt::CarConfig& cc = nbt::carConfig();
    // AA always keeps its full geometry. A separate transparent surface copies BMW's live top strip.
    const unsigned aa = (unsigned)aaSurface();
    const nbt::FavouriteStripRegion r = nbt::favouriteStripRegion(cc.screenW, cc.screenH, false,
                                                                  vidEnvInt("NBT_FAVOURITE_BAR_HEIGHT", 0));
    char order[80] = "0x100";   // hidden: iDrive's surface alone
    if (visible) renderOrder(order, sizeof(order), favourite_preview_);

    // First choice: BMW's library, everything in one commit. Any error: the same changes through LayerManagerControl.
    bool direct = false;
    nbt::LmClient& client = lmClient();
    if (lmDirect() && client.begin(visible ? "show" : "hide")) {
        client.renderOrder(0x80000000u, order);
        if (visible) {
            client.source(aa, r.x, r.y, r.w, r.h);
            client.destination(aa, r.x, r.y, r.w, r.h);
        }
        client.visibility(256, !visible || favourite_preview_);
        client.visibility(aa, visible);
        direct = client.commit();
    }
    if (!direct) {
        const char* const L = "/opt/sys/bin/LayerManagerControl";
        char cmd[768];
        if (visible) {
            char nativeFirst[100] = "";
            if (favourite_preview_) snprintf(nativeFirst, sizeof(nativeFirst), "%s set surface 256 visibility 1 2>/dev/null; ", L);
            snprintf(cmd, sizeof(cmd),
                     "%s%s set layer 0x80000000 render order %s 2>/dev/null; "
                     "%s set surface %u source region %d %d %d %d 2>/dev/null; "
                     "%s set surface %u destination region %d %d %d %d 2>/dev/null; "
                     "%s set surface 256 visibility %d 2>/dev/null; "
                     "%s set surface %u visibility 1 2>/dev/null",
                     nativeFirst, L, order, L, aa, r.x, r.y, r.w, r.h, L, aa, r.x, r.y, r.w, r.h,
                     L, favourite_preview_ ? 1 : 0, L, aa);
        } else {
            snprintf(cmd, sizeof(cmd),
                     "%s set layer 0x80000000 render order 0x100 2>/dev/null; "
                     "%s set surface 256 visibility 1 2>/dev/null; "
                     "%s set surface %d visibility 0 2>/dev/null",
                     L, L, L, (int)aa);
        }
        system(cmd);
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    long ms = (long)(t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;
    printf("[VideoManager] Screen overlay visibility changed: %s (Z-Order: %d, %ld ms)%s via %s\n",
           visible ? "VISIBLE" : "HIDDEN", z_order, ms, (visible && overlay_surface_ > 0) ? " [volume pill on top]" : "",
           direct ? "libilmClient" : "LayerManagerControl");
    if (visible && overlay_surface_ > 0 && !overlay_verified_) verifyOverlayOrder();
    if (visible && favourite_preview_ && !favourite_verified_) verifyFavouritePreview();
    if (visible) fixCarPlayLayer();  // both no-ops on Android Auto's own surface
    else restoreFactoryGeometry();   // NBT_AA_SURFACE=1280 shares CarPlay's surface: give it its own regions back
}

void VideoManager::refreshFavouritePreview() {
    if (!window_ready_ || sharesCarPlaySurface()) return;
    struct timespec before, after;
    clock_gettime(CLOCK_MONOTONIC, &before);
    // The atomic path knows no USB offer surface: with one, the order goes through LayerManagerControl below.
    if (!offer_surface_ && lmDirect() &&
        nbt::applyFavouriteComposition(lmClient(), (unsigned)aaSurface(), overlay_surface_, favourite_preview_)) {
        clock_gettime(CLOCK_MONOTONIC, &after);
        long ms = (long)(after.tv_sec-before.tv_sec)*1000 + (after.tv_nsec-before.tv_nsec)/1000000;
        printf("[Favourites] atomic composition preview=%d duration=%ld ms\n", favourite_preview_, ms);
        return;
    }
    char order[80], cmd[512];
    renderOrder(order, sizeof(order), favourite_preview_);
    snprintf(cmd, sizeof(cmd),
             "/opt/sys/bin/LayerManagerControl set layer 0x80000000 render order %s >/dev/null 2>&1; "
             "/opt/sys/bin/LayerManagerControl set surface 256 visibility %d >/dev/null 2>&1",
             order, favourite_preview_ ? 1 : 0);
    system(cmd); // Preview changes layer order only; never touches AA window visibility or geometry.
}

// Surface ids after "surface render order:" in `LayerManagerControl get layer` output, e.g.
// "    - surface render order: 1281(0x501), 1280(0x500),". Returns how many, -1 when the line is missing.
static int parseLayerRenderOrder(const char* dump, int* ids, int max) {
    const char* k = strstr(dump, "surface render order:");
    if (!k) return -1;
    k += strlen("surface render order:");
    int n = 0;
    while (*k && *k != '\n' && n < max) {
        while (*k == ' ' || *k == ',' || *k == '\t') ++k;
        if (*k < '0' || *k > '9') break;
        char* e = NULL;
        ids[n++] = (int)strtol(k, &e, 10);
        k = e;
        while (*k && *k != ',' && *k != '\n') ++k;   // skip "(0x501)"
    }
    return n;
}

void VideoManager::verifyFavouritePreview() {
    char command[256], dump[4096];
    snprintf(command, sizeof(command), "/opt/sys/bin/LayerManagerControl get surface %d 2>&1; "
             "/opt/sys/bin/LayerManagerControl get layer 0x80000000 2>&1", aaSurface());
    FILE* pipe = popen(command, "r");
    size_t n = pipe ? fread(dump, 1, sizeof(dump) - 1, pipe) : 0;
    if (pipe) pclose(pipe);
    dump[n] = 0;
    int ids[8], aaIndex = -1, hmiIndex = -1;
    int count = parseLayerRenderOrder(dump, ids, 8);
    for (int i = 0; i < count; ++i) {
        if (ids[i] == aaSurface()) aaIndex = i;
        if (ids[i] == 256) hmiIndex = i;
    }
    const nbt::CarConfig& cc = nbt::carConfig();
    const nbt::FavouriteStripRegion r = nbt::favouriteStripRegion(cc.screenW, cc.screenH, false,
                                                                            vidEnvInt("NBT_FAVOURITE_BAR_HEIGHT", 0));
    const nbt::LmGeometry g = nbt::lmParseSurface(dump);
    bool regions = g.src.valid && g.dst.valid && g.src.x == r.x && g.src.y == r.y && g.src.w == r.w && g.src.h == r.h &&
                   g.dst.x == r.x && g.dst.y == r.y && g.dst.w == r.w && g.dst.h == r.h;
    if (aaIndex >= 0 && hmiIndex > aaIndex && regions) {
        favourite_verified_ = true;
        printf("[Favourites] full AA geometry retained; separate live-label overlay supplies preview\n");
        return;
    }
    printf("[Favourites] top strip composition could not be verified; retaining full AA picture, preview disabled\n");
    favourite_failed_ = true;
    favourite_preview_ = false;
    setVisible(true);
}

void VideoManager::verifyOverlayOrder() {
    overlay_verified_ = true;
    FILE* p = popen("/opt/sys/bin/LayerManagerControl get layer 0x80000000 2>&1", "r");
    if (!p) return;
    char buf[2048];
    size_t used = 0;
    buf[0] = 0;
    char line[256];
    while (fgets(line, sizeof(line), p)) {
        size_t n = strlen(line);
        if (used + n + 1 < sizeof(buf)) {
            memcpy(buf + used, line, n + 1);
            used += n;
        }
    }
    pclose(p);
    int all[8], ids[8];
    const int got = parseLayerRenderOrder(buf, all, 8);
    int n = got < 0 ? got : 0;   // the USB offer's surface sits between the pill and the picture: not part of this check
    for (int i = 0; i < got; ++i)
        if (!offer_surface_ || all[i] != offer_surface_) ids[n++] = all[i];
    const int aa = aaSurface();
    if (n >= 2 && ids[0] == overlay_surface_ && ids[1] == aa) {
        printf("[VolOsd] Android Auto layer render order is now %d, %d: the volume pill is on top of the picture\n",
               ids[0], ids[1]);
        return;
    }
    bool hasAa = false;
    for (int i = 0; i < n; ++i)
        if (ids[i] == aa) hasAa = true;
    printf("[VolOsd] LayerManagerControl did not take the render order 0x%x,0x%x (layer lists %d surface(s)%s): "
           "plain order put back, no volume pill this run\n", (unsigned)overlay_surface_, (unsigned)aa, n,
           hasAa ? "" : ", without the Android Auto surface");
    overlay_failed_ = true;
    overlay_surface_ = 0;
    char cmd[192], order[80];
    renderOrder(order, sizeof(order), favourite_preview_);
    snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl set layer 0x80000000 render order %s 2>/dev/null", order);
    system(cmd);
}

bool VideoManager::applyOverlayOrder() {
    if (!window_ready_ || !sink_.is_visible) return false;   // hidden: the hide order holds neither surface
    char cmd[192], order[80];
    renderOrder(order, sizeof(order), favourite_preview_);
    snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl set layer 0x80000000 render order %s 2>/dev/null", order);
    system(cmd);
    if (overlay_surface_ > 0 && !overlay_verified_) verifyOverlayOrder();
    return true;
}

void VideoManager::renderOrder(char* out, size_t size, bool preview) const {
    char base[80];
    nbt::favouriteRenderOrder(base, sizeof(base), (unsigned)aaSurface(), overlay_surface_, preview);
    nbt::usbOfferRenderOrder(out, size, base, overlay_surface_, offer_surface_);
}

// Lines of `LayerManagerControl get surface <id>` / `get layer <id>` worth a log line.
static bool lmLineOfInterest(const char* l) {
    return strstr(l, "visib") || strstr(l, "region") || strstr(l, "native") || strstr(l, "opacity") ||
           strstr(l, "render order") || strstr(l, "rror") || strstr(l, "not ") || strstr(l, "unknown");
}

void VideoManager::serviceAaSurface() {
    if (sharesCarPlaySurface() || !window_ready_) return;
    if (aa_surface_seen_ && aa_surface_logged_) return;
    ++aa_surface_ticks_;
    if (!aa_surface_seen_) {
        if (aa_surface_ticks_ % 2) return;                    // every other 250 ms tick until it is there
        char cmd[96];
        snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl get surface %d 2>&1", aaSurface());
        FILE* p = popen(cmd, "r");
        if (!p) return;
        long long native = -1;
        char line[256];
        while (fgets(line, sizeof(line), p)) {
            const char* k = strstr(line, "native surface:");
            if (k) native = strtoll(k + 15, NULL, 10);
        }
        pclose(p);
        if (native > 0 && native != 4294967295LL) {
            aa_surface_seen_ = true;
            printf("[VideoManager] LayerManager surface %d is there (native surface %lld, ~%u ms after our window '%s' "
                   "posted)%s\n", aaSurface(), native, aa_surface_ticks_ * 250u, aaWindowId(),
                   sink_.is_visible ? ": showing Android Auto on it now" : "");
            if (sink_.is_visible) setVisible(true);           // the show before this found no surface
        } else if (aa_surface_ticks_ == 40) {
            printf("[VideoManager] WARNING: LayerManager surface %d still missing 10 s after the window was created: "
                   "Android Auto cannot be shown. NBT_AA_SURFACE=1280 in nbt-aad.env = the shared CarPlay surface\n",
                   aaSurface());
        }
        return;
    }
    // Proof for the car log, once: Android Auto shown and the decoder has sent frames for 2 s.
    if (!sink_.is_visible || frames_in_gen_ < 120) return;
    aa_surface_logged_ = true;
    char cmd[200];
    snprintf(cmd, sizeof(cmd), "/opt/sys/bin/LayerManagerControl get surface %d 2>&1; "
             "/opt/sys/bin/LayerManagerControl get layer 0x80000000 2>&1", aaSurface());
    FILE* p = popen(cmd, "r");
    if (!p) return;
    char line[256];
    while (fgets(line, sizeof(line), p)) {
        line[strcspn(line, "\r\n")] = 0;
        if (lmLineOfInterest(line)) printf("[VideoManager] LayerManager while Android Auto is shown:%s\n", line);
    }
    pclose(p);
}

int VideoManager::surface1280Visible() {
    FILE* p = popen("/opt/sys/bin/LayerManagerControl get surface 1280 2>&1", "r");
    if (!p) return -1;
    char line[256];
    int vis = -1;
    while (fgets(line, sizeof(line), p)) {
        const char* k = strstr(line, "visibility:");
        if (k && vis < 0) {
            k += 11;
            while (*k == ' ' || *k == '\t') ++k;
            if (*k == '0' || *k == '1') vis = *k - '0';
        }
    }
    pclose(p);
    return vis;
}

bool VideoManager::isVisible() const {
    return sink_.is_visible;
}

// MsgSendvs_r with a bounded wait: an mdev server that stops replying must not be able to wedge the
// worker (and with it stop()'s pthread_join) forever. Same mechanism the frame path already uses.
static int mdevSendTimed(int coid, const iov_t* iov, int parts) {
    uint64_t timeout_ns = 1000000000ULL; // 1 s
    TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, NULL, &timeout_ns, NULL);
    return MsgSendvs_r(coid, iov, parts, NULL, 0);
}

bool VideoManager::sendMdevSync() {
    if (mdev_fd_ < 0) return false;
    struct MdevHeader {
        uint32_t rsvd0, rsvd1, rsvd2, rsvd3;
        uint32_t msg_code;
        uint32_t payload_len;
    } hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.msg_code = 5; // Message 5: Sync / Reset
    hdr.payload_len = 4;
    uint32_t val = 1;

    iov_t iov[2];
    SETIOV(&iov[0], &hdr, sizeof(hdr));
    SETIOV(&iov[1], &val, sizeof(val));

    for (int retry = 0; retry < 51 && workerRunning(); ++retry) {
        int ret = mdevSendTimed(mdev_fd_, iov, 2);
        if (ret == 0) {
            printf("[VideoManager] >>> mdev Message 5 (Sync) accepted!\n");
            return true;
        }
        if (ret == -ETIMEDOUT) break;   // server stalled: do not spin 51 x 1 s, let the next frame retry
        usleep(10000);
    }
    printf("[VideoManager] Warning: mdev Message 5 timed out\n");
    return false;
}

bool VideoManager::sendMdevFormat(uint32_t width, uint32_t height, uint32_t fps) {
    if (mdev_fd_ < 0) return false;
    struct MdevHeader {
        uint32_t rsvd0, rsvd1, rsvd2, rsvd3;
        uint32_t msg_code;
        uint32_t payload_len;
    } hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.msg_code = 2; // Message 2: Format / Geometry
    hdr.payload_len = 32;

    struct FormatPayload {
        uint32_t magic;    // 2
        uint32_t fourcc;   // 'H264' (0x48323634)
        uint32_t width;    // coded stream width (the video canvas, not the panel)
        uint32_t height;   // coded stream height, hidden rows included
        uint32_t depth;    // 16
        uint32_t fps;      // the decoder rate (NBT_VID_FPS, default 60)
        uint32_t rsvd0;    // 0
        uint32_t rsvd1;    // 0
    } fmt;
    memset(&fmt, 0, sizeof(fmt));
    fmt.magic = 2;
    fmt.fourcc = 0x48323634; // 'H264' (selects init_parser_h264 in ivahd_video_decoder)
    fmt.width = width;
    fmt.height = height;
    fmt.depth = 16;
    fmt.fps = fps;

    iov_t iov[2];
    SETIOV(&iov[0], &hdr, sizeof(hdr));
    SETIOV(&iov[1], &fmt, sizeof(fmt));

    for (int retry = 0; retry < 51 && workerRunning(); ++retry) {
        int ret = mdevSendTimed(mdev_fd_, iov, 2);
        if (ret == 0) {
            printf("[VideoManager] >>> mdev Message 2 (Format %ux%u@%u 'H264') accepted!\n",
                   width, height, fps);
            return true;
        }
        if (ret == -ETIMEDOUT) break;   // server stalled: do not spin 51 x 1 s, let the next frame retry
        usleep(10000);
    }
    printf("[VideoManager] Warning: mdev Message 2 timed out\n");
    return false;
}

bool VideoManager::sendMdevConfig(const uint8_t* data, size_t length) {
    if (mdev_fd_ < 0 || !data || length == 0) return false;
    struct MdevHeader {
        uint32_t rsvd0, rsvd1, rsvd2, rsvd3;
        uint32_t msg_code;
        uint32_t payload_len;
    } hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.msg_code = 4; // Message 4: Codec Config (SPS / PPS)
    hdr.payload_len = static_cast<uint32_t>(length);

    iov_t iov[2];
    SETIOV(&iov[0], &hdr, sizeof(hdr));
    SETIOV(&iov[1], const_cast<uint8_t*>(data), length);

    for (int retry = 0; retry < 51 && workerRunning(); ++retry) {
        int ret = mdevSendTimed(mdev_fd_, iov, 2);
        if (ret == 0) {
            printf("[VideoManager] >>> mdev Message 4 (Codec Config %u bytes) accepted!\n",
                   static_cast<unsigned int>(length));
            return true;
        }
        if (ret == -ETIMEDOUT) break;   // server stalled: do not spin 51 x 1 s, let the next frame retry
        usleep(10000);
    }
    printf("[VideoManager] Warning: mdev Message 4 timed out\n");
    return false;
}

// Debug aid: NBT_VIDEO_DUMP=1 (or a file name) writes the phone's raw H.264 (SPS/PPS + the first frames) to a file
// so the real canvas size, cropping and UI layout can be inspected offline with ffprobe/ffmpeg.
static FILE* g_dump = NULL;
static int g_dumpState = 0;        // 0 = not yet decided, 1 = active, 2 = off
static size_t g_dumpBytes = 0;
static int g_dumpFrames = 0;
static bool videoDumpMayRun() {
    if (g_dumpState == 1) return true;
    if (g_dumpState == 2) return false;
    const char* e = getenv("NBT_VIDEO_DUMP");
    if (!e || !*e) { g_dumpState = 2; return false; }
    return true;
}

static void dumpVideo(const uint8_t* d, size_t n, bool is_config) {
    if (g_dumpState == 0) {
        const char* e = getenv("NBT_VIDEO_DUMP");
        if (!e || !*e) { g_dumpState = 2; return; }
        const char* path = (e[0] == '1' && e[1] == 0) ? "/tmp/aa_video.h264" : e;
        g_dump = fopen(path, "wb");
        g_dumpState = g_dump ? 1 : 2;
        printf("[VideoManager] video dump to %s: %s\n", path, g_dump ? "enabled" : "OPEN FAILED");
    }
    if (g_dumpState != 1 || !g_dump) return;
    if (g_dumpBytes + n > (size_t)4 * 1024 * 1024 || g_dumpFrames > 150) {
        fclose(g_dump); g_dump = NULL; g_dumpState = 2;
        printf("[VideoManager] video dump complete (%d frames, %u bytes)\n", g_dumpFrames, (unsigned)g_dumpBytes);
        return;
    }
    fwrite(d, 1, n, g_dump);
    fflush(g_dump);
    g_dumpBytes += n;
    if (!is_config) ++g_dumpFrames;
}

bool VideoManager::postCodecConfig(const uint8_t* data, size_t length) {
    if (!data || length == 0) return false;
    pthread_mutex_lock(&queue_mutex_);
    if (!accepting_) { pthread_mutex_unlock(&queue_mutex_); return false; }
    cached_codec_config_.assign(data, data + length);
    printf("[VideoManager] Cached codec config for in-band prepend (%u bytes):",
           static_cast<unsigned int>(length));
    for (size_t i = 0; i < length && i < 48; ++i) printf(" %02x", data[i]);
    printf("\n");
    dumpVideo(data, length, true);
    VideoQueueItem item;
    item.data.assign(data, data + length);
    item.pts = 0;
    item.is_config = true;
    item.is_idr = false;
    item.has_inline_config = false;
    item.raw_size = length;
    item.inline_config_size = 0;
    frame_queue_.push(item);   // config packets are not subject to the cap
    pthread_cond_signal(&queue_cond_);
    pthread_mutex_unlock(&queue_mutex_);
    return true;
}

// True if one of the first NAL units of this Annex-B access unit is an IDR slice (type 5).
static bool looksLikeIdr(const uint8_t* d, size_t n) {
    size_t lim = n < 128 ? n : 128;
    for (size_t i = 0; i + 3 < lim; ++i) {
        if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1) {
            if ((d[i + 3] & 0x1F) == 5) return true;
            i += 2;
        }
    }
    return false;
}

bool VideoManager::postVideoFrame(std::vector<uint8_t>& frame_data, size_t offset, size_t length, uint64_t pts) {
    if (length == 0 || offset > frame_data.size() || length > frame_data.size() - offset) return false;
    const uint8_t* data = &frame_data[offset];

    // IDR detection scans the H.264 access unit. Do that once, before taking queue_mutex_, so the network receive
    // thread does not hold the decoder worker behind the scan.
    const bool is_idr = looksLikeIdr(data, length);

    // Video dumping is opt-in and may block on storage. Preserve the usual gating while keeping file I/O outside the
    // queue lock; in normal runs this branch is skipped entirely.
    if (videoDumpMayRun()) {
        pthread_mutex_lock(&queue_mutex_);
        const bool should_dump = accepting_ && (!wait_idr_ || is_idr);
        pthread_mutex_unlock(&queue_mutex_);
        if (should_dump) dumpVideo(data, length, false);
    }

    // Non-blocking enqueue: network thread pushes frame and returns immediately!
    pthread_mutex_lock(&queue_mutex_);
    if (!accepting_) { pthread_mutex_unlock(&queue_mutex_); return false; }
    if (wait_idr_) {
        if (!is_idr) { ++idr_dropped_; pthread_mutex_unlock(&queue_mutex_); return true; }
        wait_idr_ = false;
        printf("[VideoManager] keyframe after the decoder rebuild (%u frames without one dropped)\n", idr_dropped_);
    }
    VideoQueueItem item;
    item.raw_size = length;
    item.inline_config_size = cached_codec_config_.size();
    item.has_inline_config = item.inline_config_size != 0;
    if (item.inline_config_size <= VideoQueueItem::kInlineConfigCapacity) {
        if (item.inline_config_size)
            memcpy(item.inline_config_data, &cached_codec_config_[0], item.inline_config_size);
    } else {
        item.large_inline_config.assign(cached_codec_config_.begin(), cached_codec_config_.end());
    }
    item.data_offset = offset;
    item.data_length = length;
    item.data.swap(frame_data);   // hand off the decrypted AA message without copying the H.264 access unit
    item.pts = pts;
    item.is_config = false;
    item.is_idr = is_idr;
    // The queue takes the bytes (no copy), and drops the oldest plain frame when it is full (frame_queue.hpp).
    const FrameQueue::PushResult pushed = frame_queue_.push(item);
    // The slot's previous allocation (or the rejected input allocation) is now back in the session-thread scratch
    // vector. Keep its capacity for the next decrypted message instead of freeing it with this stack item.
    frame_data.swap(item.data);
    frame_data.clear();
    const size_t queued_before_push = frame_queue_.size() - (pushed == FrameQueue::kRejectedFullOfConfig ? 0 : 1);
    const size_t dropped_size = frame_queue_.lastDroppedSize();
    if (pushed != FrameQueue::kRejectedFullOfConfig) {
        // Every frame up to the next keyframe decodes against a dropped one. A keyframe already queued behind it
        // repairs the picture by itself; otherwise the phone has to be asked (keyframeWanted()).
        if (pushed == FrameQueue::kQueuedDroppedOldest && !frame_queue_.lastDropKeyframeBehind()) idr_wanted_ = true;
        if (item.is_idr) idr_wanted_ = false;   // the phone's keyframe repairs whatever was lost before it
        pthread_cond_signal(&queue_cond_);
    }
    pthread_mutex_unlock(&queue_mutex_);
    // Log after the unlock: with a slow log destination (USB stick) a printf under queue_mutex_ stalled the worker
    // and, through it, the session thread.
    if (pushed == FrameQueue::kRejectedFullOfConfig) {
        printf("[VideoManager] Warning: video queue full of codec config packets; rejecting %u byte frame.\n",
               static_cast<unsigned int>(length));
        return false;
    }
    if (pushed == FrameQueue::kQueuedDroppedOldest) {
        printf("[VideoManager] Warning: video queue full; dropped oldest non-config frame (%u bytes), queued=%u.\n",
               static_cast<unsigned int>(dropped_size), static_cast<unsigned int>(queued_before_push));
    }
    return true;
}

void VideoManager::workerLoop() {
    uint32_t frame_count = 0;
    for (;;) {
        VideoQueueItem item;
        pthread_mutex_lock(&queue_mutex_);
        worker_busy_ = false;
        while (worker_running_ && frame_queue_.empty()) {
            pthread_cond_wait(&queue_cond_, &queue_mutex_);
        }
        if (!worker_running_) {
            pthread_mutex_unlock(&queue_mutex_);
            break;
        }
        frame_queue_.pop(item);   // not empty here; takes the bytes without a copy
        size_t queued_after_pop = frame_queue_.size();
        bool do_reset = reset_pending_;
        reset_pending_ = false;
        worker_busy_ = true;
        pthread_mutex_unlock(&queue_mutex_);
        if (do_reset) mdev_initialized_ = false;   // endSession() ran: redo Sync/Format first

        if (mdev_fd_ >= 0 && !item.data.empty()) {
            if (item.is_config) {
                // v1.3.14: send Message 2 again even though the URL declares the same
                // final H264 geometry. v1.3.13 avoided Message 2 and mdev never logged
                // mdemux_process_packet; the format packet is our only observed trigger
                // into that dispatcher, even when it is later reported unchanged.
                bool ok = sendMdevSync() &&
                          sendMdevFormat((uint32_t)nbt::videoCanvasWidth(), (uint32_t)vidEnvInt("NBT_VID_SRC_H", nbt::videoCanvasHeight()), sink_.config.fps) &&
                          sendMdevConfig(&item.data[item.data_offset], item.data_length);
                mdev_initialized_ = ok;
                if (!ok) {
                    printf("[VideoManager] Warning: mdev initialization handshake failed; frames will wait for retry.\n");
                }
            } else {
                if (!mdev_initialized_) {
                    bool ok = sendMdevSync() && sendMdevFormat((uint32_t)nbt::videoCanvasWidth(), (uint32_t)vidEnvInt("NBT_VID_SRC_H", nbt::videoCanvasHeight()), sink_.config.fps);
                    mdev_initialized_ = ok;
                    if (!ok) {
                        printf("[VideoManager] Warning: mdev format handshake failed; dropping frame until retry.\n");
                        continue;
                    }
                }

                struct MdevVideoHeader {
                    uint32_t rsvd0;
                    uint32_t rsvd1;
                    uint32_t rsvd2;
                    uint32_t rsvd3;
                    uint32_t msg_code;
                    uint32_t payload_len;
                } hdr;

                memset(&hdr, 0, sizeof(hdr));
                hdr.msg_code = 3; // 3 = MDEV_PACKET_DATA
                hdr.payload_len = static_cast<uint32_t>(item.inline_config_size + item.data_length + 8);

                // Always calculate microsecond PTS matching local QNX CLOCK_MONOTONIC timebase
                // (Matches mdev_streamer FUN_00015828 clock_gettime(2, &ts) / GraphClock)
                struct timespec ts;
                clock_gettime(CLOCK_MONOTONIC, &ts);
                uint64_t pts = static_cast<uint64_t>(ts.tv_sec) * 1000000ULL + ts.tv_nsec / 1000ULL;

                iov_t iov[4];
                SETIOV(&iov[0], &hdr, sizeof(hdr));
                SETIOV(&iov[1], &pts, sizeof(pts));
                int iov_count = 3;
                if (item.inline_config_size) {
                    SETIOV(&iov[2], item.inlineConfigData(), item.inline_config_size);
                    SETIOV(&iov[3], &item.data[item.data_offset], item.data_length);
                    iov_count = 4;
                } else {
                    SETIOV(&iov[2], &item.data[item.data_offset], item.data_length);
                }

                uint32_t next_frame = frame_count + 1;
                if (nbt::logVerbose() && (next_frame <= 35 || (next_frame % 30) == 0)) {
                    printf("[VideoManager] mdev frame #%u BEGIN (%u bytes%s, raw=%u, cfg=%u, queue_after_pop=%u)\n",
                           next_frame,
                           static_cast<unsigned int>(item.inline_config_size + item.data_length),
                           item.has_inline_config ? " incl-config" : "",
                           static_cast<unsigned int>(item.raw_size),
                           static_cast<unsigned int>(item.inline_config_size),
                           static_cast<unsigned int>(queued_after_pop));
                }

                int ret = -1;
                int err = 0;
                uint64_t start_us = pts;
                // One bounded send attempt per frame. In v1.3.12 a full downstream mdev
                // queue made retries hold the worker for ~100s and starve fresh frames;
                // if mdev returns EBUSY, drop this frame and move on.
                for (int retry = 0; retry < 1; ++retry) {
                    uint64_t send_timeout_ns = 250000000ULL; // 250ms
                    TimerTimeout(CLOCK_MONOTONIC,
                                 _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                                 NULL, &send_timeout_ns, NULL);
                    errno = 0;
                    ret = MsgSendvs_r(mdev_fd_, iov, iov_count, NULL, 0);
                    if (ret == 0) break;
                    err = (ret < 0) ? -ret : errno;
                    break;
                }
                struct timespec ts_done;
                clock_gettime(CLOCK_MONOTONIC, &ts_done);
                uint64_t done_us = static_cast<uint64_t>(ts_done.tv_sec) * 1000000ULL + ts_done.tv_nsec / 1000ULL;
                uint64_t elapsed_us = (done_us >= start_us) ? (done_us - start_us) : 0;

                frame_count++;
                if (ret == 0) ++frames_in_gen_;
                if (ret != 0) {
                    // mdev did not take the frame: it is lost like a queue-full drop (see postVideoFrame).
                    pthread_mutex_lock(&queue_mutex_);
                    if (!frame_queue_.hasKeyframe()) idr_wanted_ = true;
                    pthread_mutex_unlock(&queue_mutex_);
                }
                if (ret != 0 || (nbt::logVerbose() && (frame_count <= 35 || (frame_count % 30) == 0))) {
                    printf("[VideoManager] mdev frame #%u END (%u bytes%s, raw=%u, cfg=%u, pts=%llu, elapsed=%llu us) -> MsgSendvs_r ret=%d (status: %s)\n",
                           frame_count, static_cast<unsigned int>(item.inline_config_size + item.data_length),
                           item.has_inline_config ? " incl-config" : "",
                           static_cast<unsigned int>(item.raw_size),
                           static_cast<unsigned int>(item.inline_config_size),
                           static_cast<unsigned long long>(pts),
                           static_cast<unsigned long long>(elapsed_us), ret, strerror(err));
                }
            }
        }
    }
}

void VideoManager::onVideoFrameReceived(uint32_t frame_index, size_t byte_len) {
    // When MM-Renderer hardware decoder is active, it manages direct scanout to Window 1280.
    // Do not draw software overlays on top of the hardware decoder scanout!
    if (mmr_ctxt_) return;
    if (!isAccepting()) return;   // stop() in progress / done: window and context are going away

    if (!sink_.buf || !sink_.win) return;
    void* ptr = NULL;
    screen_get_buffer_property_pv(sink_.buf, SCREEN_PROPERTY_POINTER, &ptr);
    if (!ptr) return;

    // Software test pattern fallback only if hardware decoder is not active
    uint32_t* pixels = reinterpret_cast<uint32_t*>(ptr);
    uint32_t pulse_color = ((frame_index / 10) % 2 == 0) ? 0xFF00E5FF : 0xFF2979FF;

    // Window buffer is panel-sized (carConfig): index with the panel width, never a fixed 1280.
    const int pw = nbt::carConfig().screenW, ph = nbt::carConfig().screenH;
    int bar_w = pw / 3;
    int bar_h = 40;
    int start_x = (pw - bar_w) / 2;
    int start_y = (ph - bar_h) / 2;

    for (int y = start_y; y < start_y + bar_h; ++y) {
        for (int x = start_x; x < start_x + bar_w; ++x) {
            pixels[y * pw + x] = pulse_color;
        }
    }

    int dirty_rect[4] = { start_x, start_y, bar_w, bar_h };
    screen_post_window(sink_.win, sink_.buf, 1, dirty_rect, 0);
}

} // namespace nbt

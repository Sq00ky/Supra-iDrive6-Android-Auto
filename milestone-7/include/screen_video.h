// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef SCREEN_VIDEO_H
#define SCREEN_VIDEO_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Native QNX Screen Windowing System Definitions
 * Target: libscreen.so on BMW NBT Evo (Toyota Supra A90)
 * Context: Matches cpvideoctx16838 / carplay.ini
 */

#define NBT_SCREEN_WINDOW_ID            "1280"
#define NBT_SCREEN_WIDTH_SUPRA_WIDESCREEN 1280
#define NBT_SCREEN_HEIGHT_SUPRA_WIDESCREEN 480
#define NBT_SCREEN_WIDTH_STANDARD       1280
#define NBT_SCREEN_HEIGHT_STANDARD      480
#define NBT_SCREEN_MAX_FPS              60

/* Top Z-order to cleanly overlay the native iDrive 6 HMI (HmiMain3D is order 999) */
#define NBT_SCREEN_ZORDER_ACTIVE        2000
#define NBT_SCREEN_ZORDER_BACKGROUND    -1000

/* QNX Screen Types & Property IDs verified via Ghidra MCP */
typedef void* screen_context_t;
typedef void* screen_window_t;
typedef void* screen_buffer_t;
typedef void* screen_display_t;
typedef void* screen_pixmap_t;

#define SCREEN_APPLICATION_CONTEXT 0
#define SCREEN_APPLICATION_WINDOW  0
#define SCREEN_CHILD_WINDOW        1
/* The display-manager context (per-display access, what the daemon's OSD/video path and --screenshot use). */
#define SCREEN_DISPLAY_MANAGER_CONTEXT (1 << 3)

#define SCREEN_PROPERTY_DISPLAY        11
#define SCREEN_PROPERTY_FORMAT         14
#define SCREEN_PROPERTY_ID_STRING      20
#define SCREEN_PROPERTY_POINTER        34
#define SCREEN_PROPERTY_POSITION       35
#define SCREEN_PROPERTY_RENDER_BUFFERS 37
#define SCREEN_PROPERTY_SOURCE_SIZE    40
#define SCREEN_PROPERTY_BUFFER_SIZE    40
/* Id 40 also answers a *display*'s size as two ints (car-verified: 1280x480 for the unit's display 0). */
#define SCREEN_PROPERTY_SIZE           40
/* 5: the size in pixels (two ints) of a *buffer object* - the id a pixmap is created with and the id its render buffer
 * reports back. Car-verified through --screenshot, which sets 1280x480 and reads 1280x480 back. The unit has two ids
 * for "size": the window path uses 40 (above), a buffer uses 5; both are exercised on the car, so both stay. */
#define SCREEN_PROPERTY_BUFFER_PIXELS  5
#define SCREEN_PROPERTY_VISIBLE        43
#define SCREEN_PROPERTY_USAGE          48
#define SCREEN_PROPERTY_ZORDER         54
/* 44, not 58: read back from the unit's own libscreen on the car, where screen_get_buffer_property_iv(buf, 44, &stride)
 * returns exactly width*4 (5120 for the 1280-wide display) and the captured image is not sheared. 58 was a Ghidra
 * guess and is only reached by tools/favourite_picker.cpp:94, which masks a wrong id with `if (stride < w*4)
 * stride = w*4;` - i.e. it was never exercised. No daemon path reads STRIDE (src/volume_osd.cpp:188 takes the stride
 * from the window width instead), so this correction cannot change a car-proven value. */
#define SCREEN_PROPERTY_STRIDE         44
#define SCREEN_PROPERTY_DISPLAY_COUNT  59
#define SCREEN_PROPERTY_DISPLAYS       60

#define SCREEN_BLIT_COLOR              5
#define SCREEN_BLIT_GLOBAL_ALPHA       9
#define SCREEN_BLIT_END                0

#define SCREEN_FORMAT_RGBA8888 8
#define SCREEN_FORMAT_RGBX8888 9
/* Usage bits. Bit 0 is SP1's "can be displayed by screen" bit: the car-proven window paths (src/volume_osd.cpp:159,
 * src/video_manager.cpp:228, tools/osdprobe.cpp:156, tools/favourite_overlay.cpp:152) set bit 0 | bit 2 and their
 * overlays show up, so the pair is right even though the bit-0 name here ("NATIVE") is a misnomer - QNX's native
 * -format bit is bit 3. The NATIVE value is left alone on purpose: those paths work on the car and renaming or
 * renumbering to 1<<3 would change what they ask the driver for. src/screenshot.cpp wants the native-format bit for
 * its readback pixmap and uses SCREEN_USAGE_HW_NATIVE (bit 3, the value car-verified for --screenshot). */
#define SCREEN_USAGE_NATIVE    (1 << 0)
#define SCREEN_USAGE_READ      (1 << 1)
#define SCREEN_USAGE_WRITE     (1 << 2)
#define SCREEN_USAGE_HW_NATIVE (1 << 3)  /* native-format bit; SCREEN_USAGE_VIDEO is the same bit in this header */
#define SCREEN_USAGE_VIDEO     (1 << 3)

/* QNX Screen API Functions exported by libscreen.so */
int screen_create_context(screen_context_t *ctx, int flags);
int screen_destroy_context(screen_context_t ctx);
int screen_create_window_type(screen_window_t *win, screen_context_t ctx, int type);
int screen_destroy_window(screen_window_t win);
int screen_create_window_group(screen_window_t win, const char *name);
int screen_create_window_buffers(screen_window_t win, int count);
int screen_get_context_property_iv(screen_context_t ctx, int prop, int *val);
int screen_get_context_property_pv(screen_context_t ctx, int prop, void **val);
int screen_set_window_property_iv(screen_window_t win, int prop, const int *val);
int screen_set_window_property_cv(screen_window_t win, int prop, int len, const char *val);
int screen_set_window_property_pv(screen_window_t win, int prop, void **val);
int screen_get_window_property_pv(screen_window_t win, int prop, void **val);
int screen_get_window_property_iv(screen_window_t win, int prop, int *val);
int screen_get_buffer_property_pv(screen_buffer_t buf, int prop, void **val);
int screen_get_buffer_property_iv(screen_buffer_t buf, int prop, int *val);
/* Display readback (--screenshot). screen_read_display exists in the unit's libscreen.so although nothing else in
 * src/ used it; see src/screenshot.cpp. */
int screen_get_display_property_iv(screen_display_t disp, int prop, int *val);
int screen_create_pixmap(screen_pixmap_t *pix, screen_context_t ctx);
int screen_destroy_pixmap(screen_pixmap_t pix);
int screen_set_pixmap_property_iv(screen_pixmap_t pix, int prop, const int *val);
int screen_create_pixmap_buffer(screen_pixmap_t pix);
int screen_get_pixmap_property_pv(screen_pixmap_t pix, int prop, void **val);
int screen_read_display(screen_display_t disp, screen_buffer_t buf, int count, const int *rects, int flags);
int screen_fill(screen_context_t ctx, screen_buffer_t buf, const int *attribs);
int screen_post_window(screen_window_t win, screen_buffer_t buf, int count, const int *rects, int flags);
int screen_get_window_property_cv(screen_window_t win, int prop, int len, char *val);
/* Events. Numbers read from the unit's libscreen.so (2026-11-05): screen_get_event_property_iv returns the event
 * type for property 0x2f; screen_get_event_property_pv returns the window (event+0x20) for property 0x34 on event
 * types 1 and 3; screen_get_event takes a 64-bit timeout in r2:r3 (0 = poll, -1 = forever). Stock QNX values. */
typedef void* screen_event_t;
#define SCREEN_EVENT_CREATE            1
#define SCREEN_EVENT_PROPERTY          2
#define SCREEN_EVENT_CLOSE             3
#define SCREEN_PROPERTY_TYPE           47
#define SCREEN_PROPERTY_WINDOW         52
int screen_create_event(screen_event_t *ev);
int screen_destroy_event(screen_event_t ev);
int screen_get_event(screen_context_t ctx, screen_event_t ev, uint64_t timeout);
int screen_get_event_property_iv(screen_event_t ev, int prop, int *val);
int screen_get_event_property_pv(screen_event_t ev, int prop, void **val);

typedef struct {
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    const char* window_id;
    int32_t  z_order;
} screen_config_t;

typedef struct {
    screen_context_t ctx;
    screen_window_t  win;
    screen_buffer_t  buf;
    screen_display_t disp;
    void*            pixels;
    int              stride;
    screen_config_t  config;
    bool             is_visible;
} screen_video_sink_t;

int screen_video_sink_init(screen_video_sink_t* sink, const screen_config_t* config);
int screen_video_sink_set_visible(screen_video_sink_t* sink, bool visible);
int screen_video_sink_post_frame(screen_video_sink_t* sink, const uint8_t* h264_data, size_t length);
void screen_video_sink_destroy(screen_video_sink_t* sink);

#ifdef __cplusplus
}
#endif

#endif /* SCREEN_VIDEO_H */

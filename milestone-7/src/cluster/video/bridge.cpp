// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "bridge.hpp"
#include "cluster/profiles/video.hpp"
#include "router.hpp"
#include "manifest.hpp"
#include "atomic.hpp"
#include "credits.hpp"
#include "encoded_queue.hpp"
#include <stdlib.h>
#include <string.h>
#include "native/qnx_abi.hpp"
#include "nbt_paths.hpp"
#include <pthread.h>
#include <sys/wait.h>
#include <signal.h>
#include "service_spawn.hpp"
#include "service_log.hpp"
#include "player_service.hpp"
#include "guidance_owner.hpp"
#include "recovery.hpp"
#include "../video_settings.hpp"
#include "picture_priority.hpp"
#include "car/engine_temps.hpp"
#include <string>

using namespace aa_cluster;
using kombi::pip::detail::millis;

namespace {

static EncodedQueue queue;
// Each epoch includes its map choice in bits 1-3 and its active flag in bit 0.
static nbt::cluster::MapProfile map_profile = nbt::cluster::MapOff; // session thread only
// Router writes state on the session thread; only the worker writes connected.
static unsigned state, connected, resync_flag;
static unsigned io_timeout_ms = 3000;
static unsigned session_live, wanted, route_active;
static uint32_t setting_checked;
static Credits credits;
static ClusterAck acknowledge;
static Router router;
static uint8_t manifest[16384];

// ---- media card feed (the player draws it, media_card.hpp) ----------------------------------------------------------
// Shown instead of the phone's map while: the setting is on (NBT_KOMBI_CARD, else the kombi-card flag file from
// iDrive: Settings > Cluster panel), music plays, no Android Auto route is up (or "Media card before navigation"
// is ticked), nothing ranks higher (picture_priority.hpp), and the map stream is live (the player owns the picture).
// Style: NBT_KOMBI_CARD_STYLE=minimal|square, else the kombi-card-square flag file.
struct CardFeed {
    pthread_mutex_t mu;
    char title[CardTextMax + 1], artist[CardTextMax + 1], album[CardTextMax + 1];
    unsigned state, position_s, duration_s;
    uint32_t updated, art_id, version;
    bool guidance;
    uint8_t* art;
    unsigned art_size;
};
static CardFeed card_feed = {PTHREAD_MUTEX_INITIALIZER, "", "", "", 0, 0, 0, 0, 0, 0, false, 0, 0};
static uint8_t* card_buffer;            // worker only: one Card payload

// ---- the temperatures page and the picture's priority (picture_priority.hpp) ---------------------------------------
// The values come from nbt-aad's temperature reader (car/engine_temps_observer.hpp) every 2 s; whether the page is on,
// in which unit, and whether the media card goes before navigation are read here once a second.
struct TempsFeed {
    pthread_mutex_t mu;
    int oil, coolant, outside;
    unsigned version;
};
static TempsFeed temps_feed = {PTHREAD_MUTEX_INITIALIZER, nbt::car::kTempNone, nbt::car::kTempNone, nbt::car::kTempNone, 0};
static unsigned oem_active;             // the factory navigation has the cluster (nav_core.cpp); any thread
// "Media card before navigation": NBT_KOMBI_CARD_FIRST in nbt-aad.env, else the kombi-card-first flag file.
static bool card_first_setting() {
    const char* e = getenv("NBT_KOMBI_CARD_FIRST");
    if (e && *e) return !nbt::car::envOff(e);
    return nbt::flagSet("kombi-card-first");
}

static void copy_text(char* out, const char* in) {
    unsigned n = card_text_len(in);
    memcpy(out, in ? in : "", n);
    out[n] = 0;
}
static bool card_setting(unsigned* style) {
    const char* e = getenv("NBT_KOMBI_CARD");
    bool on;
    if (e && *e) on = !(strcmp(e, "0") == 0 || strcmp(e, "off") == 0 || strcmp(e, "no") == 0 || strcmp(e, "false") == 0);
    else on = nbt::flagSet("kombi-card");
    const char* s = getenv("NBT_KOMBI_CARD_STYLE");
    if (s && *s) *style = strcmp(s, "square") == 0 ? 2u : 1u;
    else *style = nbt::flagSet("kombi-card-square") ? 2u : 1u;
    return on;
}

static unsigned load(const unsigned* value) {
    return atomic_load(value);
}

static unsigned exchange(unsigned* value, unsigned next) {
    return atomic_exchange(value, next);
}

static void store(unsigned* value, unsigned next) {
    atomic_store(value, next);
}

static bool ready() {
    return load(&connected) != 0;
}

static bool resync() {
    return exchange(&resync_flag, 0) != 0;
}

static unsigned change_state(bool active) {
    // Increment the generation even when the active bit does not change.
    unsigned next = ((load(&state) & ~15u) + 16) | (unsigned(map_profile) << 1) | unsigned(active);
    store(&state, next);
    return next;
}

static bool enqueue(unsigned epoch, const uint8_t* config, unsigned config_size,
                    const uint8_t* frame, unsigned frame_size, uint64_t pts) {
    return queue.push(epoch, config, config_size, frame, frame_size, pts);
}

// The worker alone touches the loopback socket. At most 4 MiB are queued and
// every I/O operation has a deadline; the AA receive/ACK thread cannot block.
static bool transfer(int fd, const void* data, unsigned size, bool sending) {
    // Screen/Guidance startup and a large IDR can backpressure this worker.
    // Keep the receive/ACK thread independent, but allow the same bounded
    // three-second assembly interval as the player rather than dropping a
    // partially sent access unit after only 500 ms.
    unsigned done = 0;
    uint32_t began = millis();
    IoDeadline deadline(began, io_timeout_ms);
    while (done < size && !deadline.expired(millis())) {
        PollFD pending = {fd, short(sending ? 2 : 1), 0};
        int result = poll(&pending, 1, 25);
        if (result < 0 && *__get_errno_ptr() == 4) {
            continue; // EINTR
        }
        if (result < 0 || pending.revents & 0x60) {
            break;
        }
        if (!result) {
            continue;
        }
        result = sending ? send(fd, (uint8_t*)data + done, size - done, 0)
                         : recv(fd, (uint8_t*)data + done, size - done, 0);
        if (result < 0 && (*__get_errno_ptr() == 4 || *__get_errno_ptr() == 11)) {
            continue; // EINTR/EAGAIN on QNX
        }
        if (result <= 0) {
            break;
        }
        done += unsigned(result);
        deadline.progress(millis());
    }
    unsigned elapsed = millis() - began;
    if (done != size || elapsed >= 500) {
        printf(
            "[AA cluster] local_io direction=%s bytes=%u/%u elapsed_ms=%u complete=%u errno=%d\n",
            sending ? "send" : "receive", done, size, elapsed, unsigned(done == size),
            *__get_errno_ptr());
    }
    return done == size;
}

// Return a connected, nonblocking socket only after the player handshake.
static int connect_decoder(bool& guidance_capable) {
    int fd = socket(2, 1, 0);
    if (fd < 0) {
        return -1;
    }
    struct {
        uint8_t length, family;
        uint16_t port;
        uint32_t address;
        uint8_t pad[8];
    } loopback = {16, 2, uint16_t((Port >> 8) | (Port << 8)), 0x0100007f, {}};
    // Loopback connect is immediate; no Ethernet destination is used.
    if (connect(fd, &loopback, sizeof(loopback)) < 0) {
        close(fd);
        return -1;
    }
    if (fcntl(fd, 4, fcntl(fd, 3, 0) | 0x80) < 0) {
        close(fd);
        return -1;
    }
    uint8_t hello[8];
    if (!transfer(fd, hello, 8, false) || be32(hello) != 0x41435031 || be32(hello + 4) != 1) {
        close(fd);
        return -1;
    }
    guidance_capable = false;
    return fd;
}

static bool send_frame(int fd, const EncodedQueue::Item& item, unsigned current) {
    uint8_t packet_header[HeaderSize];
    header(packet_header, Video, current, item.len, item.pts);
    unsigned first = QueueBytes - item.offset;
    if (first > item.len) {
        first = item.len;
    }
    bool ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
              transfer(fd, queue.data(item.offset), first, true) &&
              (first == item.len || transfer(fd, queue.data(0), item.len - first, true));
    // Return a phone credit only after this complete access unit
    // reached the decoder socket. The session thread alone sends
    // AA/TLS messages; this worker publishes epoch-tagged credits.
    if (ok && acknowledge) {
        ok = credits.publish(item.epoch);
    }
    return ok;
}

static void* worker(void*) {
    int fd = -1;
    bool guidance_capable = false;
    unsigned sent_guidance = 0;
    unsigned sent_state = ~0u;
    uint32_t retry = 0;
    // Who has the picture (picture_priority.hpp), and the media card / temperatures state (this worker only).
    priority::Owner shown = priority::Map, logged_want = priority::Map;
    priority::Hold oem_hold, third_hold;
    bool card_on = false, card_drop = false, temps_on = false, temps_f = false, card_first = false, third_seen = false;
    std::string third_who;
    unsigned card_drop_epoch = 0;
    uint32_t card_gap_since = 0;   // card shown, but the feed says "not playing" since then (0 = no gap)
    unsigned card_style = 1, card_sent_version = ~0u, card_sent_style = 0, temps_sent_version = ~0u;
    bool temps_sent_f = false;
    uint32_t card_checked = 0, scan_checked = 0, card_last_sent = 0, card_sent_art = 0, temps_last_sent = 0;
    card_buffer = (uint8_t*)malloc(MaxCardPayload);
    const char* path = video_environment("NBT_CLUSTER_SERVICE", "NBT_G30_CLUSTER_SERVICE");
    bool legacy = path && *path;
    // The player sits next to the daemon: /opt/aa on a hand install, the app folder on an NBTApps install.
    const nbt::FilePath default_player = nbt::appFile("kombi-player");
    if (!legacy) {
        path = video_environment("NBT_CLUSTER_PLAYER", "NBT_G30_CLUSTER_PLAYER");
        if (!path || !*path) path = default_player.c_str();
    }
    const char* external = video_environment("NBT_CLUSTER_EXTERNAL_PLAYER", "NBT_G30_CLUSTER_EXTERNAL_PLAYER");
    PlayerService service(path, legacy, external && !strcmp(external, "1"));
    unsigned transport = 0;
    for (;;) {
        const unsigned desired = load(&wanted);
        if (transport && desired && desired != transport) {
            if (fd >= 0) { close(fd); fd = -1; }
            store(&connected, 0);
            store(&resync_flag, 1);
            service.stop();
            guidance_owner().release();
            if (service.running()) continue;
        }
        if (desired) transport = desired;
        if (!service.tick(load(&session_live), desired != 0, millis())) {
            guidance_owner().release();
            if (fd >= 0) {
                store(&connected, 0);
                close(fd);
                fd = -1;
            }
            queue.discard();
            usleep(20000);
            continue;
        }
        if (fd < 0) {
            // Old compressed packets must not survive decoder disconnection.
            queue.discard();
            if (int32_t(millis() - retry) < 0) {
                usleep(20000);
                continue;
            }
            retry = millis() + 1000;
            fd = connect_decoder(guidance_capable);
            if (fd < 0) {
                continue;
            }
            sent_state = ~0u;
            card_sent_art = 0;                 // a new player has no art yet
            card_sent_version = ~0u;
            temps_sent_version = ~0u;
            store(&connected, 1);
            printf("[AA cluster] decoder connected on loopback:%u\n", Port);
        }
        bool ok = true;
        if (!guidance_capable) {
            PollFD pending = {fd, 1, 0};
            if (poll(&pending, 1, 0) > 0 && (pending.revents & 1)) {
                uint8_t byte;
                guidance_capable = recv(fd, &byte, 1, 0) == 1 && byte == GuidanceCapability;
            }
        }
        unsigned current = load(&state);
        uint8_t packet_header[HeaderSize];
        const uint32_t now = millis();
        // The settings once a second, the cluster display's windows every 2 s.
        if (!card_checked || uint32_t(now - card_checked) >= 1000) {
            card_checked = now;
            card_on = card_setting(&card_style);
            temps_on = nbt::car::kombiTempsSetting(&temps_f);
            card_first = card_first_setting();
        }
        if (!scan_checked || uint32_t(now - scan_checked) >= 2000) {
            scan_checked = now;
            std::string who;
            third_seen = (current & 1) &&
                         priority::scan_cluster_windows("/dev/screen", unsigned(nbt::cluster::VideoProfile::ScreenDisplayId),
                                                        nbt::cluster::VideoProfile::windowId(),
                                                        nbt::cluster::VideoProfile::factoryWindowId(),
                                                        getenv("NBT_KOMBI_IGNORE_WINDOWS"), who);
            if (third_seen && who != third_who)
                printf("[AA cluster] another program draws on the cluster: window %s\n", who.c_str());
            third_who = third_seen ? who : std::string();
        }
        // Who should have the picture now.
        const bool oem = oem_hold.update(load(&oem_active) != 0, now);
        const bool third = third_hold.update(third_seen, now);
        bool route = false, playing = false;
        pthread_mutex_lock(&card_feed.mu);
        route = card_feed.guidance;
        playing = card_feed.state == 2 && card_feed.title[0];
        pthread_mutex_unlock(&card_feed.mu);
        // A track change reports "stopped" for a few ms before "playing": keep the card through gaps under 2 s, or
        // every skip would bring the map back for a moment.
        if (playing) card_gap_since = 0;
        else if (shown == priority::Media && card_gap_holds(now, card_gap_since, 2000)) playing = true;
        const MapProfile profile = static_cast<MapProfile>((current >> 1) & 7u);
        const bool live = (current & 1) && !nbt::cluster::mostMap(profile);
        priority::Inputs in = {oem, third, temps_on, route, card_on && card_buffer && playing, card_first};
        const priority::Owner want = live ? priority::pick(in) : priority::Map;
        if (want != logged_want) {
            printf("[AA cluster] cluster picture: %s (factory navigation %s, other program %s, temperatures %s, route %s, "
                   "music %s, media before navigation %s)\n", priority::owner_name(want), oem ? "yes" : "no",
                   third ? "yes" : "no", temps_on ? "on" : "off", route ? "yes" : "no", in.media ? "yes" : "no",
                   card_first ? "on" : "off");
            logged_want = want;
        }
        const bool own = want == priority::Diagnostics || want == priority::Media;
        const bool own_shown = shown == priority::Diagnostics || shown == priority::Media;
        if (want == priority::StepBack) {
            // Step back: the player stops, which lets go of the Guidance graph and the picture. The phone's frames are
            // still acknowledged, so its stream keeps running for when the cluster is ours again.
            if (shown != priority::StepBack) {
                if (oem) printf("[AA cluster] stepping back: the factory navigation has the cluster\n");
                else printf("[AA cluster] stepping back: another program draws on the cluster (window %s)\n",
                            third_who.empty() ? "gone, waiting 3 s" : third_who.c_str());
                // Record a factory takeover before Stop so cleanup cannot
                // cancel the car's new route. This refers to the previous
                // player epoch, even if a keyframe reset just arrived.
                if (oem && guidance_capable && sent_state != ~0u && (sent_state & 1)) {
                    header(packet_header, Guidance, sent_state, 0, YieldToFactory);
                    ok = transfer(fd, packet_header, HeaderSize, true);
                }
                shown = priority::StepBack;
                card_drop = false;
                sent_state = ~0u;
            }
            if (current != sent_state) {
                header(packet_header, Stop, current, 0, 0);
                ok = ok && transfer(fd, packet_header, sizeof(packet_header), true);
                if (!(current & 1)) guidance_owner().release();
                sent_state = current;
                sent_guidance = 0;
            }
        } else {
            if (shown == priority::StepBack) {
                // Back from a step back: the player starts again (Reset below); the map then needs a keyframe.
                printf("[AA cluster] the cluster is free again: %s\n", priority::owner_name(want));
                shown = priority::Map;
                sent_state = ~0u;
                if ((current & 1) && !own) {
                    card_drop = true;
                    card_drop_epoch = current;
                    store(&resync_flag, 1);
                }
            }
            if (current != sent_state) {
                header(packet_header, current & 1 ? Reset : Stop, current, 0, current & 1 ? profile : 0);
                ok = transfer(fd, packet_header, sizeof(packet_header), true);
                if (!(current & 1)) guidance_owner().release();
                sent_state = current;
                sent_guidance = 0;
            }
            // The navigation picture alone carries a native turn. Clear a previous
            // turn before showing temperatures or a higher-priority media card.
            if (ok && guidance_capable && live && profile == MapJ29) {
                const unsigned guidance = want == priority::Navigation ? guidance_owner().turn() : 0;
                if (guidance != sent_guidance) {
                    header(packet_header, Guidance, current, 0, guidance);
                    ok = transfer(fd, packet_header, HeaderSize, true);
                    sent_guidance = guidance;
                }
            }
            if (own_shown && !own) {
                const char* what = shown == priority::Diagnostics ? "temperatures" : "media card";
                card_gap_since = 0;
                if (current & 1) {
                    // The stream runs on: the map needs a keyframe, which the router asks for (focus off/on).
                    card_drop = true;              // until the router starts the new stream (a new epoch)
                    card_drop_epoch = current;
                    store(&resync_flag, 1);
                    printf("[AA cluster] %s off: the map comes back with the phone's next keyframe\n", what);
                } else {
                    // The cluster stream itself stopped: its next start begins at a keyframe anyway. Asking for one
                    // here made the router cycle the focus, which stopped the stream again, every 10 s (map flashing).
                    printf("[AA cluster] %s off: the cluster stream stopped (no keyframe request)\n", what);
                }
            }
            if (own && shown != want) {
                if (want == priority::Media)
                    printf("[AA cluster] media card on (style %s): music plays%s\n", card_style == 2 ? "square art" : "minimal",
                           route ? " (before navigation)" : " and no route is up");
                else
                    printf("[AA cluster] temperatures on (%s)\n", temps_f ? "F" : "C");
                card_sent_version = ~0u;
                temps_sent_version = ~0u;
            }
            shown = want;
        }
        if (card_drop && current != card_drop_epoch) card_drop = false;
        if (ok && (want == priority::StepBack || (card_drop && !own))) {
            // Frames of the old stream reference pictures the player never decoded (or it is stopped): acknowledge,
            // do not send.
            const EncodedQueue::Item* stale = queue.front();
            if (stale) {
                if (stale->epoch == current && acknowledge) ok = credits.publish(stale->epoch);
                queue.pop();
                continue;
            }
        }
        if (ok && want == priority::Diagnostics) {
            pthread_mutex_lock(&temps_feed.mu);
            const unsigned version = temps_feed.version;
            const int oil = temps_feed.oil, coolant = temps_feed.coolant, outside = temps_feed.outside;
            pthread_mutex_unlock(&temps_feed.mu);
            if (version != temps_sent_version || temps_f != temps_sent_f || uint32_t(now - temps_last_sent) >= 1000) {
                uint8_t payload[TempsPayloadSize];
                temps_payload(payload, temps_f, oil, coolant, outside);
                guidance_owner().claim();
                header(packet_header, Temps, current, TempsPayloadSize, 0);
                ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
                     transfer(fd, payload, TempsPayloadSize, true);
                temps_sent_version = version;
                temps_sent_f = temps_f;
                temps_last_sent = now;
            }
        }
        if (ok && want == priority::Media) {
            unsigned length = 0;
            pthread_mutex_lock(&card_feed.mu);
            if (card_feed.version != card_sent_version || card_style != card_sent_style ||
                uint32_t(now - card_last_sent) >= 1000) {
                unsigned position = card_feed.position_s * 1000u;
                if (card_feed.updated) {   // playing: it moves on between updates (updated is millis() | 1: may be 1 ahead)
                    const int32_t ahead = int32_t(now - card_feed.updated);
                    if (ahead > 0) position += unsigned(ahead);
                }
                const bool send_art = card_feed.art_id && card_feed.art_id != card_sent_art;
                length = card_payload(card_buffer, MaxCardPayload, card_style, position, card_feed.duration_s * 1000u,
                                      card_feed.title, card_feed.artist, card_feed.album, card_feed.art_id,
                                      send_art ? card_feed.art : 0, send_art ? card_feed.art_size : 0);
                if (length && send_art) card_sent_art = card_feed.art_id;
                card_sent_version = card_feed.version;
                card_sent_style = card_style;
            }
            pthread_mutex_unlock(&card_feed.mu);
            if (length) {
                guidance_owner().claim();
                card_last_sent = now;
                header(packet_header, Card, current, length, 0);
                ok = transfer(fd, packet_header, sizeof(packet_header), true) &&
                     transfer(fd, card_buffer, length, true);
            }
        }
        if (ok && own) {
            // The phone's map frames: acknowledged (its stream keeps running), not drawn.
            const EncodedQueue::Item* dropped = queue.front();
            if (dropped) {
                if (dropped->epoch == current && acknowledge) ok = credits.publish(dropped->epoch);
                queue.pop();
                continue;
            }
        }
        const EncodedQueue::Item* item = own || want == priority::StepBack ? 0 : queue.front();
        if (ok && item) {
            const EncodedQueue::Item& frame = *item;
            if (frame.epoch == current && (current & 1)) {
                guidance_owner().claim();
                ok = send_frame(fd, frame, current);
            }
            // Stale epochs are discarded without returning a phone credit.
            queue.pop();
        } else if (ok) {
            // Detect EOF while idle, including after the bounded player exits.
            PollFD pending = {fd, 1, 0};
            int result = poll(&pending, 1, 10);
            if (result < 0 || pending.revents & 0x60) {
                ok = false;
            }
            if (result > 0 && pending.revents & 1) {
                uint8_t byte;
                ok = recv(fd, &byte, 1, 0) > 0;
                if (ok && byte == GuidanceCapability) guidance_capable = true;
            }
        }
        if (!ok) {
            guidance_owner().release();
            store(&connected, 0);
            store(&resync_flag, 1);
            close(fd);
            fd = -1;
            printf("[AA cluster] decoder disconnected; main video unaffected\n");
            // Stop the old cleanup owner before another helper can acquire its
            // lease. Retrying the socket alone cannot revive an exited player.
            service.disconnected();
        }
    }
    return 0;
}
} // namespace

extern "C" void idriver_cluster_configure_acks(ClusterAck callback) {
    if (!acknowledge) {
        acknowledge = callback;
    }
}

extern "C" unsigned idriver_cluster_ack_window() {
    return router.enabled && acknowledge ? 4 : 0;
}

extern "C" void idriver_cluster_tick(void* session) {
    if (!router.enabled) {
        return;
    }
    uint32_t now = millis();
    if (!setting_checked || uint32_t(now - setting_checked) >= 250) {
        setting_checked = now;
        const MapProfile choice = requested_map(load(&route_active) != 0);
        if (choice != map_profile) {
            // Release the old Guidance owner and request a fresh keyframe,
            // including when switching directly between two enabled profiles.
            router.allow(session, false);
            map_profile = choice;
            store(&wanted, nbt::cluster::mostMap(choice) ? 2u : unsigned(choice != MapOff));
            router.allow(session, choice != MapOff);
        }
    }
    router.tick(session);
}

extern "C" void idriver_cluster_drain_acks(void* session) {
    if (!router.enabled || !acknowledge) {
        return;
    }
    unsigned count = credits.take(load(&state));
    while (count--) {
        acknowledge(session, 2);
    }
}

extern "C" void idriver_cluster_init(ClusterSetup setup, ClusterFocus focus) {
    map_profile = requested_map(load(&route_active) != 0);
    router.allowed = map_profile != MapOff;
    store(&wanted, nbt::cluster::mostMap(map_profile) ? 2u : unsigned(router.allowed));
    store(&session_live, 1);
    setting_checked = 0;
    if (router.enabled) {
        return;
    }
    const char* timeout =
        video_environment("NBT_CLUSTER_LOCAL_IO_TIMEOUT_MS", "NBT_G30_LOCAL_IO_TIMEOUT_MS");
    if (timeout) {
        int ms = atoi(timeout);
        if (ms >= 500 && ms <= 15000) {
            io_timeout_ms = unsigned(ms);
        }
    }
    router.hooks = {setup, focus, ready, resync, change_state, enqueue, millis};
    pthread_t thread = 0;
    if (pthread_create(&thread, 0, worker, 0)) {
        printf("[AA cluster] worker creation failed\n");
        return;
    }
    pthread_detach(thread);
    router.enabled = true;
    printf("[AA cluster] independent display_id=2 channel=2 enabled; decoder must be ready before "
           "focus\n");
    printf("[AA cluster] local_io_timeout_ms=%u deferred_ack_window=%u\n", io_timeout_ms,
           idriver_cluster_ack_window());
}

extern "C" int idriver_cluster_receive(void* session, unsigned channel, const uint8_t* bytes,
                                       size_t size) {
    if (router.receive(session, channel, bytes, size)) {
        return 1;
    }
    return acknowledge && router.deferred ? 2 : 0;
}

extern "C" void idriver_cluster_end() {
    router.end();
    store(&session_live, 0);
    idriver_cluster_card_guidance(false);
    idriver_cluster_card_media("", "", "", 0, 0, 0);
    idriver_cluster_card_art(0, 0);
}

extern "C" void idriver_cluster_card_media(const char* title, const char* artist, const char* album, unsigned state,
                                           unsigned position_s, unsigned duration_s) {
    pthread_mutex_lock(&card_feed.mu);
    const bool same = !strncmp(card_feed.title, title ? title : "", CardTextMax) &&
                      !strncmp(card_feed.artist, artist ? artist : "", CardTextMax) &&
                      !strncmp(card_feed.album, album ? album : "", CardTextMax) && card_feed.state == state &&
                      card_feed.position_s == position_s && card_feed.duration_s == duration_s;
    if (!same) {
        copy_text(card_feed.title, title);
        copy_text(card_feed.artist, artist);
        copy_text(card_feed.album, album);
        card_feed.state = state;
        card_feed.position_s = position_s;
        card_feed.duration_s = duration_s;
        card_feed.updated = state == 2 ? (millis() | 1u) : 0;
        ++card_feed.version;
    }
    pthread_mutex_unlock(&card_feed.mu);
}

extern "C" void idriver_cluster_card_art(const uint8_t* bytes, size_t size) {
    pthread_mutex_lock(&card_feed.mu);
    if (!bytes || !size || size > 600 * 1024) {
        if (card_feed.art_id) { card_feed.art_id = 0; ++card_feed.version; }
    } else if (size != card_feed.art_size || !card_feed.art || memcmp(card_feed.art, bytes, size)) {
        uint8_t* copy = (uint8_t*)realloc(card_feed.art, size);
        if (copy) {
            memcpy(copy, bytes, size);
            card_feed.art = copy;
            card_feed.art_size = unsigned(size);
            static uint32_t next_id = 0;
            card_feed.art_id = ++next_id ? next_id : ++next_id;
            ++card_feed.version;
        }
    }
    pthread_mutex_unlock(&card_feed.mu);
}

extern "C" void idriver_cluster_card_guidance(bool active) {
    if (!active) guidance_owner().setDirection(0);
    store(&route_active, unsigned(active));
    pthread_mutex_lock(&card_feed.mu);
    if (card_feed.guidance != active) { card_feed.guidance = active; ++card_feed.version; }
    pthread_mutex_unlock(&card_feed.mu);
}

extern "C" const uint8_t* idriver_cluster_manifest(const uint8_t* bytes, size_t size) {
    if (router.enabled && rewrite_cluster_video_layout(bytes, size, manifest, sizeof(manifest))) {
        printf("[AA cluster] SDR cluster=%ux%u H264, no DHU square-display margins\n",
               unsigned(nbt::cluster::VideoProfile::SourceWidth),
               unsigned(nbt::cluster::VideoProfile::SourceHeight));
        return manifest;
    }
    return bytes;
}

extern "C" void idriver_cluster_card_temps(int oil, int coolant, int outside) {
    pthread_mutex_lock(&temps_feed.mu);
    if (temps_feed.oil != oil || temps_feed.coolant != coolant || temps_feed.outside != outside) {
        temps_feed.oil = oil;
        temps_feed.coolant = coolant;
        temps_feed.outside = outside;
        ++temps_feed.version;
    }
    pthread_mutex_unlock(&temps_feed.mu);
}

extern "C" void idriver_cluster_card_oem(bool active) {
    store(&oem_active, active ? 1u : 0u);
}

// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Native cluster session: DisplaySink discovery/handshake and Guidance RPCs.
#pragma once
#include "pip.hpp"
#include "qnx_abi.hpp"
#include "presentation.hpp"
#include "factory_profile.hpp"
#include "cluster/profiles/guidance.hpp"
#include "cluster/j29_graph_template.hpp"
#include "cluster/j29_guidance_reply.hpp"

using namespace kombi::pip::detail;
using nbt::cluster::VideoProfile;

// These process-wide flags belong to the single active native session.
static volatile int interrupted;
static uint32_t end_time;
static bool service_mode;

static void on_signal(int) {
    interrupted = 1;
}

// The owning AA session bounds service lifetime. Individual network operations
// still have deadlines; only standalone trials have a whole-process deadline.
static bool expired() {
    return interrupted || (!service_mode && int32_t(millis() - end_time) >= 0);
}

// QNX poll flags and the sockaddr_in byte layout verified on the car.
enum { PollRead = 1, PollWrite = 2, PollErrorOrHangup = 0x60 };
struct Address {
    uint8_t length, family;
    uint16_t port;
    uint32_t ip;
    uint8_t zero[8];
};

// Endpoint words use the selected target's sockaddr representation.
static const uint32_t ProducerIP = VideoProfile::ProducerIP;
static const uint32_t ClusterIP = VideoProfile::ClusterIP;
enum {
    DisplaySinkPort = VideoProfile::DisplaySinkPort,
    GuidancePort = VideoProfile::GuidancePort,
    SubscriptionRenewalMilliseconds = 10000,
    SubscriptionTtlSeconds = 30,
    CleanupTimeoutMilliseconds = 6000
};
static unsigned discovery_session = 1;
static bool discovery_reboot = true;

// Aggregate initialized by the owner: sockets start at -1, RPC session at 1,
// and remaining state at zero. start() may leave partial resources for close().
struct Control {
    int control, udp, guidance; // DisplaySink TCP, discovery UDP, Guidance TCP.
    unsigned port, rpc_session; // Advertised local TCP port; next Guidance session.
    uint32_t handle, renewed;   // Remote controller handle; last subscription time.

    // At most one Guidance RPC is outstanding. Preserve partial reads across
    // timeout/stop so close() can drain its reply before the cancellation graph.
    unsigned pending_method, pending_session, reply_used, reply_size;
    bool pending_reply, broken_stream;
    uint32_t cleanup_deadline;
    uint8_t reply_bytes[4096];

    enum Sink { UnknownSink, ClusterSink, HudSink, SupraClusterSink };
    Sink selected_sink;
    unsigned selection_events;
    nbt::cluster::MapProfile map_profile;
    unsigned last_reply_size;
    uint8_t last_reply[64];
    bool is_duplicate(const uint8_t* bytes, unsigned size) const {
        return last_reply_size && size == last_reply_size && !memcmp(bytes, last_reply, size);
    }
    bool cluster_selected() const { return selected_sink == ClusterSink || selected_sink == SupraClusterSink; }
    unsigned width() const {
        if (selected_sink == SupraClusterSink) return VideoProfile::SupraWidth;
        return selected_sink == HudSink ? VideoProfile::HudWidth : VideoProfile::ContentWidth;
    }
    unsigned height() const {
        if (selected_sink == SupraClusterSink) return VideoProfile::SupraHeight;
        return selected_sink == HudSink ? VideoProfile::HudHeight : VideoProfile::ContentHeight;
    }

    bool stopped() const {
        return expired();
    }

    void refresh() {
        uint32_t now = millis();
        if (udp >= 0 && uint32_t(now - renewed) >= SubscriptionRenewalMilliseconds) {
            subscribe(udp, port, SubscriptionTtlSeconds);
            renewed = now;
        }
    }

    // Reuse the tested SDK framing, graph and cancellation RPC machinery.
    // The car-specific sink handshake is implemented below.
#define sink_ready reference_sink_ready
#include "native_methods.inc"
#undef sink_ready

    bool sink(bool initial) {
        uint8_t packet[64] = {};
        int message_size = message(control, packet, sizeof(packet), false, initial);
        if (!initial && message_size == SomeIpHeaderBytes && nbt::kombinav::isServerCookie(packet)) {
            return true;
        }

        // DisplaySink.newDisplaySink notification: version 1/1, type 2,
        // return code zero, then scale(double), dimensions(u16/u16), selection.
        if (message_size != 29 || get32(packet) != 0xb0098001 || packet[12] != 1 ||
            packet[13] != 1 || packet[14] != 2 || packet[15]) {
            return false;
        }
        printf("SINK width=%u height=%u selection=%u\n", get16(packet + 24), get16(packet + 26),
               packet[28]);
        fflush(0);
        const bool cluster = get16(packet + 24) == VideoProfile::ContentWidth &&
                             get16(packet + 26) == VideoProfile::ContentHeight &&
                             packet[28] == VideoProfile::SinkSelection;
        const bool hud = get16(packet + 24) == VideoProfile::HudWidth &&
                         get16(packet + 26) == VideoProfile::HudHeight &&
                         packet[28] == VideoProfile::HudSelection;
        const bool supra = get16(packet + 24) == VideoProfile::SupraWidth &&
                           get16(packet + 26) == VideoProfile::SupraHeight &&
                           packet[28] == VideoProfile::SinkSelection;
        const bool mismatch = (cluster && map_profile == nbt::cluster::MapJ29) ||
                              (supra && (map_profile == nbt::cluster::MapG30 ||
                                         map_profile == nbt::cluster::MapRollsHud));
        if (mismatch) {
            printf("REFUSE_SINK map_profile_mismatch\n");
            return false;
        }
        if (!cluster && !hud && !supra) {
            printf("REFUSE_SINK unsupported_geometry_or_selection\n");
            return false;
        }
        selected_sink = supra ? SupraClusterSink : (cluster ? ClusterSink : HudSink);
        ++selection_events;
        uint8_t completion[18] = {};
        put32(completion, 0xb0090001);
        put32(completion + 4, 10);
        put16(completion + 8, 1);
        completion[12] = completion[13] = completion[14] = 1;
        completion[16] = packet[28];
        // Acknowledge the selected destination using the captured factory shape.
        bool ok = transfer(control, completion, sizeof(completion), true);
        printf("SINK_COMPLETION sent=%u\n", unsigned(ok));
        return ok;
    }

    bool connect_sink() {
        // Bind the TCP producer first, then advertise that connection's local
        // port through discovery. A valid sink handshake precedes Guidance.
        control = open_tcp(ClusterIP, DisplaySinkPort);
        if (control < 0) {
            printf("DISPLAY_SINK_CONNECT_FAILED errno=%d\n", *__get_errno_ptr());
            return false;
        }
        Address local = {};
        unsigned address_size = sizeof(local);
        if (getsockname(control, &local, &address_size) < 0) {
            return false;
        }
        port = (local.port >> 8) | ((local.port & 255) << 8);
        udp = socket(2, 2, 0);
        if (udp < 0) {
            return false;
        }
        Address sender = address(ProducerIP, 0);
        if (bind(udp, &sender, sizeof(sender)) < 0) {
            return false;
        }
        subscribe(udp, port, SubscriptionTtlSeconds);
        renewed = millis();
        if (!sink(true)) {
            return false;
        }
        return true;
    }

    bool start_guidance() {
        if (selected_sink == UnknownSink) return false;
        if (guidance >= 0) return true;
        guidance = open_tcp(ClusterIP, GuidancePort);
        if (guidance < 0) {
            printf("GUIDANCE_CONNECT_FAILED errno=%d\n", *__get_errno_ptr());
        }
        // The J29 vector client attaches to the factory controller. Creating it again
        // would reset the graph that other navigation clients are using.
        if (map_profile == nbt::cluster::MapJ29 || selected_sink == SupraClusterSink)
            handle = nbt::cluster::J29Guidance.handle;
        return guidance >= 0 &&
               guidance_start(guidance, handle, rpc_session, nbt::cluster::native_pip::resource());
    }

    bool start() {
        return connect_sink() && start_guidance();
    }

    // Use the last current-maneuver description, as Graph::maneuver does.
    // Never replace the guiding model: it holds the PiP resource reference.
    bool set_turn(unsigned direction) {
        if (guidance < 0 || !handle || selected_sink != SupraClusterSink ||
            map_profile != nbt::cluster::MapJ29) return false;
        for (size_t i = nbt::kombinav::tmpl::phase_b_count; i; --i) {
            const nbt::kombinav::tmpl::Frame& f = nbt::kombinav::tmpl::phase_b[i - 1];
            uint8_t body[512];
            if (f.method != 10 || f.len < 34 || f.len > sizeof(body) ||
                get32(f.body + 4) != 0x0f000000 || f.body[8] != 15 || f.body[21] != 15) continue;
            memcpy(body, f.body, f.len);
            put32(body, handle);
            body[33] = uint8_t(direction);
            return guidance_call(guidance, 10, body, unsigned(f.len), rpc_session++);
        }
        return false;
    }

    bool pump() {
        if (stopped()) {
            return false;
        }
        refresh();
        if (guidance >= 0 && !guidance_heartbeat(guidance)) {
            return false;
        }
        PollFD incoming = {control, PollRead, 0};
        int poll_result = poll(&incoming, 1, 0);
        return poll_result >= 0 && (poll_result == 0 || sink(false));
    }

    bool close_guidance() {
        bool ok = true;
        // A stopped/expired read may have consumed only part of a reply. Finish
        // that exact transaction before sending cancellation on the same TCP
        // stream. Never mistake its late acknowledgement for the Stop reply.
        // Six cancellation calls share this total deadline; each call also
        // has its own one-second budget. Late replies get one second to drain.
        cleanup_deadline = millis() + CleanupTimeoutMilliseconds;
        if (guidance >= 0 && pending_reply) {
            ok = finish_guidance(guidance, millis() + CleanupOperationTimeoutMilliseconds, true,
                                 pending_method == 1 ? &handle : 0);
        }
        ok = ok && !broken_stream;
        if (ok && guidance >= 0 && handle) {
            uint8_t body[512];
            for (unsigned i = 0; i < nbt::kombinav::tmpl::cancel_count; ++i) {
                const nbt::kombinav::tmpl::Frame& frame = nbt::kombinav::tmpl::cancel[i];
                if (frame.len > sizeof(body) || frame.len < 4) {
                    ok = false;
                    break;
                }
                for (unsigned j = 0; j < frame.len; ++j) {
                    body[j] = frame.body[j];
                }
                put32(body, handle);
                if (!guidance_call(guidance, frame.method, body, frame.len, rpc_session++, 0,
                                   true)) {
                    ok = false;
                    break;
                }
            }
        }

        if (guidance >= 0) ::close(guidance);
        guidance = -1;
        printf("GUIDANCE_CLEANUP acknowledged=%u handle=%u\n", unsigned(ok), handle);
        fflush(0);
        handle = 0;
        pending_reply = false;
        // Preserve failed cleanup across a later full close; otherwise that
        // second close could falsely clear the active marker and allow retry.
        broken_stream = !ok;
        pending_method = pending_session = reply_used = reply_size = cleanup_deadline = 0;
        return ok;
    }

    bool close() {
        const bool ok = close_guidance();
        if (udp >= 0 && port) subscribe(udp, port, 0);
        if (udp >= 0) ::close(udp);
        if (control >= 0) ::close(control);
        udp = control = -1;
        selected_sink = UnknownSink;
        last_reply_size = 0;
        return ok;
    }
};

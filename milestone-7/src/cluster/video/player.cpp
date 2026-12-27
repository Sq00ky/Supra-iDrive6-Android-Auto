// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The only component allowed to own the physical PiP session. Control,
// ScreenOutput, the selected resource profile and row-0 metadata preserve the protocol and
// pixel layout verified by the standalone demo in the car.
#include "hardware_decoder.hpp"
#include "protocol.hpp"
#include "sixwb_hud.hpp"
#include "recovery.hpp"
#include "native/screen_output.hpp"
#include "native/control.hpp"
#include "media_card.hpp"
#include "temps_card.hpp"
#ifndef NBT_CLUSTER_HOST_TEST
#include <signal.h>
#include "../video_settings.hpp"
#include "supervisor.hpp"
#endif

using namespace aa_cluster;

namespace {

static bool most_service;

struct Player {
    kombi::pip::screen::ScreenOutput output;
    Control control;
    sixwb::Hud most_hud;
    HardwareDecoder decoder;
    bool active, marked, cancelled, presenting, have_picture, yielding;
    unsigned number, epoch, last_present;
    unsigned direction, applied_direction;
    uint8_t pixels[nbt::cluster::VideoProfile::ContentWidth *
                   nbt::cluster::VideoProfile::ContentHeight * 4];
    card::Art art;            // the media card's decoded album art (media_card.hpp)
    unsigned cards, temps_pictures;

    Player()
        : output{}, control{-1, -1, -1, 0, 1, 0, 0}, active(false), marked(false), cancelled(false),
          presenting(false), have_picture(false), yielding(false), number(0), epoch(0), last_present(0),
          direction(0), applied_direction(0), cards(0), temps_pictures(0) {}

    bool apply_turn() {
        if (!presenting || yielding || direction == applied_direction ||
            control.selected_sink != Control::SupraClusterSink) return true;
        if (!control.set_turn(direction)) return false;
        applied_direction = direction;
        return true;
    }

    void clear_marker(bool cleaned) {
#ifndef NBT_CLUSTER_HOST_TEST
        if (marked && cleaned) {
            unlink(ActiveMarker);
            marked = false;
        }
#endif
    }

    bool stop() {
        bool ok = most_hud.close();
        if (yielding) control.handle = 0; // the factory owns the graph, never cancel it
        yielding = false;
        direction = applied_direction = 0;
        ok = control.close() && ok;
        ok = output.close() && ok;
        decoder.close();
        active = presenting = have_picture = false;
        clear_marker(ok);
        output = {};
        control = {-1, -1, -1, 0, 1, 0, 0};
        return ok;
    }

    bool present_picture() {
        typedef nbt::cluster::VideoProfile Profile;
        const bool hud = control.selected_sink == Control::HudSink;
        // A Rolls-Royce may initially request its instrument panel while the HUD comes up.
        if (control.map_profile == nbt::cluster::MapRollsHud && !hud) return true;
        const unsigned profile = hud ? Profile::MetadataHudMap : Profile::MetadataMap;
        const bool switched = !output.posts || output.metadata_profile != profile ||
                              output.inset_width != control.width();
        output.metadata_profile = profile;
        output.inset_width = control.width();
        output.inset_height = control.height();
        const unsigned began = millis();
        if (!output.present(pixels, (0x5678u + number) & 65535, false)) {
            const int error = *__get_errno_ptr();
            cancelled = interrupted && error == 4;
            printf("%s frames=%u errno=%d interrupted=%d\n",
                   cancelled ? "AA_CLUSTER_PRESENT_CANCELLED" : "AA_CLUSTER_PRESENT_FAILED",
                   number, error, int(interrupted));
            return false;
        }
        if (millis() - began >= 250)
            printf("AA_CLUSTER_SLOW stage=present elapsed_ms=%u\n", millis() - began);
        if (switched) {
            printf("AA_CLUSTER_DESTINATION sink=%s content=%ux%u plane=%u\n", hud ? "hud" : "cluster",
                   control.width(),
                   control.height(), unsigned(!hud));
            fflush(0);
        }
        ++number;
        last_present = millis();
        return true;
    }

    bool pump() {
        if (expired()) return false;
        const Control::Sink previous = control.selected_sink;
        const unsigned events = control.selection_events;
        if (!most_hud.poll(pixels, have_picture, millis())) return false;
        if (active) {
            const unsigned began = millis();
            if (!control.pump()) return false;
            if (millis() - began >= 250)
                printf("AA_CLUSTER_SLOW stage=control elapsed_ms=%u\n", millis() - began);
        }
        // If a fresh hardware picture arrives with a selection, post it only once.
        const int decoded = decoder.poll_picture(pixels);
        if (decoded < 0) return false;
        if (decoded) return decoded_picture(0);
        // A repeated request can be the receiver returning from a temporary
        // warning. Republish a quiet map without rebuilding the factory graph.
        const bool redraw = service_mode && events != control.selection_events &&
                            uint32_t(millis() - last_present) >= 1000;
        return apply_turn() && (!presenting || yielding ||
               (previous == control.selected_sink && !redraw) || present_picture());
    }

    enum ReadResult { ReadComplete, ReadClosed, ReadPlaybackError };

    ReadResult read(int fd, uint8_t* destination, unsigned size) {
        unsigned done = 0;
        // Silence before a packet is allowed. Once a partial packet stalls,
        // enforce the original three-second assembly deadline.
        IoDeadline deadline(millis(), 3000);
        while (done < size && !expired()) {
            if (done && deadline.expired(millis())) {
                printf("AA_CLUSTER_READ_STOP reason=partial_timeout bytes=%u/%u\n", done, size);
                return ReadClosed;
            }
            if (!pump()) {
                printf("AA_CLUSTER_READ_STOP reason=playback bytes=%u/%u\n", done, size);
                return ReadPlaybackError;
            }
            PollFD pollfd = {fd, PollRead, 0};
            int result = poll(&pollfd, 1, most_hud.pollMs());
            if (result < 0 && *__get_errno_ptr() == 4) {
                continue;
            }
            if (result < 0 || pollfd.revents & PollErrorOrHangup) {
                printf("AA_CLUSTER_READ_STOP reason=poll bytes=%u/%u events=%d errno=%d\n", done,
                       size, pollfd.revents, *__get_errno_ptr());
                return ReadClosed;
            }
            if (!result) {
                if (done && deadline.expired(millis())) {
                    printf("AA_CLUSTER_READ_STOP reason=partial_timeout bytes=%u/%u\n", done, size);
                    return ReadClosed;
                }
                continue;
            }
            result = recv(fd, destination + done, size - done, 0);
            if (result < 0 && *__get_errno_ptr() == 4) {
                continue;
            }
            if (result <= 0) {
                printf("AA_CLUSTER_READ_STOP reason=transport bytes=%u/%u rc=%d errno=%d\n", done,
                       size, result, *__get_errno_ptr());
                return ReadClosed;
            }
            // Start the assembly budget at the first byte, not before an
            // arbitrarily long unchanged-map silence.
            if (!done) deadline = IoDeadline(millis(), 3000);
            done += unsigned(result);
            deadline.progress(millis());
        }
        if (done != size) {
            printf("AA_CLUSTER_READ_STOP reason=trial_end bytes=%u/%u\n", done, size);
        }
        return done == size ? ReadComplete : ReadClosed;
    }

    bool start_output() {
#ifndef NBT_CLUSTER_HOST_TEST
        // The arrow renderer uses the same Guidance handle. Its normal
        // worker clears the arrow when the bridge starts sending pictures.
        unsigned wait_started = millis();
        while (access("/dev/shmem/nbt-aad-kombi-nav.shown", F_OK) == 0) {
            if (expired() || millis() - wait_started > 4000) {
                return false;
            }
            usleep(20000);
        }
        int marker = open(ActiveMarker, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (marker < 0) {
            return false;
        }
        char owner[32];
        int owner_size = snprintf(owner, sizeof(owner), "%ld\n", (long)getpid());
        bool saved = write(marker, owner, owner_size) == owner_size;
        close(marker);
        marked = true;
        if (!saved) {
            return false;
        }
#endif
        unsigned began = millis();
        if (!output.inspect(nbt::cluster::VideoProfile::ScreenContextFlags) || !output.create()) {
            printf("AA_CLUSTER_OUTPUT_START_FAILED stage=screen elapsed_ms=%u errno=%d "
                   "interrupted=%d\n",
                   millis() - began, *__get_errno_ptr(), int(interrupted));
            return false;
        }
        printf("AA_CLUSTER_SCREEN_READY elapsed_ms=%u\n", millis() - began);
        fflush(0);
        if (!control.start_guidance()) {
            printf("AA_CLUSTER_OUTPUT_START_FAILED stage=guidance elapsed_ms=%u interrupted=%d\n",
                   millis() - began, int(interrupted));
            return false;
        }
        presenting = true;
        return true;
    }

    bool packet(const uint8_t* packet_header, const uint8_t* payload, bool backlog) {
        const unsigned kind = be32(packet_header + 4);
        const unsigned packet_epoch = be32(packet_header + 8);
        const unsigned payload_size = be32(packet_header + 12);
        if (kind == Stop) {
            epoch = packet_epoch;
            return stop();
        }
        if (kind == Reset) {
            if (!stop()) {
                return false;
            }
            const uint64_t choice = be64(packet_header + 16);
            if (!nbt::cluster::activeMapProfile(choice)) return false;
            control.map_profile = static_cast<nbt::cluster::MapProfile>(choice);
            if (service_mode && most_service != nbt::cluster::mostMap(control.map_profile)) return false;
            epoch = packet_epoch;
            return decoder.open() && (!nbt::cluster::mostMap(control.map_profile) ||
                                      most_hud.open(control.map_profile));
        }
        if (packet_epoch != epoch) {
            printf("AA_CLUSTER_EPOCH_ERROR received=%u expected=%u\n", packet_epoch, epoch);
            return false;
        }
        if (kind == Guidance) {
            if (nbt::cluster::mostMap(control.map_profile)) return false;
            const uint64_t value = be64(packet_header + 16);
            const bool factory = value == YieldToFactory;
            if (!factory && (!valid_turn(value) || (value && control.map_profile != nbt::cluster::MapJ29)))
                return false;
            direction = factory ? 0 : unsigned(value);
            if (factory == yielding) return apply_turn();
            yielding = factory;
            applied_direction = 0;
            printf("AA_CLUSTER_FACTORY active=%u\n", unsigned(factory));
            if (factory || !have_picture) return true;
            if (presenting && !control.guidance_start(control.guidance, control.handle,
                    control.rpc_session, nbt::cluster::native_pip::resource())) return false;
            return decoded_picture(0);
        }
        if (kind == Card) return card_picture(payload, payload_size);
        if (kind == Temps) return temps_picture(payload, payload_size);
        // Decode every reference frame while draining backlog, but limit
        // presentation work to one frame per 200 ms until caught up.
        bool present = !have_picture || !backlog || millis() - last_present >= 200;
        const unsigned decode_began = millis();
        int status =
            decoder.decode(payload, payload_size, be64(packet_header + 16), pixels, present);
        if (millis() - decode_began >= 250)
            printf("AA_CLUSTER_SLOW stage=decode elapsed_ms=%u bytes=%u\n",
                   millis() - decode_began, payload_size);
        if (status < 0) {
            printf("AA_CLUSTER_DECODE_ERROR await_new_IDR\n");
            return false;
        }
        if (!status) {
            return true;
        }
        return decoded_picture(be64(packet_header + 16));
    }

    // The media card instead of the map: nbt-aad stops sending the phone's map while it sends cards, and starts a
    // new stream (Reset, then an IDR) when the map comes back.
    bool card_picture(const uint8_t* payload, unsigned size) {
        typedef nbt::cluster::VideoProfile P;
        CardFields f;
        if (!parse_card(payload, size, f)) {
            printf("AA_CLUSTER_CARD_INVALID bytes=%u\n", size);
            return true;                                  // skipped, never fatal
        }
        if (!f.art_id) art.clear();
        else if (f.art_size && f.art_id != art.id) {
            const unsigned began = millis();
            const bool ok = art.load(f.art, f.art_size, f.art_id);
            printf("AA_CLUSTER_CARD_ART id=%u bytes=%u decoded=%d elapsed_ms=%u\n", unsigned(f.art_id), f.art_size,
                   int(ok), millis() - began);
        }
        card::Info info;
        info.style = f.style;
        info.position_ms = f.position_ms;
        info.duration_ms = f.duration_ms;
        memcpy(info.title, f.title, sizeof(f.title));
        memcpy(info.artist, f.artist, sizeof(f.artist));
        memcpy(info.album, f.album, sizeof(f.album));
        memset(pixels, 0, sizeof(pixels));
        card::render(info, art.valid && art.id == f.art_id ? &art : 0, pixels + P::PaddingX * 4, P::ContentWidth * 4);
        for (unsigned i = 0; i < P::ContentWidth * P::ContentHeight; ++i) pixels[i * 4 + 3] = 255;
        if (!cards++) printf("AA_CLUSTER_CARD style=%u art=%u\n", f.style, unsigned(art.valid));
        return decoded_picture(0);
    }

    // The temperatures page instead of the map (temps_card.hpp): drawn and shown like the media card.
    bool temps_picture(const uint8_t* payload, unsigned size) {
        typedef nbt::cluster::VideoProfile P;
        TempsFields f;
        if (!parse_temps(payload, size, f)) {
            printf("AA_CLUSTER_TEMPS_INVALID bytes=%u\n", size);
            return true;                                  // skipped, never fatal
        }
        temps::Info info;
        info.fahrenheit = f.fahrenheit;
        info.oil = f.oil;
        info.coolant = f.coolant;
        info.outside = f.outside;
        memset(pixels, 0, sizeof(pixels));
        temps::render(info, pixels + P::PaddingX * 4, P::ContentWidth * 4);
        for (unsigned i = 0; i < P::ContentWidth * P::ContentHeight; ++i) pixels[i * 4 + 3] = 255;
        if (!temps_pictures++) printf("AA_CLUSTER_TEMPS unit=%c\n", f.fahrenheit ? 'F' : 'C');
        return decoded_picture(0);
    }

    bool decoded_picture(uint64_t pts) {
        have_picture = true;
        if (yielding) return true;
        if (nbt::cluster::mostMap(control.map_profile)) {
            last_present = millis();
            most_hud.changed();
            return most_hud.poll(pixels, true, millis());
        }
        if (!active) {
            if (!control.connect_sink()) return false;
            active = true;
        }
        if (!presenting && !start_output()) return false;
        if (!apply_turn()) return false;
        if (!present_picture()) return false;
        if (number == 1 || number % 30 == 0) {
            printf("AA_CLUSTER_POST frames=%u pts=%llu source=%ux%u content=%ux%u\n", number,
                   (unsigned long long)pts,
                   unsigned(nbt::cluster::VideoProfile::SourceWidth),
                   unsigned(nbt::cluster::VideoProfile::SourceHeight),
                   control.width(),
                   control.height());
            fflush(0);
        }
        return true;
    }
};
} // namespace

extern "C" int demo_main() {
    signal(1, on_signal);
    signal(2, on_signal);
    signal(15, on_signal);
    signal(13, (void (*)(int))1); // SIGPIPE cannot prevent normal cleanup.
    end_time = millis() + 65000;
    Player* player = new Player;
    uint8_t* payload = (uint8_t*)malloc(MaxCardPayload);   // >= MaxPayload
    int server = socket(2, 1, 0), client = -1, result = 1;
    Address local = {
        16, 2, uint16_t((aa_cluster::Port >> 8) | (aa_cluster::Port << 8)), 0x0100007f, {}};
    if (!payload || server < 0 || bind(server, &local, sizeof(local)) < 0 ||
        listen(server, 1) < 0) {
        goto done;
    }
    printf("AA_CLUSTER_READY loopback_port=%u deadline_seconds=%u\n", aa_cluster::Port,
           service_mode ? 0 : 65);
    fflush(0);
    while (!expired()) {
        PollFD pending_connection = {server, PollRead, 0};
        int poll_result = poll(&pending_connection, 1, 100);
        if (poll_result < 0 || pending_connection.revents & PollErrorOrHangup) {
            goto done;
        }
        if (poll_result > 0) {
            client = accept(server, 0, 0);
            break;
        }
    }
    if (client < 0) {
        goto done;
    }
    {
        uint8_t hello[9];
        aa_cluster::put32(hello, 0x41435031);
        aa_cluster::put32(hello + 4, 1);
        hello[8] = GuidanceCapability;
        const int length = service_mode ? 9 : 8;
        if (send(client, hello, length, 0) != length) {
            goto done;
        }
        uint8_t packet_header[HeaderSize];
        while (!expired()) {
            Player::ReadResult header_result = player->read(client, packet_header, sizeof(packet_header));
            if (header_result == Player::ReadClosed) break;
            if (header_result == Player::ReadPlaybackError) {
                if (player->cancelled || expired()) result = 0;
                goto done;
            }
            if (!valid_header(packet_header)) {
                printf("AA_CLUSTER_INVALID_HEADER\n");
                goto done;
            }
            unsigned payload_size = be32(packet_header + 12);
            if (payload_size && player->read(client, payload, payload_size) != Player::ReadComplete) {
                if (player->cancelled || expired()) {
                    result = 0;
                }
                goto done;
            }
            PollFD pending = {client, PollRead, 0};
            bool backlog = poll(&pending, 1, 0) > 0 && (pending.revents & PollRead);
            if (!player->packet(packet_header, payload, backlog)) {
                if (player->cancelled) {
                    result = 0;
                }
                goto done;
            }
        }
        result = 0;
    }
done:
    // All exits share PiP cleanup, including signal interruption and partial setup.
    if (client >= 0) {
        close(client);
    }
    if (server >= 0) {
        close(server);
    }
    if (!player->stop()) {
        result = 3;
    }
    printf("AA_CLUSTER_DONE status=%d frames=%u unchanged=%u coalesced=%u\n", result,
           player->number, player->decoder.unchanged(), player->decoder.coalesced());
    fflush(0);
    delete player;
    free(payload);
    return result;
}

#ifndef NBT_CLUSTER_HOST_TEST
int main(int argc, char** argv) {
    setvbuf(stdout, 0, _IOLBF, 0);
    setvbuf(stderr, 0, _IONBF, 0);
    if (argc == 3 && !strcmp(argv[1], "--cleanup-renderer"))
        return HardwareDecoder::cleanup_owner(argv[2]);
    if (argc == 3 && !strcmp(argv[1], "--supervise")) {
        return supervise_player(argv[0], argv[2]);
    }
    if (argc == 2 && !strcmp(argv[1], "--inspect")) {
        kombi::pip::screen::ScreenOutput output = {};
        bool ok = output.inspect();
        bool closed = output.close();
        if (ok && closed) {
            printf("SCREEN_INSPECT_OK secondary=%ux%u\n",
                   unsigned(nbt::cluster::VideoProfile::BackingWidth),
                   unsigned(nbt::cluster::VideoProfile::BackingHeight));
        }
        return ok && closed ? 0 : 1;
    }
    if (argc == 2 && (!strcmp(argv[1], "--service") || !strcmp(argv[1], "--most-service"))) {
        most_service = !strcmp(argv[1], "--most-service");
        service_mode = true;
    } else if (argc != 1) {
        return 2;
    }
    return demo_main();
}
#endif

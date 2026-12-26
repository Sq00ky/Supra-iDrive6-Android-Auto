// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_SPOTIFY_HUD_HPP
#define CLUSTER_SPOTIFY_HUD_HPP

#include <stdint.h>
#include <string>
#include <vector>

namespace nbt {
namespace fkombi {

// From the optional phone helper (tools/spotify_hud). No Spotify credentials or URIs on the car.
struct Playlist {
    std::string nonce, generation, artist;
    std::vector<std::string> titles;
    unsigned current;
    uint32_t requested;
    Playlist() : current(0), requested(0) {}
    bool fresh(uint32_t now) const {
        return !generation.empty() && (uint32_t)(now - requested) < 4500;
    }
};

// Only the MOST list worker touches the socket. It is connected to the wireless AA peer, never a listener.
class SpotifyHud {
public:
    enum { kPort = 52831, kPollMs = 2000, kMaxTracks = 101, kMaxPacket = 10100 };
    explicit SpotifyHud(const char* psk);
    ~SpotifyHud();
    bool enabled() const { return !key_.empty(); }
    // Nonblocking. True = replace the last snapshot (including an explicit EMPTY). Address in network order.
    bool poll(uint32_t address, uint32_t now, Playlist& out);
    bool play(const Playlist& list, unsigned index, uint32_t now);
private:
    SpotifyHud(const SpotifyHud&);
    SpotifyHud& operator=(const SpotifyHud&);
    void disconnect();
    bool sendBody(const std::string& body);
    int fd_;
    uint32_t peer_, lastPoll_;
    std::string key_, pending_;
};

} // namespace fkombi
} // namespace nbt
#endif

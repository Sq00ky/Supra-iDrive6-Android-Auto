// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/spotify_hud.hpp"

#include <fcntl.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <openssl/crypto.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

namespace nbt {
namespace fkombi {
namespace {

const char kHex[] = "0123456789abcdef";
enum { kMacBytes = 32 };

bool hexToken(const std::string& s, size_t length) {
    return s.size() == length && s.find_first_not_of(kHex) == std::string::npos;
}

bool sign(const std::string& key, const std::string& body, unsigned char* mac) {
    unsigned n = 0;
    return HMAC(EVP_sha256(), key.data(), (int)key.size(), (const unsigned char*)body.data(),
                body.size(), mac, &n) && n == kMacBytes;
}

// LIST nonce generation current\nartist\ntitle0\ntitle1\n... . Only a complete, bounded snapshot is usable.
bool parseList(const std::string& body, const std::string& nonce, Playlist& list) {
    if (body == "EMPTY " + nonce + "\n") return true;
    const std::string prefix = "LIST " + nonce + " ";
    if (body.compare(0, prefix.size(), prefix) != 0) return false;
    size_t pos = prefix.size();
    list.generation = body.substr(pos, 32);
    if (!hexToken(list.generation, 32) || body.size() <= pos + 33 || body[pos + 32] != ' ') return false;
    pos += 33;
    const size_t end = body.find('\n', pos);
    if (end == std::string::npos || end == pos || end - pos > 3) return false;
    for (; pos < end; ++pos) {
        if (body[pos] < '0' || body[pos] > '9') return false;
        list.current = 10 * list.current + body[pos] - '0';
    }
    ++pos;
    while (pos < body.size()) {
        const size_t e = body.find('\n', pos);
        if (e == std::string::npos || e == pos || e - pos > 96) return false;
        for (size_t i = pos; i < e; ++i)
            if ((unsigned char)body[i] < 0x20 || body[i] == 0x7f) return false;
        if (list.artist.empty()) list.artist = body.substr(pos, e - pos);
        else if (list.titles.size() < SpotifyHud::kMaxTracks) list.titles.push_back(body.substr(pos, e - pos));
        else return false;
        pos = e + 1;
    }
    return list.titles.size() >= 2 && list.current < list.titles.size();
}

} // namespace

SpotifyHud::SpotifyHud(const char* psk) : fd_(-1), peer_(0), lastPoll_(0) {
    if (!psk || !*psk) return;
    if (!hexToken(psk, 64)) {
        printf("[FKombiList] Spotify helper off: expected 64 lowercase hex digits for NBT_SPOTIFY_PSK\n");
        return;
    }
    for (unsigned i = 0; i < 64; i += 2)
        key_ += (char)(16 * (strchr(kHex, psk[i]) - kHex) + (strchr(kHex, psk[i+1]) - kHex));
}

SpotifyHud::~SpotifyHud() { disconnect(); }

void SpotifyHud::disconnect() {
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    pending_.clear();
    peer_ = 0;
}

bool SpotifyHud::sendBody(const std::string& body) {
    unsigned char mac[kMacBytes];
    if (!sign(key_, body, mac)) return false;
    const std::string packet = std::string((const char*)mac, sizeof(mac)) + body;
    return send(fd_, packet.data(), packet.size(), 0) == (ssize_t)packet.size();
}

bool SpotifyHud::poll(uint32_t address, uint32_t now, Playlist& out) {
    if (!enabled()) return false;
    if (address != peer_) {
        disconnect();
        peer_ = address;
        lastPoll_ = now - kPollMs;
    }
    if (!address) return false;
    if ((uint32_t)(now - lastPoll_) >= kPollMs) {
        lastPoll_ = now;
        pending_.clear();
        if (fd_ < 0) {
            const int fd = socket(AF_INET, SOCK_DGRAM, 0);
            if (fd < 0) return false;
            sockaddr_in peer;
            memset(&peer, 0, sizeof(peer));
            peer.sin_family = AF_INET;
            peer.sin_addr.s_addr = address;
            peer.sin_port = htons(kPort);
            if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 || connect(fd, (sockaddr*)&peer, sizeof(peer)) < 0) {
                close(fd);
                return false;
            }
            fd_ = fd;
        }
        unsigned char random[16];
        if (RAND_bytes(random, sizeof(random)) != 1) return false;
        for (size_t i = 0; i < sizeof(random); ++i) {
            pending_ += kHex[random[i] >> 4];
            pending_ += kHex[random[i] & 15];
        }
        if (!sendBody("GET " + pending_ + "\n")) pending_.clear();
    }
    if (pending_.empty()) return false;
    // One packet per worker tick. A duplicate, a late reply or a malformed packet cannot extend freshness.
    char packet[kMaxPacket + 1];
    const ssize_t n = recv(fd_, packet, sizeof(packet), 0);
    if (n <= kMacBytes || n > kMaxPacket) return false;
    const std::string body(packet + kMacBytes, n - kMacBytes);
    unsigned char mac[kMacBytes];
    if (!sign(key_, body, mac) || CRYPTO_memcmp(packet, mac, kMacBytes) != 0) return false;
    Playlist list;
    if (!parseList(body, pending_, list)) return false;
    list.nonce = pending_;
    list.requested = lastPoll_;
    pending_.clear();
    out = list;
    return true;
}

bool SpotifyHud::play(const Playlist& list, unsigned index, uint32_t now) {
    if (fd_ < 0 || !list.fresh(now) || index >= list.titles.size() || index == list.current) return false;
    char number[12];
    snprintf(number, sizeof(number), "%u", index);
    return sendBody("PLAY " + list.nonce + " " + list.generation + " " + number + "\n");
}

} // namespace fkombi
} // namespace nbt

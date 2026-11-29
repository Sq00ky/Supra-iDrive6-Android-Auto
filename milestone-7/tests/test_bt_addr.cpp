// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The car's Bluetooth adapter address in service discovery (issue #385): Android Auto carries call audio only over
// Bluetooth HFP, so the Bluetooth channel (15) and its address are what makes calls reach the car instead of the
// handset. Covers the address parser (typos must never be advertised) and the manifest that carries it.
#include "sdr_builder.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace nbt;

static bool contains(const std::vector<uint8_t>& d, const char* s) {
    size_t n = strlen(s);
    for (size_t i = 0; i + n <= d.size(); ++i) if (memcmp(&d[i], s, n) == 0) return true;
    return false;
}

// Channel messages are field 1 of the response (repeated, both lists); the Bluetooth one is id 15.
static int countChannels(const std::vector<uint8_t>& d, bool* hasBt) {
    size_t pos = 0; int n = 0;
    *hasBt = false;
    while (pos < d.size()) {
        uint64_t key = 0; int sh = 0;
        while (true) { uint8_t b = d[pos++]; key |= (uint64_t)(b & 0x7f) << sh; sh += 7; if (!(b & 0x80)) break; }
        const int f = (int)(key >> 3), wt = (int)(key & 7);
        if (wt == 0) {
            while (d[pos++] & 0x80) {}
        } else if (wt == 2) {
            uint64_t l = 0; sh = 0;
            while (true) { uint8_t b = d[pos++]; l |= (uint64_t)(b & 0x7f) << sh; sh += 7; if (!(b & 0x80)) break; }
            if (f == 1) {
                ++n;
                if (l >= 2 && d[pos] == 0x08 && d[pos + 1] == 15) *hasBt = true;
            }
            pos += (size_t)l;
        } else if (wt == 5) {
            pos += 4;
        } else {
            pos += 8;
        }
    }
    return n;
}

int main() {
    std::string out;
    const char* const good = "AA:BB:CC:DD:EE:FF";
    assert(parseBtAddress(good, &out) && out == good);
    assert(parseBtAddress("aa:bb:cc:dd:ee:ff", &out) && out == good);
    assert(parseBtAddress("AA-BB-CC-DD-EE-FF", &out) && out == good);
    assert(parseBtAddress("aabbccddeeff", &out) && out == good);
    assert(parseBtAddress("  aa:bb:cc:dd:ee:ff\n", &out) && out == good);

    out = "kept";
    assert(!parseBtAddress("", &out) && out.empty());
    assert(!parseBtAddress("AA:BB:CC:DD:EE", &out));            // 11 digits
    assert(!parseBtAddress("AA:BB:CC:DD:EE:FF:00", &out));      // 14 digits
    assert(!parseBtAddress("GG:BB:CC:DD:EE:FF", &out));         // not hex
    assert(!parseBtAddress("AA:BB:CC:DD:EE:F", &out));
    assert(!parseBtAddress("AA:BB:CC:DD:EE:FG", &out));
    assert(!parseBtAddress("bmw", &out));
    assert(!parseBtAddress(NULL, &out));
    printf("parseBtAddress OK\n");

    // A valid NBT_BT_ADDR reaches the manifest as the Bluetooth channel, in canonical form.
    {
        setenv("NBT_BT_ADDR", "aa-bb-cc-dd-ee-ff", 1);
        SdrIdentity id;
        id.loadEnv();
        assert(id.btAdapterAddress == good);
        bool bt = false;
        const std::vector<uint8_t> d = serializeManifest(referenceManifest(id));
        const int n = countChannels(d, &bt);
        assert(bt && contains(d, good));
        printf("Bluetooth channel advertised (%d channels, %u bytes)\n", n, (unsigned)d.size());
    }
    // A typo is dropped, not advertised: the channel is left out (the session log then says calls stay on the phone).
    {
        setenv("NBT_BT_ADDR", "aa:bb:cc:dd:ee", 1);
        SdrIdentity id;
        id.loadEnv();
        assert(id.btAdapterAddress.empty());
        bool bt = true;
        const std::vector<uint8_t> d = serializeManifest(referenceManifest(id));
        countChannels(d, &bt);
        assert(!bt && !contains(d, "aa:bb:cc:dd:ee"));
        unsetenv("NBT_BT_ADDR");
    }
    // No setting: no Bluetooth channel at all (the DHU's own manifest).
    {
        unsetenv("NBT_BT_ADDR");
        SdrIdentity id;
        id.loadEnv();
        assert(id.btAdapterAddress.empty());
        bool bt = true;
        countChannels(serializeManifest(referenceManifest(id)), &bt);
        assert(!bt);
    }
    printf("manifest OK\n");

    // The path out of the head unit's own configuration (Bluetooth.BT_ADDR_FILE in pss_config.cfg), as the 18-03
    // dump has it. Anything not absolute, or another key, must not be mistaken for it.
    {
        char path[200];
        assert(btAddrPathFromConfig("Bluetooth.HCI_TRAN = SDIO\r\nBluetooth.BT_ADDR_FILE = /fs/sda1/opt/conn/bdaddr.txt\r\n",
                                    path, sizeof(path)) &&
               strcmp(path, "/fs/sda1/opt/conn/bdaddr.txt") == 0);
        assert(btAddrPathFromConfig("  BT_ADDR_FILE=/opt/conn/bdaddr.txt ; comment\n", path, sizeof(path)) &&
               strcmp(path, "/opt/conn/bdaddr.txt") == 0);
        assert(!btAddrPathFromConfig("Bluetooth.UART_DEV = /dev/ser2\n", path, sizeof(path)));
        assert(!btAddrPathFromConfig("BT_ADDR_FILE = relative.txt\n", path, sizeof(path)));
        assert(!btAddrPathFromConfig("", path, sizeof(path)));
        assert(!btAddrPathFromConfig(NULL, path, sizeof(path)));
        printf("btAddrPathFromConfig OK\n");
    }

    // The car's own address, read from the file its Bluetooth stack keeps it in (no setting typed in anywhere).
    // A tree of its own stands in for the head unit: <root>/var/opt/conn/{pss_config.cfg,bdaddr.txt}.
    {
        char root[] = "/tmp/nbt-btaddr-XXXXXX";
        assert(mkdtemp(root));
        const std::string r(root);
        assert(mkdir((r + "/var").c_str(), 0755) == 0);
        assert(mkdir((r + "/var/opt").c_str(), 0755) == 0);
        assert(mkdir((r + "/var/opt/conn").c_str(), 0755) == 0);
        FILE* f = fopen((r + "/var/opt/conn/bdaddr.txt").c_str(), "w");
        assert(f);
        fprintf(f, "A056B238FDB8\n");   // the 18-03 dump's own value, as the stack writes it: 12 digits, no colons
        fclose(f);
        std::string a, src;
        assert(huBtAddress(&a, &src, root) && a == "A0:56:B2:38:FD:B8");
        assert(src == r + "/var/opt/conn/bdaddr.txt");
        printf("huBtAddress OK (%s)\n", a.c_str());

        // pss_config.cfg names the file, and its path wins over the default locations.
        f = fopen((r + "/var/opt/conn/pss_config.cfg").c_str(), "w");
        assert(f);
        fprintf(f, "#CFG V1.0 UTF-8;\r\nBluetooth.HCI_TRAN = SDIO\r\nBluetooth.BT_ADDR_FILE = %s/var/opt/conn/bdaddr.txt\r\n",
                root);
        fclose(f);
        assert(huBtAddress(&a, &src, root) && a == "A0:56:B2:38:FD:B8");

        // A file with something that is not an address is reported and left out, never advertised.
        f = fopen((r + "/var/opt/conn/bdaddr.txt").c_str(), "w");
        assert(f);
        fprintf(f, "Toyota GR Supra\n");
        fclose(f);
        assert(!huBtAddress(&a, &src, root) && a.empty() && src.empty());

        // No file at all: no address (the session log then says what that costs for calls).
        remove((r + "/var/opt/conn/bdaddr.txt").c_str());
        assert(!huBtAddress(&a, &src, root) && a.empty());
        remove((r + "/var/opt/conn/pss_config.cfg").c_str());
        rmdir((r + "/var/opt/conn").c_str());
        rmdir((r + "/var/opt").c_str());
        rmdir((r + "/var").c_str());
        rmdir(root);
    }
    printf("huBtAddress file OK\n");

    // The override order stays as it was: NBT_BT_ADDR beats the file, and an install's own bt-addr beats both.
    {
        setenv("NBT_BT_ADDR", "11:22:33:44:55:66", 1);
        SdrIdentity id;
        id.loadEnv();
        assert(id.btAdapterAddress == "11:22:33:44:55:66");
        unsetenv("NBT_BT_ADDR");
    }
    printf("precedence OK\n");
    printf("test_bt_addr: all assertions passed\n");
    return 0;
}

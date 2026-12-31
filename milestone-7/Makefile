# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# Makefile for nbt-aad (QNX Neutrino ARMv7LE)
# Target: Cortex-A15 Little Endian (BMW NBT Evo)

QCC ?= qcc
TARGET_ARCH ?= -Vgcc_ntoarmv7le_cpp

CXX = $(QCC) $(TARGET_ARCH)
CC  = $(QCC) -Vgcc_ntoarmv7le

# Both receivers use the same release binaries. DisplaySink selects the inset at runtime.
# Object folders: cmd.exe (the Windows QNX SDP build host) has no mkdir -p and wants backslashes; its mkdir makes
# the parents itself. Everything else gets mkdir -p.
ifeq ($(OS),Windows_NT)
mkdirp = if not exist $(subst /,\,$(1)) mkdir $(subst /,\,$(1))
else
mkdirp = mkdir -p $(1)
endif

CLUSTER_DEFINES = -DNBT_CLUSTER_VIDEO
CLUSTER_OUT = build/cluster/unified
CLUSTER_OBJECTS = $(CLUSTER_OUT)/daemon
CLUSTER_PROFILE_HEADERS = $(wildcard src/cluster/profiles/*.hpp)

INCLUDES = -I./include -I./src
# Remove -fPIC and -Bdynamic to produce a true QNX executable (ET_EXEC), not a shared lib (ET_DYN)
CXXFLAGS = -O2 -Wall -D_QNX_SOURCE -Wc,-std=gnu++0x -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp $(INCLUDES) $(CLUSTER_DEFINES)
# Set RPATH so QNX's dynamic linker automatically finds liba2i_client.so in /opt/mm/lib without copying
# printf & co. of the daemon go to the async log queue (src/log_wrap.cpp)
LOG_WRAP = -Wl,--wrap=printf,--wrap=vprintf,--wrap=puts,--wrap=putchar,--wrap=fputs,--wrap=fputc,--wrap=fwrite,--wrap=fprintf,--wrap=vfprintf,--wrap=perror,--wrap=fflush
LDFLAGS  = $(LOG_WRAP) -L./lib -la2i_client -lsocket -lssl -lcrypto -lscreen -lusbdi -lang-c++ -lm -Wl,-rpath,/opt/mm/lib:/lib:/usr/lib

SRCS = src/main.cpp \
       src/async_log.cpp \
       src/log_wrap.cpp \
       src/pf_aa_embed.cpp \
       src/audio/a2i_audio.cpp \
       src/audio/config.cpp \
       src/audio/bt_audio.cpp \
       src/audio/speech_out.cpp \
       src/audio/speech_focus.cpp \
       src/audio/mic_uplink.cpp \
       src/audio/mic_gain.cpp \
       src/audio/a2i_stream.cpp \
       src/audio/audio_route.cpp \
       src/audio/mixer.cpp \
       src/audio/playout.cpp \
       src/audio/drift.cpp \
       src/audio/stream_rate.cpp \
       src/audio/browser_audio.cpp \
       src/audio/pcm_ring.cpp \
       src/audio/resampler.cpp \
       src/audio/asound_device.cpp \
       src/video_manager.cpp \
       src/mmr_launch.cpp \
       src/tcp_server.cpp \
       src/usb_accessory.cpp \
       src/usb_direct.cpp \
       src/aa_session.cpp \
       src/audio/audio_acks.cpp \
       src/aa_cryptor.cpp \
       src/bluetooth_manager.cpp \
       src/wireless_setup.cpp \
       src/wfd_own.cpp \
       src/gcf_client.cpp \
       src/touch_probe.cpp \
       src/dsi_client.cpp \
       src/favourite_overlay_daemon.cpp \
       src/audio/voice_scenario.cpp \
       src/audio/bt_play.cpp \
       src/most/client.cpp \
       src/most/trace.cpp \
       src/car/ccs_input.cpp \
       src/car/volume_input.cpp \
       src/car/input_activity.cpp \
       src/car/geoid.cpp \
       src/car/gps.cpp \
       src/car/vehicle.cpp \
       src/radio/radio_tap.cpp \
       src/sdr_builder.cpp \
       src/crash_handler.cpp \
       src/cluster/j29_client.cpp \
       src/cluster/j29_display.cpp \
       src/cluster/nav_core.cpp \
       src/cluster/hud_terminal.cpp \
       src/cluster/hud6wa_display.cpp \
       src/cluster/ric_media.cpp \
       src/cluster/ric_list_client.cpp \
       src/gesture_sniff.cpp \
       src/volume_osd.cpp \
       src/volume_pill.cpp \
       src/usb_offer_osd.cpp \
       src/usb_offer_pill.cpp \
       src/screenshot.cpp \
       src/compat_stdcxx.cpp

# C sources: the vendored speexdsp resampler (third_party/speexdsp, BSD-3), built through src/audio/speex.c.
CSRCS = src/audio/speex.c
CFLAGS = -O2 -Wall -D_QNX_SOURCE -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp $(INCLUDES) $(CLUSTER_DEFINES)

SRCS += src/cluster/video/bridge.cpp

OBJS = $(patsubst %.cpp,$(CLUSTER_OBJECTS)/%.o,$(SRCS)) \
       $(patsubst %.c,$(CLUSTER_OBJECTS)/%.o,$(CSRCS))
TARGET = nbt-aad

.PHONY: all clean check $(TARGET)

all: $(TARGET) test_display test_controls plugin rhmiapp wfd_probe pf_aa
all: kombi-player

# Host tests with the Linux g++ (tests/Makefile), not qcc.
check:
	$(MAKE) -C tests check

.PHONY: check-cluster-video check-g30
check-cluster-video:
	$(MAKE) -C tests check-cluster-video
check-g30: check-cluster-video

$(TARGET): $(CLUSTER_OUT)/$(TARGET)
	@cmp -s $< $@ || cp $< $@
	@echo [DONE] Built unified $(TARGET) for QNX armv7le

$(CLUSTER_OUT)/$(TARGET): $(OBJS)
	@$(call mkdirp,$(@D))
	@echo [LINK] $@
	$(CXX) $(CXXFLAGS) -o $@ $(OBJS) $(LDFLAGS)

test_display: test_display.cpp
	@echo [CXX] test_display.cpp
	$(CXX) $(CXXFLAGS) -o test_display test_display.cpp -L./lib -lscreen -lang-c++
	@echo [DONE] Built test_display for QNX armv7le

test_controls: test_controls.cpp src/dsi_client.cpp src/dsi_client.hpp src/most/ids.hpp src/most/msg.hpp src/car/ctl_wizard.hpp src/car/ccs_decoder.hpp src/aa_keys.hpp
	@echo [CXX] test_controls.cpp
	$(CXX) $(CXXFLAGS) -o test_controls test_controls.cpp src/dsi_client.cpp
	@echo [DONE] Built test_controls for QNX armv7le

# ---- HmiMain3D plugin (plugin/): GNU libstdc++ (_gpp variant) to match BMW's plugins, PIC shared object ----
PLUGIN_CXX      = $(QCC) -Vgcc_ntoarmv7le_gpp
PLUGIN_CXXFLAGS = -O2 -Wall -D_QNX_SOURCE -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp -fPIC -I./plugin
PLUGIN_RPATH    = -Wl,-rpath,/lib:/usr/lib:/fs/sda0/repository/istep/lib:/opt/hmi/ID5/lib

# ---- native iDrive PluginApp (rhmiapp/): libNbtAad.so + manifest/XML/DBs -> /opt/hmi/ID5/data/ro/Plugins/NbtAad ----
# RHMI_LIBDIR: copies of the car's libAppFramework.A.so and libCoreFramework.A.so (opt/hmi/ID5/lib in the dump).
RHMI_LIBDIR ?= ./rhmiapp/lib
RHMI_LIBS = $(wildcard $(RHMI_LIBDIR)/libAppFramework.A.so $(RHMI_LIBDIR)/libCoreFramework.A.so)

.PHONY: rhmiapp
rhmiapp: rhmiapp/libNbtAad.so

.PHONY: rhmiapp/libNbtAad.so
rhmiapp/libNbtAad.so: $(CLUSTER_OUT)/libNbtAad.so
	@cmp -s $< $@ || cp $< $@

$(CLUSTER_OUT)/libNbtAad.so: Makefile src/cluster/video_settings.hpp $(wildcard rhmiapp/*.hpp src/*.hpp src/car/*.hpp) rhmiapp/nbt_aad_app.cpp rhmiapp/overlay_watch.hpp src/radio/cds_tuner.hpp src/favourite_colour.hpp src/favourite_picker.hpp
	@echo [BUILD] PluginApp $@
	@$(call mkdirp,$(@D))
	$(PLUGIN_CXX) $(PLUGIN_CXXFLAGS) $(CLUSTER_DEFINES) -shared -Wl,-soname,libNbtAad.so -o $@ rhmiapp/nbt_aad_app.cpp $(RHMI_LIBS) -Wl,--allow-shlib-undefined -lang-c++
	@echo [DONE] Built $@ - install with NbtAad.manifest, NbtAad.xml, NbtAad_ALL_*.zip into Plugins/NbtAad

# IDEmu bench for the key hook (rhmiapp/key_hook_bench.cpp): LD_PRELOAD into HmiMain3D. Never part of `all`.
rhmiapp/libKeyHookBench.so: rhmiapp/key_hook_bench.cpp rhmiapp/elf_got.hpp rhmiapp/key_hook_idrive.hpp rhmiapp/key_hook.hpp rhmiapp/dsi_hook.hpp src/car/key_owner.hpp src/nbt_paths.hpp
	@echo [BUILD] key hook bench $@
	$(PLUGIN_CXX) $(PLUGIN_CXXFLAGS) -DNBT_KEYHOOK_PROVEN_MS=40000 -shared -Wl,-soname,libKeyHookBench.so -o $@ rhmiapp/key_hook_bench.cpp -lang-c++
	@echo [DONE] Built $@ - IDEmu only: LD_PRELOAD into HmiMain3D

.PHONY: plugin
plugin: plugin/libhmiaad.so plugin/plugin_check rhmiapp/libNbtAad.so

PLUGIN_SRCS = plugin/nbt_aad_plugin.cpp plugin/hmi_services.cpp plugin/hmi_menu.cpp

plugin/libhmiaad.so: $(PLUGIN_SRCS) plugin/plugin_abi.hpp plugin/hmi_services.hpp plugin/hmi_menu.hpp
	@echo [CXX] $@
	$(PLUGIN_CXX) $(PLUGIN_CXXFLAGS) -shared -Wl,-soname,libhmiaad.so -o $@ $(PLUGIN_SRCS) -lang-c++
	@echo [DONE] Built $@ - install next to plugin/NbtAadPlugin.xml in hmiplugins

plugin/plugin_check: plugin/plugin_check.cpp plugin/plugin_abi.hpp
	@echo [CXX] $@
	$(PLUGIN_CXX) -O2 -Wall -D_QNX_SOURCE -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp -I./plugin -o $@ plugin/plugin_check.cpp -lang-c++ $(PLUGIN_RPATH)
	@echo [DONE] Built $@

# -Wp,-MMD: a .d file per object lists the headers it includes, so changing a header rebuilds every object that
# uses it (a class that grew in aa_session.hpp once left main.o allocating the old, smaller AASession).
$(CLUSTER_OBJECTS)/%.o: %.cpp $(CLUSTER_PROFILE_HEADERS)
	@$(call mkdirp,$(@D))
	@echo [CXX] $<
	$(CXX) $(CXXFLAGS) -Wp,-MMD,$(@:.o=.d) -Wp,-MP -Wp,-MT,$@ -c $< -o $@

$(CLUSTER_OBJECTS)/%.o: %.c $(CLUSTER_PROFILE_HEADERS)
	@$(call mkdirp,$(@D))
	@echo [CC] $<
	$(CC) $(CFLAGS) -Wp,-MMD,$(@:.o=.d) -Wp,-MP -Wp,-MT,$@ -c $< -o $@

-include $(OBJS:.o=.d)

# Standalone read-only probe for the car's Wi-Fi Direct group (NBT_ALT_WIFI=DIRECT): prints ifconfig wfd0, the
# decoded WFDPass/WFDWps files, raw mwud replies and the Wi-Fi persistency strings. Not part of nbt-aad.
vinprobe: tools/vinprobe.cpp src/alt_wifi.hpp src/wfd_own.hpp
	@echo [CXX] tools/vinprobe.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/vinprobe.cpp -lsocket -lang-c++

wfd_probe: tools/wfd_probe.cpp src/alt_wifi.hpp src/wireless_setup.hpp
	@echo [CXX] tools/wfd_probe.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/wfd_probe.cpp -lsocket -lang-c++
	@echo [DONE] Built $@

# pf_aa: the Android Auto rules (TCP 5277 on uap0 / wfd0) in /fs/sda0/etc/pf.conf instead of pfctl -d.
# pf_aa --install (backup to /opt/aa/pf.bak, rules, NBT_KEEP_PF=1) | --check | --uninstall (restore from pf.bak).
pf_aa: tools/pf_aa.cpp tools/pf_aa.hpp
	@echo [CXX] tools/pf_aa.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/pf_aa.cpp -lang-c++
	@echo [DONE] Built $@

# Standalone volume-key capture/prompter: prints "press volume up 5x", waits, prints "press volume down 5x", waits, while
# logging every MOST control message it can see to stdout and /mnt/umass01200t7/volcap.log. No daemon, no env needed.
volcap: tools/volcap.cpp src/dsi_client.cpp src/dsi_client.hpp src/most/ids.hpp src/most/msg.hpp
	@echo [CXX] tools/volcap.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/volcap.cpp src/dsi_client.cpp -lang-c++
	@echo [DONE] Built $@

clean:
	@echo [CLEAN] Removing object files and binaries
	rm -f $(OBJS) $(OBJS:.o=.d) $(TARGET) test_display test_controls plugin/libhmiaad.so plugin/plugin_check wfd_probe vinprobe pf_aa hudprobe
	rm -f $(SRCS:.cpp=.o) $(SRCS:.cpp=.d) $(CSRCS:.c=.o) $(CSRCS:.c=.d)
	rm -rf build/cluster build/g30

# osdprobe: standalone check that this unit lets us own an LM surface for our own window.
osdprobe: tools/osdprobe.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/osdprobe.cpp -L./lib -lscreen -lang-c++

# osd1281probe: can the volume pill be its own LayerManager surface (window id "1281") next to 1280?
osd1281probe: tools/osd1281probe.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/osd1281probe.cpp -L./lib -lscreen -lang-c++

# lmrestore: put screen 0's layer render order back after an experiment cleared it.
lmrestore: tools/lmrestore.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/lmrestore.cpp -lang-c++

# ricprobe: one text model to the KOMBI's list service (SOME/IP 0xB00E), to see whether it takes frames from a second
# client (see tools/ricprobe.cpp). Not part of `all`.
ricprobe: tools/ricprobe.cpp src/cluster/ric_list.hpp src/cluster/j29_graph.hpp
	@echo [CXX] tools/ricprobe.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/ricprobe.cpp -lsocket -lang-c++
	@echo [DONE] Built $@

# hudprobe: standalone read-only layout discovery over MOST, with an Ethernet KOMBI reachability check.
HUDPROBE_SRCS = tools/hudprobe.cpp src/most/client.cpp src/dsi_client.cpp

hudprobe: $(HUDPROBE_SRCS) tools/hudprobe_protocol.hpp tools/hudprobe_visual.hpp tools/hudprobe_text.hpp $(wildcard src/most/*.hpp) src/cluster/hudterm.hpp src/dsi_client.hpp
	$(CXX) $(CXXFLAGS) -o $@ $(HUDPROBE_SRCS) -lsocket -lang-c++

# kdprobe: the supported overlay path -- KD window + EGL/GLES surface (see tools/kdprobe.cpp).
kdprobe: tools/kdprobe.cpp
	$(CXX) $(CXXFLAGS) -o $@ tools/kdprobe.cpp -L./lib -lscreen -lKD -lEGL -lGLESv2 -lang-c++ -lm

# Native player and read-only Screen inspector. No installation side effects.
CLUSTER_VIDEO_SRC = src/cluster/video
CLUSTER_VIDEO_HEADERS = $(wildcard $(CLUSTER_VIDEO_SRC)/*.hpp \
                       $(CLUSTER_VIDEO_SRC)/native/*.hpp $(CLUSTER_VIDEO_SRC)/native/*.inc \
                       src/cluster/j29_*.hpp) $(CLUSTER_PROFILE_HEADERS) \
                       src/cluster/video_settings.hpp
CLUSTER_VIDEO_FLAGS = -O2 -Wall -D_QNX_SOURCE -Wc,-std=gnu++0x \
                      -march=armv7-a -mfpu=vfpv3 -mfloat-abi=softfp \
                      -I./src $(CLUSTER_DEFINES)

.PHONY: kombi-player kombi-player-hardware cluster-inspect g30-player g30-inspect
kombi-player: $(CLUSTER_OUT)/kombi-player
kombi-player-hardware: $(CLUSTER_OUT)/kombi-player-hardware
cluster-inspect: $(CLUSTER_OUT)/inspect

# Compatibility entry points for existing local packaging and bench commands.
g30-player:
	$(MAKE) kombi-player
g30-inspect:
	$(MAKE) cluster-inspect

CLUSTER_PLAYER_SRCS = $(CLUSTER_VIDEO_SRC)/player.cpp $(CLUSTER_VIDEO_SRC)/supervisor.cpp $(CLUSTER_VIDEO_SRC)/hardware_decoder.cpp \
                      $(CLUSTER_VIDEO_SRC)/sixwb_bus.cpp src/most/client.cpp src/dsi_client.cpp

$(CLUSTER_OUT)/kombi-player: Makefile $(CLUSTER_PLAYER_SRCS) $(CLUSTER_VIDEO_HEADERS)
	@$(call mkdirp,$(@D))
	$(CXX) $(CLUSTER_VIDEO_FLAGS) -fno-rtti $(CLUSTER_PLAYER_SRCS) -L./lib -lscreen -lsocket -lm -lang-c++ -Wl,-rpath,/lib:/usr/lib -o $@

# Older bench scripts use this output name.
$(CLUSTER_OUT)/kombi-player-hardware: $(CLUSTER_OUT)/kombi-player
	cp $< $@

$(CLUSTER_OUT)/inspect: $(CLUSTER_VIDEO_SRC)/inspect.cpp $(CLUSTER_VIDEO_HEADERS)
	@$(call mkdirp,$(@D))
	$(CXX) $(CLUSTER_VIDEO_FLAGS) $< -L./lib -lscreen -lang-c++ -Wl,-rpath,/lib:/usr/lib -o $@

# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# Host tests (Linux g++). From milestone-7: `make check` (or `make -C tests check`).
#   make -C tests check          every test, including protoc, -m32 and TSAN; missing tools fail
#   make -C tests check-native   all except -m32 (run that separately on x86 for an ARM64 host)
#   make -C tests test_pcm       build one test (binary in tests/build/)
#   make -C tests run-test_pcm   build and run one test
#   make -C tests tsan           test_session_lifecycle under ThreadSanitizer only
# Tests run from milestone-7, so fixture paths are relative to it.

ROOT := ..
OUT  := build

HOST_CXX ?= g++
HOST_CC  ?= gcc
INC      := -I$(ROOT)/include -I$(ROOT)/src -I$(ROOT)/tests -I$(ROOT)/third_party/speexdsp
CXXFLAGS := -std=gnu++0x -O1 -g -Wall -DNBT_HOST_TEST $(INC)
CFLAGS   := -O1 -g -Wall $(INC)
LDLIBS   := -lpthread -lssl -lcrypto -lm

# The vendored speexdsp resampler, built as C the way the daemon builds it.
SPEEX := $(ROOT)/src/audio/speex.c

# The guidance runtime with both cluster drivers (KombiNav creates either).
SRC_KOMBI_NAV := src/cluster/j29_client.cpp src/cluster/j29_display.cpp src/cluster/nav_core.cpp \
                 src/cluster/hud6wa_display.cpp src/cluster/hud_terminal.cpp src/most/client.cpp tests/fake_dsi_client.cpp

# Each test and the daemon sources it links (beyond its own .cpp).
SRC_test_aa_frames         :=
SRC_test_clock_line        :=
SRC_test_media_card        :=
SRC_test_temps_card        :=
SRC_test_engine_temps      :=
SRC_test_picture_priority  :=
SRC_test_aa_local_media    :=
SRC_test_aa_proto          := src/wireless_setup.cpp
SRC_test_favourite_bitmap :=
SRC_test_favourite_composition :=
SRC_test_favourite_ready :=
SRC_test_favourite_retry :=
SRC_test_favourite_release :=
SRC_test_favourite_owner :=
SRC_test_favourite_press :=
SRC_test_favourite_colour :=
SRC_test_favourite_picker :=
SRC_test_aa_sensor_msg     :=
SRC_test_alt_wifi          := src/wireless_setup.cpp
SRC_test_ap_candidates     := src/wireless_setup.cpp
SRC_test_audio_acks        := src/audio/audio_acks.cpp
SRC_test_audio_backlog     :=
SRC_test_audio_channels    :=
SRC_test_audio_config      := src/audio/config.cpp
SRC_test_media_catchup     :=
SRC_test_audio_format      := src/sdr_builder.cpp
SRC_test_audio_mixer       := src/audio/mixer.cpp src/audio/playout.cpp src/audio/drift.cpp src/audio/stream_rate.cpp
SRC_test_audio_route       := src/audio/audio_route.cpp
SRC_test_bcl_detect        := src/wireless_setup.cpp
SRC_test_bidi              :=
SRC_test_boot_guard        :=
SRC_test_overlay_watch     :=
SRC_test_hold_rules        :=
SRC_test_vid_dpi           :=
SRC_test_speller_input     :=
SRC_test_favourite_hold    :=
SRC_test_most_tuner        :=
SRC_test_radio_state       :=
SRC_test_radio_text_log    :=
SRC_test_radio_tile        :=
SRC_test_pf_aa             :=
SRC_test_bt_play           := src/audio/bt_play.cpp
SRC_test_car_config        := src/sdr_builder.cpp
SRC_test_car_gps           := src/car/geoid.cpp src/car/gps.cpp src/most/client.cpp tests/fake_dsi_client.cpp
SRC_test_car_vehicle       := src/car/vehicle.cpp src/most/client.cpp tests/fake_dsi_client.cpp
SRC_test_ccs_config        :=
SRC_test_key_assign        :=
SRC_test_settings_report   :=
SRC_test_ccs_decoder       :=
SRC_test_ccs_input         := src/car/ccs_input.cpp src/most/client.cpp tests/fake_dsi_client.cpp
SRC_test_tile_process      :=
SRC_test_favourite_preview :=
SRC_test_favourite_strip   :=
SRC_test_ccs_push          :=
SRC_test_entry_key         :=
SRC_test_cds_parse         :=
SRC_test_cds_tuner         :=
SRC_test_ctl_wizard        :=
SRC_test_hud6wa            := $(SRC_KOMBI_NAV)
SRC_test_hud_bmw           :=
SRC_test_hud_native_bars   := $(SRC_KOMBI_NAV)
SRC_test_hud_terminal      := src/cluster/hud_terminal.cpp src/most/client.cpp tests/fake_dsi_client.cpp
SRC_test_hudterm           :=
SRC_test_hud_digits        :=
SRC_test_hud_ring60        :=
SRC_test_hud_ramps         :=
SRC_test_mapbox_wings      := tests/mapbox_wings_other_tu.cpp
SRC_test_hudprobe          :=
SRC_test_j29_golden        := $(SRC_KOMBI_NAV)
SRC_test_frame_queue       :=
SRC_test_input_activity    := src/car/input_activity.cpp src/car/ccs_input.cpp src/most/client.cpp tests/fake_dsi_client.cpp
SRC_test_kombi_graph       :=
SRC_test_kombi_nav         := $(SRC_KOMBI_NAV)
SRC_test_kombi_nav_msg     :=
SRC_test_map_guidance      := $(SRC_KOMBI_NAV)
$(OUT)/test_map_guidance: CXXFLAGS += -DNBT_CLUSTER_VIDEO
SRC_test_lm_geometry       :=
SRC_test_media_ack         :=
SRC_test_media_msgs        :=
SRC_test_media_state       :=
SRC_test_mic_gain          := src/audio/mic_gain.cpp
SRC_test_mfl               :=
SRC_test_mmr_launch        :=
SRC_test_mmr_pps           :=
SRC_test_most_client       := src/most/client.cpp tests/fake_dsi_client.cpp
SRC_test_sixwb_bus         := src/cluster/video/sixwb_bus.cpp $(SRC_test_most_client)
SRC_test_most_consumers    := src/cluster/hud_terminal.cpp src/most/client.cpp tests/fake_dsi_client.cpp \
                             src/car/ccs_input.cpp src/car/input_activity.cpp src/car/volume_input.cpp \
                             src/car/gps.cpp src/car/geoid.cpp src/car/vehicle.cpp
SRC_test_most_msg          :=
SRC_test_most_reassembler  :=
SRC_test_most_registry     :=
SRC_test_most_router       :=
SRC_test_most_trace        := src/most/client.cpp src/most/trace.cpp tests/fake_dsi_client.cpp
SRC_test_nbt_paths         :=
SRC_test_status_hint       :=
SRC_test_gap_services      :=
SRC_test_neutral_resume    :=
SRC_test_ric_list          :=
SRC_test_ric_list_client   := src/cluster/ric_list_client.cpp
SRC_test_riclist_frames    :=
SRC_test_ric_media         := src/cluster/ric_media.cpp
SRC_test_ric_sniff         :=
SRC_test_gesture_sniff     := src/gesture_sniff.cpp
SRC_test_guidance_owner    :=
SRC_test_keyframe_ask      :=
SRC_test_pcm               := src/audio/pcm_ring.cpp src/audio/resampler.cpp $(SPEEX)
SRC_test_resampler         := src/audio/resampler.cpp $(SPEEX)
SRC_test_ptt               :=
SRC_test_nav_prompt_policy :=
SRC_test_speech_focus      := src/audio/speech_focus.cpp
SRC_test_speech_format     :=
SRC_test_route_policy      :=
SRC_test_screenshot_png    :=
SRC_test_screenshot_cmd    := src/screenshot.cpp
SRC_test_sdr               := src/sdr_builder.cpp
SRC_test_bt_addr           := src/sdr_builder.cpp
SRC_test_sdr_drop          := src/sdr_builder.cpp
SRC_test_video_geometry    := src/sdr_builder.cpp
SRC_test_session_control   := src/aa_cryptor.cpp src/aa_session.cpp src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp
SRC_test_session_fragments := src/aa_cryptor.cpp src/aa_session.cpp src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp
SRC_test_session_lifecycle := src/aa_cryptor.cpp src/aa_session.cpp src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp
SRC_test_session_bye       := src/aa_session.cpp src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp
SRC_test_session_owner     :=
SRC_test_spp_rereg         :=
SRC_test_bt_pairing        := src/aa_session.cpp src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp
SRC_test_session_sensors   := src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp
SRC_test_session_rx_timeout := src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp
SRC_test_session_radio_tile := src/audio/audio_acks.cpp src/crash_handler.cpp src/sdr_builder.cpp
SRC_test_touch             := src/touch_probe.cpp
SRC_test_touch_frame       :=
SRC_test_usb_accessory     := src/tcp_server.cpp src/usb_accessory.cpp src/usb_direct.cpp src/wireless_setup.cpp
SRC_test_usb_log           :=
SRC_test_log_ring          :=
SRC_test_async_log         := src/async_log.cpp
SRC_test_usb_offer         := src/usb_offer_pill.cpp src/volume_pill.cpp
# The popup window's drawing thread (stop() joins it).
SRC_test_usb_offer_osd     := src/usb_offer_osd.cpp src/usb_offer_pill.cpp src/volume_pill.cpp
SRC_test_voice_scenario    := src/audio/voice_scenario.cpp
SRC_test_volume_input      := src/car/volume_input.cpp src/car/ccs_input.cpp src/most/client.cpp tests/fake_dsi_client.cpp
SRC_test_volume_level      :=
SRC_test_volume_pill       := src/volume_pill.cpp
SRC_test_aa_phone_status   :=
SRC_test_volume            := src/audio/mixer.cpp src/audio/playout.cpp src/audio/drift.cpp src/audio/stream_rate.cpp
SRC_test_wpp               := src/wireless_setup.cpp
SRC_test_settings_watch    :=
SRC_test_idrive_reboot     :=
SRC_test_wfd_own           := src/wireless_setup.cpp src/gcf_client.cpp

# Arguments some tests take (paths relative to milestone-7).
ARGS_test_ccs_decoder := tests/fixtures/controls_2026-10-22_e5.txt
ARGS_test_ccs_push    := tests/fixtures/controls_2026-10-23_push.txt
ARGS_test_ccs_input   := tests/fixtures/controls_2026-10-23_push.txt
ARGS_test_j29_golden  := tests/fixtures/j29_golden.txt

TESTS := $(patsubst SRC_%,%,$(filter SRC_test_%,$(.VARIABLES)))

.PHONY: all check check-native tsan clean $(TESTS) $(addprefix run-,$(TESTS)) run-test_media_payload run-test_aa_proto32 run-test_schema run-test_check_tools
all: $(TESTS)

check: check-native run-test_aa_proto32
	@echo "[CHECK] all host tests passed"

check-native: $(addprefix run-,$(TESTS)) run-test_media_payload run-test_schema run-test_favourite_resources run-test_text_ids run-test_rhmi_actions run-test_settings_refresh run-test_check_tools tsan run-test_hud_preview run-test_hud_unified run-test_hud_ring60_golden run-test_screenshot_png_py run-test_daemon_stop check-cluster-video
	@echo "[CHECK] native host tests passed (run-test_aa_proto32 is separate)"

run-test_check_tools: | $(OUT)
	@python3 test_check_tools.py > $(OUT)/test_check_tools.log 2>&1 \
	  && echo "[PASS] test_check_tools.py" || { echo "[FAIL] test_check_tools.py"; cat $(OUT)/test_check_tools.log; exit 1; }

.PHONY: run-test_text_ids
run-test_text_ids:
	@python3 test_text_ids.py

.PHONY: run-test_favourite_resources
run-test_favourite_resources:
	@python3 test_favourite_resources.py
	@python3 test_favourites_update.py

.PHONY: run-test_rhmi_actions
run-test_rhmi_actions:
	@python3 test_rhmi_actions.py

.PHONY: run-test_settings_refresh
run-test_settings_refresh:
	@python3 test_settings_refresh.py

# G30 tests compile the native protocol/player against deterministic peers.
# Requires Python 3, FFmpeg with libx264, and the same OpenSSL headers as above.
.PHONY: check-cluster-video check-g30
check-g30: check-cluster-video
check-cluster-video:
	CXX="$(HOST_CXX)" python3 cluster_video/check.py

# Review the production driver's far arrow and all four near-route stages at native HUD resolution.
.PHONY: hud-preview hud-matrix run-test_hud_preview run-test_hud_unified
hud-preview: $(OUT)/hud_preview
	@for mode in 0 1; do for stage in 0 1 2 3 4; do $(OUT)/hud_preview $$stage $$mode > $(OUT)/hud-arrows-$$mode-$$stage.svg || exit 1; done; done
	@for mode in 0 1; do $(OUT)/hud_preview 0 $$mode lanes > $(OUT)/hud-lanes-$$mode.svg || exit 1; done
	@echo "HUD preview sheets: $(OUT)/hud-arrows-{0,1}-{0..4}.svg"

hud-matrix: $(OUT)/hud_preview
	@for direction in ccw cw; do for mode in 0 1; do for stage in 0 1 2 3 4; do $(OUT)/hud_preview $$stage $$mode $$direction > $(OUT)/hud-rings-$$direction-$$mode-$$stage.svg || exit 1; done; done; done
	@echo "Ring matrices: $(OUT)/hud-rings-{ccw,cw}-{0,1}-{0..4}.svg"

run-test_hud_unified: $(OUT)/hud_preview
	@python3 $(ROOT)/tools/gen_unified_hud.py --check
	@python3 test_hud_unified.py $(OUT)/hud_preview > $(OUT)/test_hud_unified.log 2>&1 \
	  && echo "[PASS] test_hud_unified.py" || { echo "[FAIL] test_hud_unified.py"; cat $(OUT)/test_hud_unified.log; exit 1; }

.PHONY: run-test_hud_ring60_golden
run-test_hud_ring60_golden: $(OUT)/test_hud_ring60
	@python3 $(ROOT)/tools/gen_ring60_hud.py --check
	@python3 test_hud_ring60.py $(OUT)/test_hud_ring60 > $(OUT)/test_hud_ring60_golden.log 2>&1 \
	  && echo "[PASS] test_hud_ring60.py" || { echo "[FAIL] test_hud_ring60.py"; cat $(OUT)/test_hud_ring60_golden.log; exit 1; }

run-test_hud_preview: $(OUT)/hud_preview
	@python3 test_hud_preview.py $(OUT)/hud_preview > $(OUT)/test_hud_preview.log 2>&1 \
	  && echo "[PASS] test_hud_preview.py" || { echo "[FAIL] test_hud_preview.py"; cat $(OUT)/test_hud_preview.log; exit 1; }

$(OUT)/hud_preview: hud_preview.cpp $(addprefix $(ROOT)/,$(SRC_test_hud6wa)) \
                   $(wildcard $(ROOT)/src/*.hpp $(ROOT)/src/*/*.hpp $(ROOT)/include/*.h $(ROOT)/include/*.hpp) \
                   fake_dsi_client.hpp | $(OUT)
	$(HOST_CXX) $(CXXFLAGS) -o $@ $(filter %.cpp,$^) $(LDLIBS)

.PHONY: run-test_daemon_stop
run-test_daemon_stop:
	@python3 test_daemon_stop.py
	@python3 test_daemon_identity.py
	@python3 test_video_startup_stop.py

.PHONY: run-test_screenshot_png_py
run-test_screenshot_png_py: $(OUT)/test_screenshot_png
	@python3 test_screenshot_png.py $<

$(OUT):
	@mkdir -p $(OUT)

# speexdsp object, shared by the tests that need it (plain and TSAN builds).
$(OUT)/speex.o: $(SPEEX) | $(OUT)
	$(HOST_CC) $(CFLAGS) -MMD -MP -c $< -o $@

srcs = $(addprefix $(ROOT)/,$(filter-out $(SPEEX),$(SRC_$(1))))
objs = $(if $(filter $(SPEEX),$(SRC_$(1))),$(OUT)/speex.o)

define TEST_RULES
$(1): $(OUT)/$(1)
$(OUT)/$(1): $(1).cpp $$(call srcs,$(1)) $$(call objs,$(1)) | $(OUT)
	$$(HOST_CXX) $$(CXXFLAGS) -MMD -MP -MF $$@.d -o $$@ $(1).cpp $$(call srcs,$(1)) $$(call objs,$(1)) $$(LDLIBS)
run-$(1): $(OUT)/$(1)
	@cd $(ROOT) && tests/$(OUT)/$(1) $$(ARGS_$(1)) > tests/$(OUT)/$(1).log 2>&1 \
	  && echo "[PASS] $(1)" || { echo "[FAIL] $(1) (tests/$(OUT)/$(1).log)"; tail -20 tests/$(OUT)/$(1).log; exit 1; }
endef
$(foreach t,$(TESTS),$(eval $(call TEST_RULES,$(t))))

# With multiple source files, -MF records only the last one's headers. Rebuild the HUD integrations for glyph changes.
$(OUT)/test_hud6wa $(OUT)/test_kombi_nav $(OUT)/test_j29_golden: $(wildcard $(ROOT)/src/cluster/*.hpp)

# This one #includes aa_session.cpp, so it is not in its SRC list, and with several sources -MF keeps only the last one's
# dependencies: without this line, a change to the session would not rebuild it.
$(OUT)/test_session_sensors: $(ROOT)/src/aa_session.cpp $(ROOT)/src/aa_session.hpp $(ROOT)/src/aa_sensor_msg.hpp $(ROOT)/src/aa_proto.hpp stub_cryptor.hpp
$(OUT)/test_session_rx_timeout: $(ROOT)/src/aa_session.cpp $(ROOT)/src/aa_session.hpp $(ROOT)/src/aa_sensor_msg.hpp $(ROOT)/src/aa_proto.hpp stub_cryptor.hpp
# These #include aa_session.cpp or aa_session.hpp, and with several sources -MF keeps only the last one's dependencies:
# without these lines, a change to the session or a header it pulls in would not rebuild them.
SESSION_DEPS := $(ROOT)/src/aa_session.cpp $(ROOT)/src/aa_session.hpp $(ROOT)/src/aa_sensor_msg.hpp $(ROOT)/src/aa_proto.hpp \
  $(ROOT)/src/aa_frames.hpp $(ROOT)/src/radio/radio_tap.hpp $(ROOT)/src/radio/radio_tile.hpp \
  $(ROOT)/src/radio/radio_state.hpp $(ROOT)/src/radio/cds_tuner.hpp $(ROOT)/src/radio/most_tuner.hpp $(ROOT)/src/radio/wall_time.hpp $(ROOT)/src/radio/radio_text_log.hpp \
  $(ROOT)/src/radio/aa_local_media.hpp $(ROOT)/src/radio/radio_placeholder_art.hpp
$(OUT)/test_session_sensors: $(SESSION_DEPS) stub_cryptor.hpp
$(OUT)/test_session_rx_timeout: $(SESSION_DEPS) stub_cryptor.hpp
$(OUT)/test_session_radio_tile: $(SESSION_DEPS) stub_cryptor.hpp radio_fixtures.hpp
$(OUT)/test_session_bye: $(SESSION_DEPS) stub_cryptor.hpp
$(OUT)/test_session_control $(OUT)/test_session_fragments $(OUT)/test_session_lifecycle: $(SESSION_DEPS)
$(OUT)/test_session_lifecycle.tsan: $(SESSION_DEPS)

# Frames are not really encrypted in this one, so it can script the phone without a TLS handshake.
$(OUT)/test_session_bye: CXXFLAGS += -include stub_cryptor.hpp
$(OUT)/test_bt_pairing: CXXFLAGS += -include stub_cryptor.hpp


# The read guard of nbt-aad --screenshot, 1 s in its test.
$(OUT)/test_screenshot_cmd: CXXFLAGS += -DNBT_SCREENSHOT_TIMEOUT_S=1

# Not here: rhmiapp_host_test, which dlopens a host build of rhmiapp/libNbtAad.so linked against
# rhmiapp_fake_appframework.cpp.

# Compiles the payload-boundary block out of aa_session.cpp itself.
run-test_media_payload:
	@cd $(ROOT) && python3 tests/test_media_payload.py > tests/$(OUT)/test_media_payload.log 2>&1 \
	  && echo "[PASS] test_media_payload.py" || { echo "[FAIL] test_media_payload.py"; tail -20 tests/$(OUT)/test_media_payload.log; exit 1; }

# The messages our code builds, decoded by protoc against proto/. Host only: the daemon's build doesn't use protoc.
DUMP_SRCS := dump_messages.cpp $(ROOT)/src/sdr_builder.cpp $(ROOT)/src/wireless_setup.cpp
$(OUT)/dump_messages: $(DUMP_SRCS) | $(OUT)
	$(HOST_CXX) $(CXXFLAGS) -MMD -MP -MF $@.d -o $@ $(DUMP_SRCS) $(LDLIBS)
run-test_schema: $(OUT)/dump_messages
	@if command -v protoc > /dev/null 2>&1; then \
	  cd $(ROOT) && python3 tests/test_schema.py tests/$(OUT)/dump_messages > tests/$(OUT)/test_schema.log 2>&1 \
	  && echo "[PASS] test_schema.py" || { echo "[FAIL] test_schema.py"; tail -20 tests/$(OUT)/test_schema.log; exit 1; }; \
	else echo "[FAIL] test_schema.py: protoc is required (see tests/README.md)"; exit 1; fi

# The car's size_t is 32 bits, and some length bugs only show there. Run separately on x86 for an ARM64 host.
run-test_aa_proto32: | $(OUT)
	@if echo 'int main(){std::string s;return (int)s.size();}' | $(HOST_CXX) -m32 -include string -x c++ -o /dev/null - 2>/dev/null; then \
	  $(HOST_CXX) -m32 $(CXXFLAGS) -o $(OUT)/test_aa_proto32 test_aa_proto.cpp $(call srcs,test_aa_proto) -lpthread \
	  && cd $(ROOT) && tests/$(OUT)/test_aa_proto32 > tests/$(OUT)/test_aa_proto32.log 2>&1 \
	  && echo "[PASS] test_aa_proto (32-bit)" || { echo "[FAIL] test_aa_proto (32-bit) (tests/$(OUT)/test_aa_proto32.log)"; exit 1; }; \
	else echo "[FAIL] test_aa_proto (32-bit): a working -m32 toolchain is required (see tests/README.md)"; exit 1; fi

# 400 session cycles under ThreadSanitizer.
TSAN_SRCS := test_session_lifecycle.cpp $(call srcs,test_session_lifecycle)
$(OUT)/test_session_lifecycle.tsan: $(TSAN_SRCS) | $(OUT)
	$(HOST_CXX) $(CXXFLAGS) -fsanitize=thread -MMD -MP -MF $@.d -o $@ $(TSAN_SRCS) $(LDLIBS)
tsan: $(OUT)/test_session_lifecycle.tsan
	@cd $(ROOT) && TSAN_OPTIONS=halt_on_error=1 setarch -R tests/$(OUT)/test_session_lifecycle.tsan \
	  > tests/$(OUT)/test_session_lifecycle.tsan.log 2>&1 \
	  && echo "[PASS] test_session_lifecycle (TSAN)" \
	  || { echo "[FAIL] test_session_lifecycle (TSAN)"; tail -30 tests/$(OUT)/test_session_lifecycle.tsan.log; exit 1; }

clean:
	rm -rf $(OUT)

-include $(wildcard $(OUT)/*.d)

.PHONY: run-test_hud_night_signal
check-native: run-test_hud_night_signal
run-test_hud_night_signal:
	@python3 test_hud_night_signal.py

# platform/host/host.mk — SDL3 desktop host (d2r_host) + input unit test.
#
# Included by the top-level Makefile (proposed: `include platform/host/host.mk`
# plus a `host` target alias). Builds out of tree under $(BUILD_DIR)/ like everything
# else; needs pkg-config sdl3 (SDL >= 3.2 verified on 3.4.x).
#
#   make host        build d2r_host + host_input_test, run the test
#   make $(BUILD_DIR)/d2r_host
#
# Runtime check (headless boxes):
#   SDL_VIDEO_DRIVER=offscreen $(BUILD_DIR)/d2r_host --demo --frames 60 \
#       --screenshot $(BUILD_DIR)/host_shot.ppm

HOST_DIR    := platform/host
HOST_CFLAGS = $(shell pkg-config --cflags sdl3)
HOST_LIBS   = $(shell pkg-config --libs sdl3)
HOST_HDRS   := $(HOST_DIR)/host_input.h $(HOST_DIR)/host_video.h

HOST_SRCS := $(HOST_DIR)/host_main.c $(HOST_DIR)/sdl_video.c \
             $(HOST_DIR)/sdl_input.c

$(BUILD_DIR)/d2r_host: $(HOST_SRCS) $(HOST_HDRS) runtime/src/palette.c \
                runtime/include/d2r/video_driver.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(HOST_CFLAGS) -Iruntime/include -o $@ \
	    $(filter %.c,$^) $(HOST_LIBS)

# Pure-function input tests (no window opened). The translator unit is
# linked in so the ring-buffer semantics are covered too.
$(BUILD_DIR)/host_input_test: $(HOST_DIR)/host_input_test.c $(HOST_DIR)/sdl_input.c \
                       $(HOST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(HOST_CFLAGS) -Iruntime/include -o $@ \
	    $(filter %.c,$^) $(HOST_LIBS)

.PHONY: host test-gdi-host-bridge test-gdi-host-bridge-sdl test-user32-host-input test-host-bridge-sanitize
# Recursive -k so a failing member cannot hide its siblings' results.
host:
	+@$(MAKE) --no-print-directory -k $(BUILD_DIR)/d2r_host test-host-input \
		test-gdi-host-bridge test-user32-host-input test-game-control

.PHONY: test-host-input
test-host-input: $(BUILD_DIR)/host_input_test
	$(BUILD_DIR)/host_input_test

HOST_BRIDGE_TEST_SRC := tests/claude_wave4/gdi_host_bridge_test.c \
                        $(HOST_DIR)/gdi_host_bridge.c runtime/src/palette.c \
                        runtime/src/user32shim.c runtime/src/address_space.c
HOST_BRIDGE_TEST_HDRS := $(HOST_DIR)/gdi_host_bridge.h $(wildcard runtime/include/d2r/*.h)

$(BUILD_DIR)/gdi_host_bridge_test: $(HOST_BRIDGE_TEST_SRC) $(HOST_BRIDGE_TEST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -pedantic -Iruntime/include -I$(HOST_DIR) \
		-o $@ $(HOST_BRIDGE_TEST_SRC) -pthread

test-gdi-host-bridge: $(BUILD_DIR)/gdi_host_bridge_test
	$(BUILD_DIR)/gdi_host_bridge_test

HOST_USER32_INPUT_TEST_SRC := tests/claude_wave4/user32_host_input_test.c \
                             $(HOST_DIR)/user32_host_input.c $(HOST_DIR)/sdl_input.c \
                             runtime/src/user32shim.c runtime/src/address_space.c
HOST_USER32_INPUT_TEST_HDRS := $(HOST_DIR)/user32_host_input.h $(HOST_HDRS) \
                              $(wildcard runtime/include/d2r/*.h)

$(BUILD_DIR)/user32_host_input_test: $(HOST_USER32_INPUT_TEST_SRC) $(HOST_USER32_INPUT_TEST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -pedantic $(HOST_CFLAGS) -Iruntime/include -I$(HOST_DIR) \
		-o $@ $(HOST_USER32_INPUT_TEST_SRC) $(HOST_LIBS) -pthread

test-user32-host-input: $(BUILD_DIR)/user32_host_input_test
	$(BUILD_DIR)/user32_host_input_test

# The game-state reader and the selected-unit override, against a made-up
# game image (no game data, no window).
GAME_CONTROL_TEST_SRC := $(HOST_DIR)/game_control_test.c $(HOST_DIR)/game_control.c \
                         runtime/src/cpu.c runtime/src/address_space.c
GAME_CONTROL_TEST_HDRS := $(HOST_DIR)/game_control.h $(wildcard runtime/include/d2r/*.h)

$(BUILD_DIR)/game_control_test: $(GAME_CONTROL_TEST_SRC) $(GAME_CONTROL_TEST_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -Iruntime/include -I$(HOST_DIR) \
		-o $@ $(GAME_CONTROL_TEST_SRC) -lm

.PHONY: test-game-control
test-game-control: $(BUILD_DIR)/game_control_test
	$(BUILD_DIR)/game_control_test

test-gdi-host-bridge-sdl: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -pedantic $(HOST_CFLAGS) -DD2R_GDI_BRIDGE_TEST_SDL \
		-Iruntime/include -I$(HOST_DIR) -o $(BUILD_DIR)/gdi_host_bridge_sdl_test \
		$(HOST_BRIDGE_TEST_SRC) $(HOST_DIR)/sdl_video.c $(HOST_DIR)/sdl_input.c \
		$(HOST_LIBS) -pthread
	mkdir -p $(BUILD_DIR)/gdi_host_bridge_sdl_fixtures
	D2R_GDI_BRIDGE_OUT=$(BUILD_DIR)/gdi_host_bridge_sdl_fixtures $(BUILD_DIR)/gdi_host_bridge_sdl_test

test-host-bridge-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) -O1 -Werror -pedantic -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all \
		-Iruntime/include -I$(HOST_DIR) -o $(BUILD_DIR)/gdi_host_bridge_test_san \
		$(HOST_BRIDGE_TEST_SRC) -pthread
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/gdi_host_bridge_test_san
	$(CC) $(CFLAGS) -O1 -Werror -pedantic -fno-omit-frame-pointer \
		-fsanitize=address,undefined -fno-sanitize-recover=all $(HOST_CFLAGS) \
		-Iruntime/include -I$(HOST_DIR) -o $(BUILD_DIR)/user32_host_input_test_san \
		$(HOST_USER32_INPUT_TEST_SRC) $(HOST_LIBS) -pthread
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
		$(BUILD_DIR)/user32_host_input_test_san

# --- d2r_view: asset viewer (MPQ/dir -> DC6/DCC -> indexed surface ->
# palette LUT -> d2r_video_backend). Integration test of the decoders +
# video backend with real game assets; see docs/platform/ASSET_VIEW.md.
# Needs zlib + bzip2 for the MPQ decompressors (same as $(BUILD_DIR)/%_test mpq).
VIEW_SRCS := $(HOST_DIR)/asset_view.c $(HOST_DIR)/sdl_video.c \
             $(HOST_DIR)/sdl_input.c \
             runtime/src/palette.c runtime/src/dc6.c runtime/src/dcc.c \
             runtime/src/d2pal.c runtime/src/raster.c runtime/src/mpq.c
VIEW_HDRS := $(HOST_DIR)/asset_view.h $(HOST_HDRS) \
             runtime/include/d2r/d2pal.h runtime/include/d2r/dc6.h \
             runtime/include/d2r/dcc.h runtime/include/d2r/mpq.h \
             runtime/include/d2r/raster.h runtime/include/d2r/video_driver.h

$(BUILD_DIR)/d2r_view: $(VIEW_SRCS) $(VIEW_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(HOST_CFLAGS) -DD2R_VIEW_STANDALONE -Iruntime/include \
	    -o $@ $(filter %.c,$^) $(HOST_LIBS) -lz -lbz2

.PHONY: view
view: $(BUILD_DIR)/d2r_view
	@echo "view: try SDL_VIDEO_DRIVER=offscreen $(BUILD_DIR)/d2r_view --from-dir $(BUILD_DIR)/assets --menu --frames 1 --screenshot $(BUILD_DIR)/view_menu.ppm"

# --- d2r_cine: native cinematic player (FFmpeg Bink/Smacker decode ->
# SDL3 host present + audio; see docs/platform/CINEMATICS.md). FFmpeg is
# linked dynamically (LGPL): libavformat/libavcodec/libswscale/
# libswresample via pkg-config.
CINE_DIR    := $(HOST_DIR)
CINE_CFLAGS = $(shell pkg-config --cflags libavformat libavcodec \
                             libswscale libswresample libavutil)
CINE_LIBS   = $(shell pkg-config --libs libavformat libavcodec \
                             libswscale libswresample libavutil)
CINE_HDRS   := $(CINE_DIR)/cine.h

CINE_HOST_SRCS := $(CINE_DIR)/cine_ffmpeg.c $(CINE_DIR)/sdl_video.c \
                  $(CINE_DIR)/sdl_input.c
CINE_HOST_LIBS = $(HOST_LIBS) $(CINE_LIBS) -lm

$(BUILD_DIR)/d2r_cine: $(CINE_HOST_SRCS) $(CINE_HDRS) $(HOST_HDRS) \
                runtime/src/mpq.c runtime/include/d2r/mpq.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(HOST_CFLAGS) $(CINE_CFLAGS) -DD2R_CINE_CLI \
	    -Iruntime/include -o $@ $(CINE_HOST_SRCS) runtime/src/mpq.c \
	    $(CINE_HOST_LIBS) -lz -lbz2

# Player core unit test (memsrc/AVIO edge cases + fit/blit math) — no game
# data, no window, no SDL.
$(BUILD_DIR)/d2r_cine_test: $(CINE_DIR)/cine_test.c $(CINE_DIR)/cine_ffmpeg.c \
                     $(CINE_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -Werror -pedantic $(CINE_CFLAGS) -o $@ \
	    $(CINE_DIR)/cine_test.c $(CINE_DIR)/cine_ffmpeg.c $(CINE_LIBS)

.PHONY: cine test-cine-sanitize
cine:
	+@$(MAKE) --no-print-directory -k $(BUILD_DIR)/d2r_cine test-cine

# Data-free ASan/UBSan core checks. The binary itself must be instrumented.
.PHONY: test-cine test-cine-real-sanitize
test-cine: $(BUILD_DIR)/d2r_cine_test
	$(BUILD_DIR)/d2r_cine_test

test-cine-sanitize: | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -pedantic $(CINE_CFLAGS) \
	    -o $(BUILD_DIR)/d2r_cine_test_san $(CINE_DIR)/cine_test.c \
	    $(CINE_DIR)/cine_ffmpeg.c $(CINE_LIBS)
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
	    $(BUILD_DIR)/d2r_cine_test_san

# Optional real-data decode: requires the user's MPQs at CINE_MPQ_DIR.
CINE_MPQ_DIR ?= priv/game/1.14d
CINE_VIDEO ?= data\local\video\New_Bliz640x240.bik
test-cine-real-sanitize: test-cine-sanitize | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SANITIZE_FLAGS) -Werror -pedantic \
	    $(HOST_CFLAGS) $(CINE_CFLAGS) -DD2R_CINE_CLI -Iruntime/include \
	    -o $(BUILD_DIR)/d2r_cine_asan $(CINE_HOST_SRCS) runtime/src/mpq.c \
	    $(CINE_HOST_LIBS) -lz -lbz2
	ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 \
	    SDL_VIDEO_DRIVER=offscreen $(BUILD_DIR)/d2r_cine_asan --nopace \
	    --mpq-dir "$(CINE_MPQ_DIR)" --video '$(CINE_VIDEO)' \
	    --frames 90 --screenshot $(BUILD_DIR)/cine_asan.ppm \
	    --audio-dump $(BUILD_DIR)/cine_asan.wav

# --- d2r_sound: native audio stack smoke CLI (mixer + wavfile + MPQ ->
# SDL3 output or headless WAV dump). See docs/platform/AUDIO.md.
SOUND_SRCS := $(HOST_DIR)/sdl_audio.c runtime/src/mixer.c \
              runtime/src/wavfile.c runtime/src/mpq.c
SOUND_HDRS := $(HOST_DIR)/sdl_audio.h runtime/include/d2r/mixer.h \
              runtime/include/d2r/wavfile.h runtime/include/d2r/mpq.h

$(BUILD_DIR)/d2r_sound: $(SOUND_SRCS) $(SOUND_HDRS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(HOST_CFLAGS) -Werror -pedantic -DD2R_SOUND_CLI \
	    -Iruntime/include -I$(HOST_DIR) -o $@ $(SOUND_SRCS) \
	    $(HOST_LIBS) -lz -lbz2 -pthread

.PHONY: sound
sound: $(BUILD_DIR)/d2r_sound
	@echo "sound: $(BUILD_DIR)/d2r_sound --mpq-dir priv/game/1.14d --wav 'data\\global\\sfx\\cursor\\button.wav' --dump $(BUILD_DIR)/sound.wav --seconds 1"

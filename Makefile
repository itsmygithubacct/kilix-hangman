# Kilix Hangman - build, test, install.
.DEFAULT_GOAL := all

CC ?= cc
PYTHON ?= python3
INSTALL ?= install
CFLAGS ?= -O2 -g
LDFLAGS ?=
VERSION = 1.0.0
PREFIX ?= /usr/local
bindir ?= $(PREFIX)/bin
datadir ?= $(PREFIX)/share
gamesdatadir ?= $(datadir)/kilix-hangman
docdir ?= $(datadir)/doc/kilix-hangman
mandir ?= $(datadir)/man
DESTDIR ?=

BUILD_DIR ?= build
BIN_DIR ?= bin
BIN = $(BIN_DIR)/kilix-hangman

KILIX_GAME_SDK_DIR ?= third_party/kilix-game-sdk
KILIX_GAME_KIT_BUILD_DIR ?= $(abspath $(BUILD_DIR))/kilix-game-kit
KILIX_ASSETS_BUILD_DIR ?= $(abspath $(BUILD_DIR))/kilix-assets
include $(KILIX_GAME_SDK_DIR)/mk/kilix-game-sdk.mk
include $(KILIX_GAME_KIT_DIR)/mk/game-kit.mk
include $(KILIX_ASSETS_DIR)/mk/kilix-assets.mk

WARNINGS = -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wformat=2 \
	-Wstrict-prototypes -Wmissing-prototypes -Wno-sign-conversion
override CPPFLAGS += -Iinclude $(KILIX_GAME_KIT_CPPFLAGS) $(KILIX_ASSETS_CPPFLAGS) \
	-DHM_VERSION='"$(VERSION)"' -DHM_DATA_DIR='"$(gamesdatadir)"'
override CFLAGS += -std=c11 $(WARNINGS) -MMD -MP $(EXTRA_CFLAGS)
override LDLIBS += $(KILIX_ASSETS_LDLIBS) $(KILIX_GAME_KIT_LDLIBS) -lm

# Optional native Wayland/EGL/GLES presentation; scalar Kitty graphics always builds.
ENABLE_GPU ?= auto
GPU_PACKAGES = wayland-client wayland-egl wayland-protocols xkbcommon egl glesv2
GPU_CAPABLE := $(shell pkg-config --exists $(GPU_PACKAGES) >/dev/null 2>&1 && \
	command -v wayland-scanner >/dev/null 2>&1 && echo 1 || echo 0)
ifeq ($(ENABLE_GPU),1)
ifeq ($(GPU_CAPABLE),0)
$(error ENABLE_GPU=1 requires $(GPU_PACKAGES) and wayland-scanner)
endif
GPU_ENABLED := 1
else ifeq ($(ENABLE_GPU),0)
GPU_ENABLED := 0
else
GPU_ENABLED := $(GPU_CAPABLE)
endif

GPU_SRC = src/gpu_wayland.c
GPU_STUB = src/gpu_stub.c
CORE_SRC = $(filter-out $(GPU_SRC) $(GPU_STUB) src/main.c,$(wildcard src/*.c))
GEN_DIR = $(BUILD_DIR)/generated
ifeq ($(GPU_ENABLED),1)
XDG_XML = $(shell pkg-config --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
GPU_GEN_H = $(GEN_DIR)/xdg-shell-client-protocol.h
GPU_GEN_C = $(GEN_DIR)/xdg-shell-protocol.c
GPU_OBJ = $(BUILD_DIR)/src/gpu_wayland.o $(BUILD_DIR)/generated/xdg-shell-protocol.o
override CPPFLAGS += -DHM_HAVE_GPU=1 -I$(GEN_DIR) $(shell pkg-config --cflags $(GPU_PACKAGES))
GPU_LIBS = $(shell pkg-config --libs $(GPU_PACKAGES))
else
GPU_OBJ = $(BUILD_DIR)/src/gpu_stub.o
GPU_LIBS =
endif

CORE_OBJ = $(patsubst %.c,$(BUILD_DIR)/%.o,$(CORE_SRC))
MAIN_OBJ = $(BUILD_DIR)/src/main.o
DEPS = $(CORE_OBJ:.o=.d) $(MAIN_OBJ:.o=.d) $(GPU_OBJ:.o=.d)
SDK_LIBS = $(KILIX_ASSETS_LIB) $(KILIX_GAME_KIT_LIB)

TEST_SRC = $(wildcard tests/test_*.c)
TEST_BINS = $(patsubst tests/%.c,$(BUILD_DIR)/tests/%,$(TEST_SRC))
AUDIO_TOOL = $(BUILD_DIR)/tools/gen_audio

all: $(BIN)

$(BIN): $(CORE_OBJ) $(MAIN_OBJ) $(GPU_OBJ) $(SDK_LIBS) | $(BIN_DIR)
	$(CC) $(LDFLAGS) -o $@ $(CORE_OBJ) $(MAIN_OBJ) $(GPU_OBJ) $(SDK_LIBS) $(GPU_LIBS) $(LDLIBS)

$(BIN_DIR) $(BUILD_DIR)/src $(BUILD_DIR)/tests $(BUILD_DIR)/tools $(GEN_DIR):
	mkdir -p $@

$(BUILD_DIR)/src/%.o: src/%.c | $(BUILD_DIR)/src
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

ifeq ($(GPU_ENABLED),1)
$(GPU_GEN_H): | $(GEN_DIR)
	wayland-scanner client-header $(XDG_XML) $@
$(GPU_GEN_C): | $(GEN_DIR)
	wayland-scanner private-code $(XDG_XML) $@
$(BUILD_DIR)/generated/xdg-shell-protocol.o: $(GPU_GEN_C) $(GPU_GEN_H)
	$(CC) $(CPPFLAGS) -std=c11 -O2 -w -c $< -o $@
$(BUILD_DIR)/src/gpu_wayland.o: src/gpu_wayland.c $(GPU_GEN_H) | $(BUILD_DIR)/src
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@
endif

$(CORE_OBJ) $(MAIN_OBJ) $(GPU_OBJ): $(SDK_LIBS)

$(BUILD_DIR)/tests/%: tests/%.c $(CORE_OBJ) $(GPU_OBJ) $(SDK_LIBS) | $(BUILD_DIR)/tests
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(CORE_OBJ) $(GPU_OBJ) $(SDK_LIBS) $(GPU_LIBS) $(LDLIBS)

$(AUDIO_TOOL): tools/gen_audio.c $(CORE_OBJ) $(GPU_OBJ) $(SDK_LIBS) | $(BUILD_DIR)/tools
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(CORE_OBJ) $(GPU_OBJ) $(SDK_LIBS) $(GPU_LIBS) $(LDLIBS)

# ---- tests -------------------------------------------------------------
test: $(BIN) $(TEST_BINS)
	@set -e; for t in $(TEST_BINS); do echo "== $$t"; $$t; done
	@$(MAKE) --no-print-directory check-audio
	@sh tests/cli.sh $(BIN)
	$(PYTHON) tests/pty_check.py $(BIN)
	@echo "all tests passed"

test-rules: $(BUILD_DIR)/tests/test_rules
	$<
test-app: $(BUILD_DIR)/tests/test_app
	$<

generate-audio: $(AUDIO_TOOL)
	$(AUDIO_TOOL) assets/audio

check-audio: $(AUDIO_TOOL)
	@set -e; dir=$$(mktemp -d); trap 'rm -f "$$dir"/*.wav; rmdir "$$dir"' EXIT; \
	$(AUDIO_TOOL) "$$dir"; \
	for f in "$$dir"/*.wav; do cmp -s "$$f" "assets/audio/$$(basename "$$f")" || \
		{ echo "audio drift: $$(basename "$$f") (run make generate-audio)"; exit 1; }; done; \
	echo "audio assets match generator"

sanitize:
	$(MAKE) BUILD_DIR=$(BUILD_DIR)/sanitize BIN_DIR=$(BUILD_DIR)/sanitize/bin ENABLE_GPU=0 \
		EXTRA_CFLAGS="-O1 -fsanitize=address,undefined -fno-omit-frame-pointer" \
		LDFLAGS="-fsanitize=address,undefined" test

test-clang:
	$(MAKE) BUILD_DIR=$(BUILD_DIR)/clang BIN_DIR=$(BUILD_DIR)/clang/bin CC=clang \
		EXTRA_CFLAGS="-Werror" test

# ---- install -----------------------------------------------------------
DATA_FILES = $(wildcard assets/art/*.png) $(wildcard assets/audio/*.wav)
DOC_FILES = README.md CHANGELOG.md LICENSE docs/HOW-TO-PLAY.md docs/CONTROLS.md

install: $(BIN)
	$(INSTALL) -d $(DESTDIR)$(bindir) $(DESTDIR)$(gamesdatadir)/assets/art \
		$(DESTDIR)$(gamesdatadir)/assets/audio \
		$(DESTDIR)$(docdir) $(DESTDIR)$(mandir)/man6
	$(INSTALL) -m 0755 $(BIN) $(DESTDIR)$(bindir)/kilix-hangman
	$(INSTALL) -m 0644 $(wildcard assets/art/*.png) assets/art/prompts.json assets/art/PROVENANCE.md $(DESTDIR)$(gamesdatadir)/assets/art
	$(INSTALL) -m 0644 $(wildcard assets/audio/*.wav) assets/audio/PROVENANCE.md $(DESTDIR)$(gamesdatadir)/assets/audio
	$(INSTALL) -m 0644 $(DOC_FILES) $(DESTDIR)$(docdir)
	$(INSTALL) -m 0644 docs/kilix-hangman.6 $(DESTDIR)$(mandir)/man6

uninstall:
	rm -f $(DESTDIR)$(bindir)/kilix-hangman $(DESTDIR)$(mandir)/man6/kilix-hangman.6
	rm -f $(addprefix $(DESTDIR)$(gamesdatadir)/,$(DATA_FILES) assets/art/prompts.json assets/art/PROVENANCE.md \
		assets/audio/PROVENANCE.md)
	rm -f $(addprefix $(DESTDIR)$(docdir)/,$(notdir $(DOC_FILES)))
	-rmdir $(DESTDIR)$(gamesdatadir)/assets/art \
		$(DESTDIR)$(gamesdatadir)/assets/audio $(DESTDIR)$(gamesdatadir)/assets \
		$(DESTDIR)$(gamesdatadir) $(DESTDIR)$(docdir) 2>/dev/null

test-install: $(BIN)
	@set -e; stage=$$(mktemp -d); trap 'find "$$stage" -depth -type d -exec rmdir {} +' EXIT; \
	$(MAKE) --no-print-directory DESTDIR="$$stage" PREFIX=/usr install >/dev/null; \
	"$$stage/usr/bin/kilix-hangman" --version; \
	KILIX_HANGMAN_DATA_DIR="$$stage/usr/share/kilix-hangman" "$$stage/usr/bin/kilix-hangman" --asset-check; \
	$(MAKE) --no-print-directory DESTDIR="$$stage" PREFIX=/usr uninstall >/dev/null; \
	test -z "$$(find "$$stage" -type f)"; echo "install/uninstall ok"

clean:
	@case "$(BUILD_DIR)" in ""|/|.|..|/*) echo "refusing to clean BUILD_DIR='$(BUILD_DIR)'"; exit 2;; esac
	rm -f $(BIN)
	rm -r -f -- "$(BUILD_DIR)"

.PHONY: all test test-rules test-app generate-audio check-audio sanitize test-clang \
	install uninstall test-install clean
-include $(DEPS)

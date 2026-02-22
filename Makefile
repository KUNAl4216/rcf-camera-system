# ============================================================
# RCF Camera System - Makefile
# ============================================================
# Usage:
#   make all           Build everything (libraries + tests + app)
#   make mediaserver   Build the main application binary
#   make libs          Build libraries only
#   make tests         Build test programs only
#   make test          Build and run tests
#   make clean         Remove build artifacts
#
# Build modes:
#   make all                  (default: debug)
#   make all BUILD=release    (optimized, no debug)
# ============================================================

# ── Compiler Settings ─────────────────────────────────────────
CXX      := g++
AR       := ar
CXXSTD   := -std=c++17
WARNINGS := -Wall -Wextra -Wpedantic

# Build mode (debug or release)
BUILD ?= debug

ifeq ($(BUILD),release)
    OPTFLAGS := -O3 -DNDEBUG
    BUILD_DIR := build/release
else
    OPTFLAGS := -g -O0 -DDEBUG
    BUILD_DIR := build/debug
endif

# ── x264 Detection ───────────────────────────────────────────
X264_AVAILABLE := $(shell pkg-config --exists x264 2>/dev/null && echo 1 || echo 0)

ifeq ($(X264_AVAILABLE),1)
    X264_CFLAGS  := -DHAS_X264=1 $(shell pkg-config --cflags x264)
    X264_LDFLAGS := $(shell pkg-config --libs x264)
    $(info [INFO] x264 found: software encoding enabled)
else
    X264_CFLAGS  :=
    X264_LDFLAGS :=
    $(info [WARN] x264 not found: hardware encoding only)
endif

# ── Directories ──────────────────────────────────────────────
OBJ_DIR := $(BUILD_DIR)/obj
LIB_DIR := $(BUILD_DIR)/lib
BIN_DIR := $(BUILD_DIR)/bin

# ── Include Paths ────────────────────────────────────────────
INC_EXTERNAL := -I./external
INC_CONFIG   := -I./rcf-libconfig-lib/libconfig/inc
INC_CAMERA   := -I./rcf-camera-lib/inc
INC_MEDIA    := -I./rcf-media-server/inc
INC_NETWORK  := -I./rcf-network-server/inc

INC_ALL := $(INC_EXTERNAL) $(INC_CONFIG) $(INC_CAMERA) $(INC_MEDIA) $(INC_NETWORK)

# ── Common Flags ─────────────────────────────────────────────
CXXFLAGS := $(CXXSTD) $(WARNINGS) $(OPTFLAGS) $(INC_ALL) $(X264_CFLAGS)
LDFLAGS  := -L$(LIB_DIR) $(X264_LDFLAGS) -ljpeg -lpthread

# ============================================================
# Source Files
# ============================================================

# rcf-libconfig-lib
CONFIG_SRC := rcf-libconfig-lib/libconfig/src/config_manager.cpp
CONFIG_OBJ := $(OBJ_DIR)/config_manager.o
CONFIG_LIB := $(LIB_DIR)/librcf-libconfig.a

# rcf-camera-lib
CAMERA_SRC := rcf-camera-lib/src/v4l2_capture.cpp
CAMERA_OBJ := $(OBJ_DIR)/v4l2_capture.o
CAMERA_LIB := $(LIB_DIR)/librcf-camera.a

# rcf-media-server
MEDIA_OBJS := $(OBJ_DIR)/h264_encoder.o $(OBJ_DIR)/nal_parser.o
MEDIA_LIB  := $(LIB_DIR)/librcf-media.a

# rcf-network-server
NETWORK_OBJS := $(OBJ_DIR)/http_server.o $(OBJ_DIR)/mjpeg_streamer.o
NETWORK_LIB  := $(LIB_DIR)/librcf-network.a

# ============================================================
# Targets
# ============================================================

.PHONY: all libs tests test clean dirs mediaserver

all: libs tests mediaserver
	@echo ""
	@echo "=========================================="
	@echo "  Build complete ($(BUILD) mode)"
	@echo "  Libraries: $(LIB_DIR)/"
	@echo "  Binaries:  $(BIN_DIR)/"
	@echo ""
	@echo "  Run: $(BIN_DIR)/mediaserver.app"
	@echo "  Then open http://localhost:8080"
	@echo "=========================================="

libs: dirs $(CONFIG_LIB) $(CAMERA_LIB) $(MEDIA_LIB) $(NETWORK_LIB)

tests: libs $(BIN_DIR)/test_config $(BIN_DIR)/test_camera $(BIN_DIR)/test_encoder

dirs:
	@mkdir -p $(OBJ_DIR) $(LIB_DIR) $(BIN_DIR)

clean:
	rm -rf build/
	@echo "Build artifacts cleaned."

# ── Run Tests ────────────────────────────────────────────────
test: tests
	@echo ""
	@echo "=== Running test_config ==="
	cd $(BUILD_DIR) && $(abspath $(BIN_DIR)/test_config)
	@echo ""
	@echo "=== All tests completed ==="

# ============================================================
# Library: rcf-libconfig
# ============================================================

$(CONFIG_OBJ): $(CONFIG_SRC)
	@echo "[CXX] config_manager.cpp"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(CONFIG_LIB): $(CONFIG_OBJ)
	@echo "[AR]  librcf-libconfig.a"
	@$(AR) rcs $@ $^

# ============================================================
# Library: rcf-camera
# ============================================================

$(CAMERA_OBJ): $(CAMERA_SRC)
	@echo "[CXX] v4l2_capture.cpp"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(CAMERA_LIB): $(CAMERA_OBJ)
	@echo "[AR]  librcf-camera.a"
	@$(AR) rcs $@ $^

# ============================================================
# Library: rcf-media
# ============================================================

$(OBJ_DIR)/h264_encoder.o: rcf-media-server/src/h264_encoder.cpp
	@echo "[CXX] h264_encoder.cpp"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/nal_parser.o: rcf-media-server/src/nal_parser.cpp
	@echo "[CXX] nal_parser.cpp"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(MEDIA_LIB): $(MEDIA_OBJS)
	@echo "[AR]  librcf-media.a"
	@$(AR) rcs $@ $^

# ============================================================
# Library: rcf-network
# ============================================================

$(OBJ_DIR)/http_server.o: rcf-network-server/src/http_server.cpp
	@echo "[CXX] http_server.cpp"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(OBJ_DIR)/mjpeg_streamer.o: rcf-network-server/src/mjpeg_streamer.cpp
	@echo "[CXX] mjpeg_streamer.cpp"
	@$(CXX) $(CXXFLAGS) -c $< -o $@

$(NETWORK_LIB): $(NETWORK_OBJS)
	@echo "[AR]  librcf-network.a"
	@$(AR) rcs $@ $^

# ============================================================
# Main Application: mediaserver.app
# ============================================================

mediaserver: libs $(BIN_DIR)/mediaserver.app

$(BIN_DIR)/mediaserver.app: src/main.cpp $(NETWORK_LIB) $(MEDIA_LIB) $(CAMERA_LIB) $(CONFIG_LIB)
	@echo "[LINK] mediaserver.app"
	@$(CXX) $(CXXFLAGS) $< -o $@ -lrcf-network -lrcf-media -lrcf-camera -lrcf-libconfig $(LDFLAGS)
ifeq ($(BUILD),release)
	@strip $@
	@echo "[STRIP] mediaserver.app (release)"
endif

# ============================================================
# Test Programs
# ============================================================

$(BIN_DIR)/test_config: tests/test_config.cpp $(CONFIG_LIB)
	@echo "[LINK] test_config"
	@$(CXX) $(CXXFLAGS) $< -o $@ -lrcf-libconfig $(LDFLAGS)

$(BIN_DIR)/test_camera: tests/test_camera.cpp $(CAMERA_LIB) $(CONFIG_LIB)
	@echo "[LINK] test_camera"
	@$(CXX) $(CXXFLAGS) $< -o $@ -lrcf-camera -lrcf-libconfig $(LDFLAGS)

$(BIN_DIR)/test_encoder: tests/test_encoder.cpp $(MEDIA_LIB) $(CAMERA_LIB) $(CONFIG_LIB)
	@echo "[LINK] test_encoder"
	@$(CXX) $(CXXFLAGS) $< -o $@ -lrcf-media -lrcf-camera -lrcf-libconfig $(LDFLAGS)

# ============================================================
# Convenience targets
# ============================================================

test_config:  dirs $(BIN_DIR)/test_config
test_camera:  dirs $(BIN_DIR)/test_camera
test_encoder: dirs $(BIN_DIR)/test_encoder

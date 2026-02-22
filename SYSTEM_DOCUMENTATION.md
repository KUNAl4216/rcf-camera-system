# RCF Camera System - Technical Documentation

**Version:** 2.0
**Date:** 2026-02-21
**Classification:** Internal Engineering Documentation
**Target Platform:** Linux (Ubuntu 22.04+ / Raspberry Pi OS)

---

## Table of Contents

1. [Executive Summary](#1-executive-summary)
2. [Architecture Overview](#2-architecture-overview)
3. [Detailed Module Flow](#3-detailed-module-flow)
4. [Build Process](#4-build-process)
5. [Infrastructure Setup](#5-infrastructure-setup)
6. [Dependency Management](#6-dependency-management)
7. [Future Extension Guidelines](#7-future-extension-guidelines)

---

## 1. Executive Summary

### 1.1 Purpose

The RCF Camera System is a production-grade IP camera platform designed for
Raspberry Pi. It captures video from V4L2-compatible cameras, encodes frames
to H.264 in real-time using hardware acceleration (V4L2 M2M) or software
fallback (libx264), and provides infrastructure for RTSP streaming and REST
API control.

### 1.2 Current State

| Phase | Component | Status |
|-------|-----------|--------|
| Phase 1 | rcf-libconfig-lib (Configuration) | COMPLETE |
| Phase 1 | rcf-camera-lib (V4L2 Capture) | COMPLETE |
| Phase 2 | rcf-media-server (H.264 Encoding) | COMPLETE |
| Phase 3 | rcf-network-server (RTSP Streaming) | NOT STARTED |
| Phase 4 | rcf-system-server (REST API) | NOT STARTED |
| Phase 5 | Web UI (Browser Interface) | NOT STARTED |

### 1.3 Key Metrics

| Metric | Value |
|--------|-------|
| Total source files | 15 |
| Lines of code | ~2,700 |
| Static libraries | 3 |
| Test programs | 3 |
| Language standard | C++17 |
| Test pass rate | 100% |
| Encoding (software) | 640x480 @ ~10 FPS (laptop), 1080p target on Pi |
| Encoding bitrate | 2500 kbps (configurable) |

### 1.4 System Diagram (High Level)

```
 ┌──────────────┐     ┌───────────────┐     ┌─────────────────┐
 │   Camera     │────>│   Encoder     │────>│  RTSP Server    │───> Clients
 │  /dev/video0 │YUYV │  H.264 M2M   │H264 │  (Phase 3)      │
 └──────────────┘     │  or x264      │     └─────────────────┘
                      └───────┬───────┘
                              │
                      ┌───────▼───────┐     ┌─────────────────┐
                      │  Ring Buffer  │     │  REST API       │
                      │  (thread-safe)│     │  (Phase 4)      │
                      └───────────────┘     └─────────────────┘
                              │
                      ┌───────▼───────┐
                      │  Config Mgr   │
                      │  (JSON-based) │
                      └───────────────┘
```

---

## 2. Architecture Overview

### 2.1 Project Structure

```
camera_project/
├── CMakeLists.txt                          # Root build coordinator
├── Makefile                                # Direct build (no CMake required)
├── setup_environment.sh                    # Machine setup script
│
├── external/                               # Third-party dependencies
│   └── nlohmann/json.hpp                   #   Header-only JSON library
│
├── rcf-libconfig-lib/                      # [LIB] Configuration Management
│   ├── CMakeLists.txt                      #   Build: librcf-libconfig.a
│   └── libconfig/
│       ├── inc/
│       │   ├── config_common.h             #   Request type enums
│       │   └── config_manager.h            #   ConfigManager class (148 lines)
│       └── src/
│           └── config_manager.cpp          #   Implementation (239 lines)
│
├── rcf-camera-lib/                         # [LIB] V4L2 Camera Capture
│   ├── CMakeLists.txt                      #   Build: librcf-camera.a
│   ├── inc/
│   │   ├── camera_types.h                  #   Frame, VideoFormat, PixelFormat (60 lines)
│   │   └── v4l2_capture.h                  #   V4L2Capture class (149 lines)
│   └── src/
│       └── v4l2_capture.cpp                #   V4L2 implementation (415 lines)
│
├── rcf-media-server/                       # [LIB] H.264 Encoding
│   ├── CMakeLists.txt                      #   Build: librcf-media.a
│   ├── inc/
│   │   ├── media_types.h                   #   NALUnitType, EncoderConfig (64 lines)
│   │   ├── h264_encoder.h                  #   H264Encoder class (109 lines)
│   │   ├── nal_parser.h                    #   NALParser utilities (73 lines)
│   │   └── ring_buffer.h                   #   RingBuffer<T> template (143 lines)
│   └── src/
│       ├── h264_encoder.cpp                #   V4L2 M2M + x264 backends (694 lines)
│       └── nal_parser.cpp                  #   Annex B parser (124 lines)
│
├── rcf-network-server/                     # [PLACEHOLDER] RTSP Server
│   └── CMakeLists.txt
│
├── rcf-system-server/                      # [PLACEHOLDER] REST API
│   ├── CMakeLists.txt
│   └── systemserver/
│       ├── inc/
│       └── src/
│
├── tests/                                  # Test programs
│   ├── CMakeLists.txt
│   ├── test_config.cpp                     #   Config library tests (75 lines)
│   ├── test_camera.cpp                     #   Camera capture test (154 lines)
│   └── test_encoder.cpp                    #   Encoder integration test (204 lines)
│
├── camera_config.json                      # Runtime configuration
├── README.md                               # Project overview
├── PROGRESS.md                             # Development progress
└── SYSTEM_DOCUMENTATION.md                 # This document
```

### 2.2 Library Dependency Graph

```
                    ┌─────────────────┐
                    │   test_encoder   │
                    └───┬────┬────┬───┘
                        │    │    │
          ┌─────────────┘    │    └──────────────┐
          ▼                  ▼                   ▼
  ┌───────────────┐  ┌──────────────┐  ┌─────────────────┐
  │  rcf-media    │  │  rcf-camera  │  │  rcf-libconfig  │
  │  (encoder)    │  │  (capture)   │  │  (config)       │
  └───────┬───────┘  └──────┬───────┘  └────────┬────────┘
          │                 │                    │
          ├─ rcf-camera ────┘                    │
          ├─ Threads ────────────────────────────┤
          └─ x264 (optional)                     └─ nlohmann/json
                                                    (external/)
```

**Link order (critical):** `rcf-media` -> `rcf-camera` -> `rcf-libconfig` -> `-lx264` -> `-lpthread`

### 2.3 Design Principles

| Principle | Implementation |
|-----------|---------------|
| Modularity | Each subsystem is an independent static library |
| Zero-copy | MMAP buffers shared between kernel and user space |
| RAII | Destructors handle all resource cleanup |
| Thread safety | std::mutex on shared state (config, ring buffer) |
| Fail-safe | Hardware encoder unavailable? Auto-fallback to software |
| Non-copyable | Deleted copy constructors on all resource-owning classes |
| Config-driven | All parameters loaded from JSON at runtime |

---

## 3. Detailed Module Flow

### 3.1 Initialization Flow

```
main()
  │
  ├─[1]─► ConfigManager("camera_config.json")
  │         │
  │         ├── File exists?
  │         │   YES ──► Parse JSON into memory
  │         │   NO  ──► createDefaultConfig() → save to disk → load
  │         │
  │         └── Thread-safe reads via getInt/getString/getBool
  │
  ├─[2]─► V4L2Capture::init("/dev/video0", 640, 480, 30, YUYV)
  │         │
  │         ├── open() ──► O_RDWR | O_NONBLOCK
  │         ├── ioctl(VIDIOC_QUERYCAP) ──► Verify capture + streaming
  │         ├── ioctl(VIDIOC_S_FMT) ──► Set resolution & pixel format
  │         ├── ioctl(VIDIOC_S_PARM) ──► Set frame rate
  │         └── initMmap() ──► Allocate 4 kernel buffers, mmap() each
  │
  ├─[3]─► H264Encoder::init(config)
  │         │
  │         ├── Allocate YUYV→YUV420P conversion buffer
  │         │
  │         ├── [Try Hardware] Scan /dev/video11, /dev/video10
  │         │     ├── ioctl(VIDIOC_QUERYCAP) ──► Check V4L2_CAP_VIDEO_M2M_MPLANE
  │         │     ├── Set OUTPUT format: YUV420 (MPLANE)
  │         │     ├── Set CAPTURE format: H.264 (MPLANE)
  │         │     ├── Set controls: bitrate, GOP, profile
  │         │     ├── Request + mmap OUTPUT buffers
  │         │     ├── Request + mmap CAPTURE buffers
  │         │     ├── Queue all CAPTURE buffers
  │         │     └── STREAMON both queues
  │         │
  │         └── [Fallback Software] x264 init
  │               ├── x264_param_default_preset("ultrafast", "zerolatency")
  │               ├── Configure: resolution, bitrate, GOP, profile
  │               ├── x264_encoder_open()
  │               ├── x264_encoder_headers() ──► Extract SPS/PPS
  │               └── Allocate reusable x264_picture_t
  │
  └─[4]─► V4L2Capture::startCapture()
            ├── Queue all 4 mmap buffers (VIDIOC_QBUF × 4)
            └── ioctl(VIDIOC_STREAMON) ──► Camera starts delivering frames
```

### 3.2 Camera Capture Flow

```
                    KERNEL SPACE                         USER SPACE
                   ─────────────                        ───────────

    ┌──────────┐    ┌─────────────────────┐    ┌───────────────────┐
    │  Camera  │    │   V4L2 Driver       │    │  V4L2Capture      │
    │  Sensor  │───>│                     │    │    Object         │
    └──────────┘    │  Buffer Queue:      │    └─────────┬─────────┘
         DMA        │  [0] [1] [2] [3]    │              │
                    │   ▲         │       │              │
                    │   │   DMA   ▼       │              │
                    │   │  fills next     │              │
                    └───┼─────────────────┘              │
                        │                                │
                        │◄── mmap() shared memory ──────►│
                        │                                │
                        │                                │
    Cycle:              │                                │
                        │                                │
    1. select(fd) ──────┼───── blocks until ready ──────►│ getFrame()
                        │                                │
    2. VIDIOC_DQBUF ───►│  Driver gives filled buf[i] ──►│ Frame.data = buf[i]
                        │  with timestamp + size         │ Frame.timestamp_us
                        │                                │ Frame.sequence++
                        │                                │
    3. Application ─────┼────── processes frame ────────►│ encode / save / stream
                        │                                │
    4. VIDIOC_QBUF ────►│  Returns buf[i] to driver ◄───│ releaseFrame()
                        │  ready for next capture        │
                        │                                │
    ────────────────────┼── repeat ──────────────────────┼──────────
```

### 3.3 H.264 Encoding Flow

```
getFrame() returns raw YUYV frame
  │
  ▼
H264Encoder::encode(raw_frame, encoded_frame)
  │
  ├─[1]─► yuyvToYuv420p()
  │         │
  │         │  YUYV (packed, 4:2:2):     YUV420P (planar, 4:2:0):
  │         │  [Y0 U0 Y1 V0 ...]   ──►  [YYYY...] [UU...] [VV...]
  │         │                             full res   1/4     1/4
  │         │
  │         │  Input:  640×480×2 = 614,400 bytes
  │         │  Output: 640×480×1.5 = 460,800 bytes
  │         │
  ├─[2]─► Backend encode:
  │         │
  │         ├── [V4L2 M2M] (Raspberry Pi)
  │         │     ├── Copy YUV420P into OUTPUT buffer
  │         │     ├── VIDIOC_QBUF (OUTPUT) ──► Feed raw frame
  │         │     ├── VIDIOC_DQBUF (CAPTURE) ──► Get encoded data
  │         │     ├── Copy H.264 bitstream to EncodedFrame.data
  │         │     └── Re-queue CAPTURE buffer
  │         │
  │         └── [x264 Software] (Laptop)
  │               ├── Copy YUV420P into x264_picture_t planes
  │               ├── x264_encoder_encode() ──► Returns NAL units
  │               └── Concatenate NALs into EncodedFrame.data
  │
  ├─[3]─► NALParser::parse(encoded_data)
  │         │
  │         │  H.264 Annex B bitstream:
  │         │  [00 00 00 01] [67 ...SPS...] [00 00 00 01] [68 ...PPS...]
  │         │  [00 00 00 01] [65 ...IDR slice...] [00 00 01] [41 ...P slice...]
  │         │       ▲             ▲                    ▲          ▲
  │         │    start code    NAL header           start code  NAL header
  │         │                  (type=7)                         (type=1)
  │         │
  │         │  NAL type = header_byte & 0x1F
  │         │    1 = P-frame (NON_IDR_SLICE)
  │         │    5 = I-frame (IDR_SLICE) ──► keyframe
  │         │    7 = SPS (Sequence Parameter Set)
  │         │    8 = PPS (Picture Parameter Set)
  │         │
  │         └── Returns vector<NALUnit> with type + data pointers
  │
  ├─[4]─► Cache SPS/PPS on first keyframe (for RTSP SDP in Phase 3)
  │
  └─[5]─► Set encoded_frame.is_keyframe, .pts, .dts, .sequence
```

### 3.4 Configuration Loading Flow

```
ConfigManager config("camera_config.json")
  │
  ├──► load()
  │      │
  │      ├── std::ifstream open file
  │      │     │
  │      │     ├── SUCCESS ──► json::parse(stream) ──► m_config = parsed JSON
  │      │     │
  │      │     └── FAIL ──► createDefaultConfig()
  │      │                    │
  │      │                    ├── camera: {device, width, height, fps, format, ...}
  │      │                    ├── encoder: {codec, bitrate_kbps, gop_size, ...}
  │      │                    ├── rtsp: {port, stream_name, multicast, ...}
  │      │                    ├── network: {ipv4, subnet, gateway, dns, ...}
  │      │                    └── system: {log_level, storage_path, ...}
  │      │                    │
  │      │                    └── save() ──► Write JSON to disk
  │      │
  │      └── m_loaded = true
  │
  ├──► getInt("encoder.bitrate_kbps", 2500)
  │      │
  │      ├── std::lock_guard<std::mutex>(m_mutex)
  │      ├── navigateToKey("encoder.bitrate_kbps")
  │      │     │
  │      │     ├── Split by '.' ──► ["encoder", "bitrate_kbps"]
  │      │     ├── m_config["encoder"] ──► json object
  │      │     └── → ["bitrate_kbps"] ──► json value
  │      │
  │      ├── value.is_number_integer()? ──► return value
  │      └── else ──► return default (2500)
  │
  └──► save() ──► Pretty-print JSON (4-space indent) to file
```

### 3.5 Data Processing Flow (End-to-End)

```
┌──────────┐   YUYV    ┌──────────┐  YUV420P  ┌──────────┐  H.264   ┌──────────┐
│  Camera  │──────────>│  Format  │─────────>│ Encoder  │────────>│  Ring    │
│  Sensor  │ 614 KB/f  │ Convert  │ 460 KB/f │ (M2M or  │ ~10 KB/f│ Buffer   │
│ VIDIOC   │           │ YUYV→420 │          │  x264)   │         │ (N slots)│
└──────────┘           └──────────┘          └──────────┘         └────┬─────┘
                                                                       │
                                              ┌────────────────────────┤
                                              │                        │
                                              ▼                        ▼
                                        ┌──────────┐           ┌──────────┐
                                        │  File    │           │  RTSP    │
                                        │  Writer  │           │  Server  │
                                        │ .h264    │           │ (Phase 3)│
                                        └──────────┘           └──────────┘
```

### 3.6 Error Handling Flow

```
Every operation follows this pattern:

  bool operation() {
      │
      ├── Attempt operation
      │     │
      │     ├── SUCCESS ──► Continue
      │     │
      │     └── FAILURE
      │           ├── Log to stderr with errno/strerror
      │           ├── Cleanup partial state
      │           └── return false
      │
      └── return true
  }

Specific error recovery:

  Encoder init:
    V4L2 M2M fails ──► Try x264 software ──► Both fail ──► return false

  Camera format:
    Requested 1920x1080 ──► Driver returns 640x480 ──► Warning + continue

  Frame capture:
    select() timeout ──► return false (caller retries)
    EINTR (signal) ──► return false (caller checks g_running)
    EAGAIN ──► return false (non-blocking, retry)

  Config load:
    File missing ──► Create defaults + save
    Parse error ──► Log error + return false
```

---

## 4. Build Process

### 4.1 Direct Compilation (Without CMake)

This is the primary build method when CMake is not available.

#### Build Individual Libraries

```bash
# 1. Config library
g++ -std=c++17 -Wall -Wextra -c \
    -I./external \
    -I./rcf-libconfig-lib/libconfig/inc \
    -o build/config_manager.o \
    rcf-libconfig-lib/libconfig/src/config_manager.cpp

ar rcs build/librcf-libconfig.a build/config_manager.o

# 2. Camera library
g++ -std=c++17 -Wall -Wextra -c \
    -I./rcf-camera-lib/inc \
    -o build/v4l2_capture.o \
    rcf-camera-lib/src/v4l2_capture.cpp

ar rcs build/librcf-camera.a build/v4l2_capture.o

# 3. Media library
g++ -std=c++17 -Wall -Wextra -c \
    -DHAS_X264=1 \
    -I./rcf-media-server/inc \
    -I./rcf-camera-lib/inc \
    -o build/h264_encoder.o \
    rcf-media-server/src/h264_encoder.cpp

g++ -std=c++17 -Wall -Wextra -c \
    -I./rcf-media-server/inc \
    -o build/nal_parser.o \
    rcf-media-server/src/nal_parser.cpp

ar rcs build/librcf-media.a build/h264_encoder.o build/nal_parser.o
```

#### Build Test Programs

```bash
# test_config
g++ -std=c++17 -o build/test_config \
    tests/test_config.cpp \
    -Ibuild -I./external -I./rcf-libconfig-lib/libconfig/inc \
    -Lbuild -lrcf-libconfig -pthread

# test_camera
g++ -std=c++17 -o build/test_camera \
    tests/test_camera.cpp \
    -I./external -I./rcf-libconfig-lib/libconfig/inc -I./rcf-camera-lib/inc \
    -Lbuild -lrcf-camera -lrcf-libconfig -pthread

# test_encoder
g++ -std=c++17 -o build/test_encoder \
    tests/test_encoder.cpp \
    -DHAS_X264=1 \
    -I./external -I./rcf-libconfig-lib/libconfig/inc \
    -I./rcf-camera-lib/inc -I./rcf-media-server/inc \
    -Lbuild -lrcf-media -lrcf-camera -lrcf-libconfig \
    -lx264 -pthread
```

#### Build Final Binary (mediaserver.app)

```bash
# When main.cpp exists:
g++ -std=c++17 -O3 -DNDEBUG \
    -I./external \
    -I./rcf-libconfig-lib/libconfig/inc \
    -I./rcf-camera-lib/inc \
    -I./rcf-media-server/inc \
    -o mediaserver.app \
    src/main.cpp \
    -Lbuild -lrcf-media -lrcf-camera -lrcf-libconfig \
    -lx264 -pthread

# Strip symbols for release:
strip mediaserver.app
```

### 4.2 CMake Build (When Available)

```bash
# Debug build
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTS=ON
make -j$(nproc)

# Release build
mkdir -p release && cd release
cmake .. -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF
make -j$(nproc)
```

### 4.3 Makefile (Provided Separately)

A `Makefile` is included in the project root for convenience. See Section 4.5 for contents.

### 4.4 Build Targets Summary

| Target | Output | Description |
|--------|--------|-------------|
| `librcf-libconfig.a` | build/lib/ | Configuration library |
| `librcf-camera.a` | build/lib/ | Camera capture library |
| `librcf-media.a` | build/lib/ | H.264 encoder library |
| `test_config` | build/bin/ | Config test program |
| `test_camera` | build/bin/ | Camera test program |
| `test_encoder` | build/bin/ | Encoder test program |
| `mediaserver.app` | build/bin/ | Final application binary |

### 4.5 Static vs Shared Libraries

All libraries are built as **static archives (.a)** for:

- **Single binary deployment**: No runtime library path issues
- **Embedded systems**: Raspberry Pi doesn't need extra .so files installed
- **Version isolation**: Each build is self-contained
- **Performance**: No PLT/GOT overhead from dynamic linking

---

## 5. Infrastructure Setup

### 5.1 System Requirements

| Requirement | Minimum | Recommended |
|-------------|---------|-------------|
| OS | Ubuntu 22.04 / Raspberry Pi OS | Ubuntu 24.04 |
| Compiler | GCC 11+ or Clang 14+ | GCC 13+ |
| Kernel | 5.15+ | 6.1+ |
| RAM | 512 MB | 2 GB |
| Disk | 100 MB (build) | 500 MB |
| Camera | Any V4L2-compatible | USB UVC or Pi CSI |

### 5.2 Required Packages

| Package | Purpose | Required |
|---------|---------|----------|
| `build-essential` | GCC, make, libc headers | YES |
| `g++` | C++ compiler | YES |
| `libx264-dev` | H.264 software encoder | YES (for software fallback) |
| `pkg-config` | Library detection | YES |
| `v4l-utils` | V4L2 debugging tools | Recommended |
| `ffmpeg` | Video playback/verification | Recommended |
| `cmake` | Build system (optional) | Optional |
| `git` | Version control | Optional |
| `gdb` | Debugger | Development |
| `valgrind` | Memory leak detection | Development |

### 5.3 Setup Script

A complete `setup_environment.sh` script is provided in the project root.
Run it on a fresh Ubuntu machine:

```bash
chmod +x setup_environment.sh
./setup_environment.sh
```

See file contents in Section 5.4.

### 5.4 Manual Setup Steps

```bash
# 1. System update
sudo apt update && sudo apt upgrade -y

# 2. Core build tools
sudo apt install -y build-essential g++ pkg-config

# 3. H.264 software encoding
sudo apt install -y libx264-dev

# 4. Optional but recommended
sudo apt install -y cmake v4l-utils ffmpeg git gdb valgrind

# 5. Verify installation
g++ --version          # Should be 11+
pkg-config --modversion x264  # Should show version
v4l2-ctl --list-devices       # Should list cameras

# 6. Check camera access
ls -la /dev/video*
# If permission denied:
sudo usermod -aG video $USER
# Then logout and login again

# 7. Prepare build directory
cd /path/to/camera_project
mkdir -p build

# 8. Environment variables (add to ~/.bashrc)
export CAMERA_PROJECT_ROOT=/path/to/camera_project
export LD_LIBRARY_PATH=$CAMERA_PROJECT_ROOT/build:$LD_LIBRARY_PATH
```

### 5.5 Raspberry Pi Specific

```bash
# Pi-specific packages
sudo apt install -y libraspberrypi-dev

# Verify hardware encoder
v4l2-ctl --list-devices
# Should show: bcm2835-codec-encode (platform:bcm2835-codec)
# at /dev/video11

# Verify M2M capability
v4l2-ctl -d /dev/video11 --all 2>/dev/null | grep -i "m2m\|capabilities"

# Enable camera (older Pi OS)
sudo raspi-config  # → Interface Options → Camera → Enable
```

---

## 6. Dependency Management

### 6.1 System Dependencies

| Dependency | Header | Library | Why Needed |
|------------|--------|---------|------------|
| Linux V4L2 | `<linux/videodev2.h>` | (kernel) | Camera capture and M2M encoding |
| POSIX I/O | `<fcntl.h>`, `<unistd.h>` | (libc) | File descriptor operations |
| POSIX mmap | `<sys/mman.h>` | (libc) | Zero-copy buffer mapping |
| POSIX select | `<sys/select.h>` | (libc) | I/O multiplexing for frame waiting |
| POSIX ioctl | `<sys/ioctl.h>` | (libc) | Device control commands |
| pthreads | `<pthread.h>` | `-lpthread` | Thread safety (mutex, condition_variable) |
| errno | `<errno.h>` | (libc) | Error code reporting |

### 6.2 Third-Party Libraries

| Library | Version | Location | License | Why Needed |
|---------|---------|----------|---------|------------|
| nlohmann/json | 3.x | `external/nlohmann/json.hpp` | MIT | JSON config parsing |
| libx264 | 0.164+ | System (`libx264-dev`) | GPL v2 | Software H.264 encoding |

**nlohmann/json**: Header-only, no build step. Included directly in `external/`.

**libx264**: Optional at compile time. Detected via `pkg-config`. When not available,
only V4L2 M2M hardware encoding works. Controlled by `-DHAS_X264=1` compile flag.

### 6.3 Internal Libraries

| Library | Target Name | Public Headers | Depends On |
|---------|------------|----------------|------------|
| rcf-libconfig-lib | `rcf-libconfig` | config_manager.h, config_common.h | nlohmann/json, pthread |
| rcf-camera-lib | `rcf-camera` | camera_types.h, v4l2_capture.h | V4L2, pthread |
| rcf-media-server | `rcf-media` | media_types.h, h264_encoder.h, nal_parser.h, ring_buffer.h | rcf-camera, x264 (optional), pthread |

### 6.4 Dependency Matrix

```
                   nlohmann  V4L2   pthread   x264   rcf-     rcf-     rcf-
                   /json                             libconfig camera   media
                   ───────   ────   ───────   ────   ─────────────────────────
rcf-libconfig         X                        X
rcf-camera                    X       X
rcf-media                     X       X       opt                X
test_config                                           X
test_camera                                           X         X
test_encoder                                          X         X        X
```

### 6.5 Version Compatibility Notes

- **x264 API**: Uses `x264_param_default_preset`, `x264_encoder_encode`.
  API is stable across 0.15x-0.16x. The `-DX264_API_IMPORTS` flag is auto-added
  by pkg-config.
- **V4L2 M2M MPLANE API**: Requires kernel 4.x+ with CONFIG_VIDEO_V4L2 enabled.
  Raspberry Pi kernels have this by default.
- **nlohmann/json**: Any 3.x version works. The included copy is known-good.

---

## 7. Future Extension Guidelines

### 7.1 Adding a New Module

Follow this procedure to add a new module (e.g., `rcf-analytics`):

#### Step 1: Create directory structure

```bash
mkdir -p rcf-analytics/inc rcf-analytics/src
```

#### Step 2: Create CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.16)
project(rcf-analytics VERSION 1.0.0)

set(LIB_SOURCES src/analytics_engine.cpp)
set(LIB_HEADERS inc/analytics_engine.h)

add_library(rcf-analytics STATIC ${LIB_SOURCES} ${LIB_HEADERS})

target_include_directories(rcf-analytics
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/inc>
        $<INSTALL_INTERFACE:include>
)

# Link dependencies (only what you need)
target_link_libraries(rcf-analytics
    PUBLIC rcf-camera    # If you consume frames
    PUBLIC rcf-media     # If you consume encoded data
)

set_target_properties(rcf-analytics PROPERTIES VERSION ${PROJECT_VERSION})

install(TARGETS rcf-analytics
    ARCHIVE DESTINATION lib
    PUBLIC_HEADER DESTINATION include/rcf-analytics
)
```

#### Step 3: Register in root CMakeLists.txt

```cmake
add_subdirectory(rcf-analytics)
```

#### Step 4: Add test

```cmake
# In tests/CMakeLists.txt
add_executable(test_analytics test_analytics.cpp)
target_link_libraries(test_analytics rcf-analytics rcf-camera rcf-libconfig)
add_test(NAME AnalyticsTest COMMAND test_analytics)
```

#### Step 5: Update Makefile

Add compilation rules following the existing pattern.

### 7.2 Coding Standards

| Rule | Standard |
|------|----------|
| Language | C++17 (`-std=c++17`) |
| Naming: classes | `PascalCase` (e.g., `H264Encoder`) |
| Naming: methods | `camelCase` (e.g., `startCapture`) |
| Naming: members | `m_` prefix (e.g., `m_fd`, `m_streaming`) |
| Naming: constants | `UPPER_SNAKE_CASE` (e.g., `NUM_M2M_BUFFERS`) |
| Naming: files | `snake_case.cpp`, `snake_case.h` |
| Headers | `inc/` directory, `#ifndef GUARD_H` / `#define` / `#endif` |
| Sources | `src/` directory |
| Error output | `std::cerr` for errors, `std::cout` for info |
| Return values | `bool` for fallible operations (true = success) |
| Resource mgmt | RAII (acquire in constructor/init, release in destructor) |
| Copy control | Delete copy constructor and assignment for resource owners |
| Warnings | Compile with `-Wall -Wextra -Wpedantic`, zero warnings |
| Zero-init | Use `CLEAR(x)` macro (`memset(&x, 0, sizeof(x))`) for V4L2 structs |

### 7.3 Integration Rules for Future Phases

#### Phase 3: rcf-network-server (RTSP)

```
Integration point: RingBuffer<EncodedFrame>

  H264Encoder ──push──► RingBuffer ──pop──► RTSPServer
                                              │
                                              ├── getSPS()/getPPS() for SDP
                                              ├── NAL units for RTP packets
                                              └── PTS/DTS for timing

Recommended library: Live555
Link: target_link_libraries(rcf-network PUBLIC rcf-media live555)
```

#### Phase 4: rcf-system-server (REST API)

```
Integration point: Direct method calls

  REST API ──► ConfigManager (read/write settings)
  REST API ──► V4L2Capture (get capabilities, format)
  REST API ──► H264Encoder (get stats, SPS/PPS)

Recommended library: Crow or libmicrohttpd
```

#### Phase 5: Web UI

```
Integration point: WebSocket + REST API

  Browser ──WebSocket──► rcf-network-server (H.264 stream)
  Browser ──HTTP/REST──► rcf-system-server (control + status)
```

### 7.4 Module Interface Contract

Every new module MUST provide:

1. **Header file**: Public API in `inc/` with full documentation
2. **Static library**: Built via CMakeLists.txt as static archive
3. **Test program**: In `tests/` directory with meaningful assertions
4. **Error reporting**: `std::cerr` for errors, `bool` return for status
5. **Resource safety**: RAII cleanup in destructor, no resource leaks
6. **Thread safety**: Document if thread-safe or single-threaded only

### 7.5 Final Application Architecture (mediaserver.app)

```
┌─────────────────────────────────────────────────────────────────┐
│                        mediaserver.app                          │
│                                                                 │
│  ┌──────────┐   ┌──────────┐   ┌──────────┐   ┌────────────┐  │
│  │  Config   │   │  Camera  │   │ Encoder  │   │   RTSP     │  │
│  │  Manager  │   │  Capture │   │  H.264   │   │  Server    │  │
│  └──────────┘   └──────────┘   └──────────┘   └────────────┘  │
│       │               │              │               │         │
│       │               └──► Frame ───►│               │         │
│       │                              └──► H.264 ────►│         │
│       │                                              │         │
│  ┌──────────┐                                  ┌────────────┐  │
│  │   REST   │◄─── HTTP ──── Browser ──── WS ──►│  WebSocket │  │
│  │   API    │                                   │  Server    │  │
│  └──────────┘                                   └────────────┘  │
│                                                                 │
│  Libraries linked:                                              │
│    librcf-libconfig.a + librcf-camera.a + librcf-media.a       │
│    + librcf-network.a + librcf-system.a                        │
│    + libx264 + libpthread + liblive555                         │
└─────────────────────────────────────────────────────────────────┘
```

# RCF IP Camera System

Enterprise-grade IP camera system for Raspberry Pi with modular architecture.

## 🎯 Project Status

### ✅ Phase 1: Foundation (COMPLETED)

**1. rcf-libconfig-lib** - Configuration Management ✅
- JSON-based configuration system
- Thread-safe access
- Type-safe value retrieval (int, string, bool, double)
- Dot notation for nested keys (e.g., "camera.width")
- Auto-creation of default config
- Hot-reload capability

**2. rcf-camera-lib** - V4L2 Camera Capture ✅
- Low-level V4L2 interface
- MMAP buffer management (zero-copy)
- Multiple pixel format support (YUYV, MJPEG, H264, RGB24)
- Frame capture with timestamps
- Graceful error handling
- Camera capability detection

### 🚧 Phase 2: Encoding (TODO)

**3. rcf-media-server** - H.264 Encoder
- Hardware-accelerated H.264 encoding (V4L2 M2M)
- NAL unit parsing (SPS, PPS, I/P frames)
- Ring buffer for stream distribution
- PTS/DTS timestamp generation

### 🚧 Phase 3: Streaming (TODO)

**4. rcf-network-server** - RTSP Server
- Live555-based RTSP/RTP server
- Multi-client support
- SDP generation
- RTP packetization

### 🚧 Phase 4: Control Layer (TODO)

**5. rcf-system-server** - REST API
- HTTP REST API for system control
- Camera control endpoints
- System monitoring (CPU, memory, temperature)
- Configuration management

### 🚧 Phase 5: Web UI (TODO)

**6. Web UI** - Browser Interface
- HTML5/JavaScript interface
- WebSocket H.264 streaming
- Real-time controls
- System dashboard

---

## 📊 Current Test Results

### Camera Test (Laptop Webcam)
```
Camera: Integrated Camera: Integrated C
Driver: uvcvideo (USB Video Class)
Resolution: 640x480 (automatically adjusted from requested 1920x1080)
Format: YUYV (YUV 4:2:2 packed)
FPS: 30
Frame size: 614,400 bytes (640 × 480 × 2)
```

**Captured frames:** `frame_0.raw` to `frame_9.raw` (600KB each)

---

## 🏗️ Project Structure

```
camera_project/
├── external/
│   └── nlohmann/
│       └── json.hpp              # JSON library
│
├── rcf-libconfig-lib/            # Configuration library
│   ├── libconfig/
│   │   ├── inc/
│   │   │   ├── config_common.h  # Common enums
│   │   │   └── config_manager.h # Config API
│   │   └── src/
│   │       └── config_manager.cpp
│   └── CMakeLists.txt
│
├── rcf-camera-lib/               # Camera capture library
│   ├── inc/
│   │   ├── camera_types.h       # Frame, VideoFormat structs
│   │   └── v4l2_capture.h       # V4L2 capture class
│   ├── src/
│   │   └── v4l2_capture.cpp     # V4L2 implementation
│   └── CMakeLists.txt
│
├── rcf-media-server/             # H.264 encoder (TODO)
├── rcf-network-server/           # RTSP server (TODO)
├── rcf-system-server/            # REST API (TODO)
│
├── tests/
│   ├── test_config.cpp          # Config library test
│   └── test_camera.cpp          # Camera test
│
├── CMakeLists.txt               # Main build file
└── README.md                    # This file
```

---

## 🚀 Building & Running

### Compile (without CMake)

```bash
# Compile config test
g++ -std=c++17 -I./external -I./rcf-libconfig-lib/libconfig/inc \
    -o test_config tests/test_config.cpp \
    rcf-libconfig-lib/libconfig/src/config_manager.cpp -pthread

# Compile camera test
g++ -std=c++17 -I./external \
    -I./rcf-libconfig-lib/libconfig/inc \
    -I./rcf-camera-lib/inc \
    -o test_camera tests/test_camera.cpp \
    rcf-camera-lib/src/v4l2_capture.cpp \
    rcf-libconfig-lib/libconfig/src/config_manager.cpp -pthread
```

### Run Tests

```bash
# Test configuration library
./test_config

# Test camera capture (Ctrl+C to stop)
./test_camera
```

---

## 📝 Configuration File

`camera_config.json` (auto-generated):

```json
{
    "camera": {
        "device": "/dev/video0",
        "width": 1920,
        "height": 1080,
        "fps": 30,
        "format": "YUYV",
        "auto_exposure": true,
        "auto_white_balance": true
    },
    "encoder": {
        "codec": "h264_v4l2m2m",
        "bitrate_kbps": 2500,
        "gop_size": 60,
        "preset": "ultrafast",
        "profile": "baseline"
    },
    "rtsp": {
        "port": 8554,
        "stream_name": "camera",
        "enable_multicast": false
    },
    "network": {
        "ipv4_address": "192.168.1.100",
        "subnet_mask": "255.255.255.0",
        "gateway": "192.168.1.1",
        "dns_primary": "8.8.8.8"
    },
    "system": {
        "log_level": "INFO",
        "enable_processing": true,
        "storage_path": "/var/camera/recordings"
    }
}
```

---

## 🔧 Dependencies

### System Libraries
- **V4L2** (Video4Linux2) - Camera interface
- **pthread** - Threading support
- **C++17** - Modern C++ standard

### External Libraries
- **nlohmann/json** - JSON parsing (included)
- **Live555** - RTSP server (TODO - Phase 3)
- **libmicrohttpd** or **Crow** - HTTP server (TODO - Phase 4)

---

## 📋 API Examples

### Configuration API

```cpp
#include "config_manager.h"

ConfigManager config("config.json");

// Read values
int width = config.getInt("camera.width", 1920);
std::string device = config.getString("camera.device");
bool processing = config.getBool("system.enable_processing");

// Modify values
config.setInt("encoder.bitrate_kbps", 3000);
config.save();
```

### Camera API

```cpp
#include "v4l2_capture.h"

V4L2Capture camera;

// Initialize
camera.init("/dev/video0", 1920, 1080, 30, PixelFormat::YUYV);

// Start capture
camera.startCapture();

// Capture loop
Frame frame;
while (running) {
    if (camera.getFrame(frame, 1000)) {
        // Process frame.data (frame.size bytes)
        processFrame(frame);

        // Release back to driver
        camera.releaseFrame(frame);
    }
}

// Stop
camera.stopCapture();
```

---

## 🎯 Next Steps

1. **Install CMake** (optional, for better build management)
   ```bash
   sudo apt-get install cmake
   ```

2. **Visualize captured frames** (optional)
   - Convert YUYV to JPEG/PNG using OpenCV or FFmpeg
   - Or use `ffplay` to view raw frames:
   ```bash
   ffplay -f rawvideo -pixel_format yuyv422 -video_size 640x480 frame_0.raw
   ```

3. **Implement rcf-media-server** (Phase 2)
   - H.264 hardware encoder integration
   - NAL unit parsing
   - Stream buffering

4. **Deploy to Raspberry Pi**
   - Cross-compile or build natively
   - Test with CSI camera module
   - Benchmark performance

---

## 🐛 Known Issues

1. **Camera resolution negotiation**: Some cameras don't support 1920x1080 and automatically fall back to 640x480.
   - Solution: Query supported formats first with `getSupportedFormats()`

2. **FPS calculation**: Currently shows calculation rate, not actual capture rate.
   - Solution: Improve timing calculation in test program

---

## 📚 Technical Details

### V4L2 Buffer Management
- Uses **MMAP** (memory-mapped I/O) for zero-copy access
- Allocated 4 buffers for efficient streaming
- Automatic buffer queueing/dequeuing

### Pixel Format: YUYV (YUV 4:2:2)
- 2 bytes per pixel
- Y (luminance): 8 bits per pixel
- U, V (chrominance): Shared between 2 horizontal pixels
- Frame size: width × height × 2 bytes

### Thread Safety
- ConfigManager uses `std::mutex` for thread-safe access
- Camera can be accessed from multiple threads (read config, capture frames)

---

## 📖 References

- [V4L2 Documentation](https://www.kernel.org/doc/html/latest/userspace-api/media/v4l/v4l2.html)
- [nlohmann/json](https://github.com/nlohmann/json)
- [Live555](http://www.live555.com/)
- [RTSP RFC 2326](https://tools.ietf.org/html/rfc2326)
- [RTP/H.264 RFC 6184](https://tools.ietf.org/html/rfc6184)

---

**Project Start Date:** 2026-02-12
**Current Phase:** Phase 1 Complete ✅
**Next Milestone:** H.264 Encoding (Phase 2)

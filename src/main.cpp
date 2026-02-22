#include "v4l2_capture.h"
#include "config_manager.h"
#include "http_server.h"
#include "mjpeg_streamer.h"
#include <iostream>
#include <chrono>
#include <signal.h>
#include <sstream>

volatile bool g_running = true;

void signalHandler(int signal) {
    if (signal == SIGINT || signal == SIGTERM) {
        std::cout << "\nShutting down..." << std::endl;
        g_running = false;
    }
}

// ============================================================
// Embedded Web UI (compiled into binary, no separate files)
// ============================================================

static const char* WEB_UI_HTML = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>RCF Camera System</title>
<style>
  * { margin: 0; padding: 0; box-sizing: border-box; }
  body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif;
    background: #1a1a2e; color: #eee;
    display: flex; flex-direction: column; align-items: center;
    min-height: 100vh; padding: 20px;
  }
  h1 { color: #00d4ff; margin-bottom: 10px; font-size: 24px; }
  .subtitle { color: #888; margin-bottom: 20px; font-size: 14px; }
  .video-container {
    background: #000; border-radius: 12px; overflow: hidden;
    box-shadow: 0 8px 32px rgba(0,0,0,0.4);
    max-width: 100%; margin-bottom: 20px;
  }
  .video-container img {
    display: block; max-width: 100%; height: auto;
  }
  .status-bar {
    background: #16213e; border-radius: 8px; padding: 15px 25px;
    display: flex; gap: 30px; flex-wrap: wrap; justify-content: center;
  }
  .stat { text-align: center; }
  .stat-value { font-size: 20px; font-weight: bold; color: #00d4ff; }
  .stat-label { font-size: 12px; color: #888; margin-top: 2px; }
  .live-dot {
    display: inline-block; width: 10px; height: 10px;
    background: #ff4444; border-radius: 50%;
    animation: pulse 1s infinite;
  }
  @keyframes pulse {
    0%, 100% { opacity: 1; }
    50% { opacity: 0.4; }
  }
  .footer { margin-top: 20px; color: #555; font-size: 12px; }
</style>
</head>
<body>
  <h1><span class="live-dot"></span> RCF Camera System</h1>
  <p class="subtitle">Live Camera Feed</p>

  <div class="video-container">
    <img src="/stream" alt="Live Camera Feed" />
  </div>

  <div class="status-bar" id="status">
    <div class="stat"><div class="stat-value" id="resolution">--</div><div class="stat-label">Resolution</div></div>
    <div class="stat"><div class="stat-value" id="fps">--</div><div class="stat-label">FPS</div></div>
    <div class="stat"><div class="stat-value" id="encoder">--</div><div class="stat-label">Encoder</div></div>
    <div class="stat"><div class="stat-value" id="frames">--</div><div class="stat-label">Frames</div></div>
  </div>

  <p class="footer">RCF Camera System v1.0 | Ctrl+C in terminal to stop</p>

  <script>
    function updateStatus() {
      fetch('/api/status')
        .then(r => r.json())
        .then(d => {
          document.getElementById('resolution').textContent = d.width + 'x' + d.height;
          document.getElementById('fps').textContent = d.fps;
          document.getElementById('encoder').textContent = d.encoder || 'MJPEG';
          document.getElementById('frames').textContent = d.frames;
        })
        .catch(() => {});
    }
    setInterval(updateStatus, 2000);
    updateStatus();
  </script>
</body>
</html>
)HTML";

// ============================================================
// Main Application
// ============================================================

int main() {
    std::cout << "========================================" << std::endl;
    std::cout << "  RCF Camera System - Media Server" << std::endl;
    std::cout << "========================================" << std::endl;

    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    // Load configuration
    ConfigManager config("camera_config.json");
    if (!config.isLoaded()) {
        std::cerr << "Failed to load configuration" << std::endl;
        return 1;
    }

    // Camera parameters
    std::string device = config.getString("camera.device", "/dev/video0");
    int width  = config.getInt("camera.width", 640);
    int height = config.getInt("camera.height", 480);
    int fps    = config.getInt("camera.fps", 30);
    int port   = config.getInt("rtsp.port", 8080);

    // Initialize camera
    V4L2Capture camera;
    std::cout << "\nInitializing camera..." << std::endl;
    if (!camera.init(device, width, height, fps, PixelFormat::YUYV)) {
        std::cerr << "Failed to initialize camera" << std::endl;
        return 1;
    }

    // Get actual resolution (camera may negotiate different values)
    VideoFormat actual = camera.getCurrentFormat();
    width = actual.width;
    height = actual.height;

    // Create MJPEG streamer
    MJPEGStreamer streamer;

    // Create HTTP server
    HttpServer server;

    // Route: / → Web UI
    server.addRoute("/", [](int client_fd, const std::string& /*path*/) {
        HttpServer::sendResponse(client_fd, 200, "text/html", WEB_UI_HTML);
        ::close(client_fd);
    });

    // Route: /stream → MJPEG live stream
    server.addRoute("/stream", [&streamer, fps](int client_fd, const std::string& /*path*/) {
        // This blocks until client disconnects (runs in client thread)
        streamer.streamToClient(client_fd, fps);
    });

    // Route: /api/status → JSON status
    server.addRoute("/api/status", [&camera, &streamer, width, height, fps](int client_fd, const std::string& /*path*/) {
        std::ostringstream json;
        json << "{"
             << "\"width\":" << width << ","
             << "\"height\":" << height << ","
             << "\"fps\":" << fps << ","
             << "\"frames\":" << streamer.getFrameCount() << ","
             << "\"encoder\":\"MJPEG\","
             << "\"camera\":\"" << camera.getCapabilities().card << "\","
             << "\"streaming\":" << (camera.isStreaming() ? "true" : "false")
             << "}";
        HttpServer::sendResponse(client_fd, 200, "application/json", json.str());
        ::close(client_fd);
    });

    // Start HTTP server
    if (!server.start(port)) {
        std::cerr << "Failed to start HTTP server on port " << port << std::endl;
        return 1;
    }

    // Start camera capture
    if (!camera.startCapture()) {
        std::cerr << "Failed to start camera capture" << std::endl;
        return 1;
    }

    std::cout << "\n========================================" << std::endl;
    std::cout << "  Camera:  " << width << "x" << height << " @ " << fps << " fps" << std::endl;
    std::cout << "  Server:  http://localhost:" << port << std::endl;
    std::cout << "  Stream:  http://localhost:" << port << "/stream" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "\n  Open the URL above in your browser!" << std::endl;
    std::cout << "  Press Ctrl+C to stop.\n" << std::endl;

    // Main capture loop
    int frame_count = 0;
    auto start_time = std::chrono::steady_clock::now();

    while (g_running) {
        Frame frame;
        if (camera.getFrame(frame, 500)) {
            // Push frame to MJPEG streamer (converts to JPEG for browsers)
            streamer.pushFrame(frame.data, frame.width, frame.height);
            camera.releaseFrame(frame);

            frame_count++;

            // Print stats every 100 frames
            if (frame_count % 100 == 0) {
                auto now = std::chrono::steady_clock::now();
                double elapsed = std::chrono::duration<double>(now - start_time).count();
                double actual_fps = frame_count / elapsed;
                std::cout << "  Frames: " << frame_count
                          << " | FPS: " << (int)actual_fps
                          << " | Viewers: active" << std::endl;
            }
        }
    }

    // Cleanup
    std::cout << "\nStopping..." << std::endl;
    camera.stopCapture();
    server.stop();

    std::cout << "Total frames served: " << frame_count << std::endl;
    std::cout << "Goodbye!" << std::endl;
    return 0;
}

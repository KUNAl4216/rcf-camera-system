#include "v4l2_capture.h"
#include "config_manager.h"
#include <iostream>
#include <fstream>
#include <chrono>
#include <thread>
#include <signal.h>

volatile bool g_running = true;

void signalHandler(int signal) {
    if (signal == SIGINT) {
        std::cout << "\nInterrupt received, stopping..." << std::endl;
        g_running = false;
    }
}

std::string pixelFormatToString(PixelFormat format) {
    switch (format) {
        case PixelFormat::YUYV: return "YUYV";
        case PixelFormat::MJPEG: return "MJPEG";
        case PixelFormat::H264: return "H264";
        case PixelFormat::RGB24: return "RGB24";
        case PixelFormat::YUV420: return "YUV420";
        default: return "UNKNOWN";
    }
}

int main(int argc, char** argv) {
    std::cout << "=== RCF Camera Test ===" << std::endl;

    // Setup signal handler
    signal(SIGINT, signalHandler);

    // Load configuration
    ConfigManager config("camera_config.json");
    if (!config.isLoaded()) {
        std::cerr << "Failed to load config" << std::endl;
        return 1;
    }

    // Get camera parameters from config
    std::string device = config.getString("camera.device", "/dev/video0");
    int width = config.getInt("camera.width", 640);
    int height = config.getInt("camera.height", 480);
    int fps = config.getInt("camera.fps", 30);

    std::cout << "\nCamera parameters:" << std::endl;
    std::cout << "  Device: " << device << std::endl;
    std::cout << "  Resolution: " << width << "x" << height << std::endl;
    std::cout << "  FPS: " << fps << std::endl;

    // Initialize camera
    V4L2Capture camera;

    std::cout << "\nInitializing camera..." << std::endl;
    if (!camera.init(device, width, height, fps, PixelFormat::YUYV)) {
        std::cerr << "Failed to initialize camera" << std::endl;
        return 1;
    }

    // Print camera info
    CameraCapability cap = camera.getCapabilities();
    std::cout << "\nCamera information:" << std::endl;
    std::cout << "  Driver: " << cap.driver << std::endl;
    std::cout << "  Card: " << cap.card << std::endl;
    std::cout << "  Bus: " << cap.bus_info << std::endl;
    std::cout << "  Version: " << (cap.version >> 16) << "."
              << ((cap.version >> 8) & 0xFF) << "."
              << (cap.version & 0xFF) << std::endl;

    // Print current format
    VideoFormat fmt = camera.getCurrentFormat();
    std::cout << "\nCurrent format:" << std::endl;
    std::cout << "  Resolution: " << fmt.width << "x" << fmt.height << std::endl;
    std::cout << "  Format: " << pixelFormatToString(fmt.format) << std::endl;
    std::cout << "  FPS: " << fmt.fps << std::endl;

    // Start capture
    std::cout << "\nStarting capture..." << std::endl;
    if (!camera.startCapture()) {
        std::cerr << "Failed to start capture" << std::endl;
        return 1;
    }

    std::cout << "Capturing frames... (Press Ctrl+C to stop)" << std::endl;
    std::cout << "First 10 frames will be saved to files" << std::endl;

    // Capture loop
    int frame_count = 0;
    int save_count = 0;
    const int max_saves = 10;
    auto start_time = std::chrono::steady_clock::now();

    while (g_running) {
        Frame frame;

        if (camera.getFrame(frame, 1000)) {
            frame_count++;

            // Print stats every 30 frames
            if (frame_count % 30 == 0) {
                auto now = std::chrono::steady_clock::now();
                auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                    now - start_time).count();

                if (elapsed > 0) {
                    double actual_fps = static_cast<double>(frame_count) / elapsed;
                    std::cout << "Frame " << frame_count
                              << " | Size: " << frame.size << " bytes"
                              << " | FPS: " << actual_fps
                              << " | Seq: " << frame.sequence << std::endl;
                }
            }

            // Save first few frames
            if (save_count < max_saves) {
                std::string filename = "frame_" + std::to_string(save_count) + ".raw";
                std::ofstream file(filename, std::ios::binary);
                if (file.is_open()) {
                    file.write(reinterpret_cast<const char*>(frame.data), frame.size);
                    file.close();
                    std::cout << "Saved " << filename << " (" << frame.size << " bytes)" << std::endl;
                    save_count++;
                }
            }

            // Release frame back to driver
            camera.releaseFrame(frame);
        } else {
            std::cout << "." << std::flush;
        }
    }

    // Stop capture
    std::cout << "\n\nStopping capture..." << std::endl;
    camera.stopCapture();

    // Statistics
    auto end_time = std::chrono::steady_clock::now();
    auto total_time = std::chrono::duration_cast<std::chrono::seconds>(
        end_time - start_time).count();

    std::cout << "\n=== Statistics ===" << std::endl;
    std::cout << "Total frames: " << frame_count << std::endl;
    std::cout << "Total time: " << total_time << " seconds" << std::endl;
    if (total_time > 0) {
        std::cout << "Average FPS: " << (double)frame_count / total_time << std::endl;
    }
    std::cout << "Frames saved: " << save_count << std::endl;

    std::cout << "\n=== Test completed ===" << std::endl;
    return 0;
}

#include "v4l2_capture.h"
#include "h264_encoder.h"
#include "nal_parser.h"
#include "config_manager.h"
#include <iostream>
#include <fstream>
#include <chrono>
#include <signal.h>

volatile bool g_running = true;

void signalHandler(int signal) {
    if (signal == SIGINT) {
        std::cout << "\nInterrupt received, stopping..." << std::endl;
        g_running = false;
    }
}

int main() {
    std::cout << "=== RCF H.264 Encoder Test ===" << std::endl;

    signal(SIGINT, signalHandler);

    // Load configuration
    ConfigManager config("camera_config.json");
    if (!config.isLoaded()) {
        std::cerr << "Failed to load config" << std::endl;
        return 1;
    }

    // Camera parameters
    std::string device = config.getString("camera.device", "/dev/video0");
    int width = config.getInt("camera.width", 640);
    int height = config.getInt("camera.height", 480);
    int fps = config.getInt("camera.fps", 30);

    // Encoder parameters
    EncoderConfig enc_config;
    enc_config.width = width;
    enc_config.height = height;
    enc_config.fps = fps;
    enc_config.bitrate_kbps = config.getInt("encoder.bitrate_kbps", 2500);
    enc_config.gop_size = config.getInt("encoder.gop_size", 60);
    enc_config.profile = config.getString("encoder.profile", "baseline");
    enc_config.use_hardware = true;

    std::cout << "\nEncoder config:" << std::endl;
    std::cout << "  Resolution: " << enc_config.width << "x" << enc_config.height << std::endl;
    std::cout << "  FPS: " << enc_config.fps << std::endl;
    std::cout << "  Bitrate: " << enc_config.bitrate_kbps << " kbps" << std::endl;
    std::cout << "  GOP size: " << enc_config.gop_size << std::endl;
    std::cout << "  Profile: " << enc_config.profile << std::endl;

    // Initialize camera
    V4L2Capture camera;
    std::cout << "\nInitializing camera..." << std::endl;
    if (!camera.init(device, width, height, fps, PixelFormat::YUYV)) {
        std::cerr << "Failed to initialize camera" << std::endl;
        return 1;
    }

    // Update encoder config with actual camera resolution
    VideoFormat actual_fmt = camera.getCurrentFormat();
    enc_config.width = actual_fmt.width;
    enc_config.height = actual_fmt.height;

    // Initialize encoder
    H264Encoder encoder;
    std::cout << "\nInitializing encoder..." << std::endl;
    if (!encoder.init(enc_config)) {
        std::cerr << "Failed to initialize encoder" << std::endl;
        std::cerr << "Hint: Install libx264-dev for software encoding" << std::endl;
        return 1;
    }

    std::cout << "Encoder type: "
              << (encoder.isHardwareEncoder() ? "V4L2 M2M (hardware)" : "x264 (software)")
              << std::endl;

    // Start capture
    if (!camera.startCapture()) {
        std::cerr << "Failed to start capture" << std::endl;
        return 1;
    }

    // Open output file
    std::ofstream outfile("output.h264", std::ios::binary);
    if (!outfile.is_open()) {
        std::cerr << "Failed to open output.h264" << std::endl;
        return 1;
    }

    std::cout << "\nEncoding frames... (Press Ctrl+C to stop, or will stop after 100 frames)"
              << std::endl;

    // Encoding loop
    const int max_frames = 100;
    int captured = 0;
    int encoded = 0;
    int keyframes = 0;
    size_t total_bytes = 0;

    // NAL type counters
    int nal_sps = 0, nal_pps = 0, nal_idr = 0, nal_p = 0, nal_sei = 0, nal_other = 0;

    auto start_time = std::chrono::steady_clock::now();

    while (g_running && captured < max_frames) {
        Frame frame;

        if (!camera.getFrame(frame, 1000)) {
            continue;
        }

        captured++;

        // Encode
        EncodedFrame enc_frame;
        if (encoder.encode(frame, enc_frame)) {
            encoded++;
            total_bytes += enc_frame.data.size();

            // Write to file
            outfile.write(reinterpret_cast<const char*>(enc_frame.data.data()),
                         enc_frame.data.size());

            if (enc_frame.is_keyframe) {
                keyframes++;
            }

            // Count NAL types
            for (const auto& nal : enc_frame.nal_units) {
                switch (nal.type) {
                    case NALUnitType::SPS:           nal_sps++; break;
                    case NALUnitType::PPS:           nal_pps++; break;
                    case NALUnitType::IDR_SLICE:     nal_idr++; break;
                    case NALUnitType::NON_IDR_SLICE: nal_p++; break;
                    case NALUnitType::SEI:           nal_sei++; break;
                    default:                         nal_other++; break;
                }
            }

            // Progress every 10 frames
            if (encoded % 10 == 0) {
                std::cout << "  Encoded " << encoded << "/" << captured
                          << " frames (" << total_bytes / 1024 << " KB)" << std::endl;
            }
        }

        camera.releaseFrame(frame);
    }

    auto end_time = std::chrono::steady_clock::now();
    double elapsed = std::chrono::duration<double>(end_time - start_time).count();

    outfile.close();
    camera.stopCapture();

    // Print statistics
    std::cout << "\n=== Encoding Statistics ===" << std::endl;
    std::cout << "Encoder: "
              << (encoder.isHardwareEncoder() ? "V4L2 M2M (hardware)" : "x264 (software)")
              << std::endl;
    std::cout << "Frames captured: " << captured << std::endl;
    std::cout << "Frames encoded:  " << encoded << std::endl;
    std::cout << "Keyframes:       " << keyframes << std::endl;
    std::cout << "Total size:      " << total_bytes / 1024 << " KB" << std::endl;

    if (elapsed > 0 && encoded > 0) {
        double enc_fps = encoded / elapsed;
        double bitrate = (total_bytes * 8.0) / elapsed / 1000.0;
        double avg_frame_size = total_bytes / (double)encoded;

        std::cout << "Encoding FPS:    " << enc_fps << std::endl;
        std::cout << "Actual bitrate:  " << bitrate << " kbps" << std::endl;
        std::cout << "Avg frame size:  " << avg_frame_size << " bytes" << std::endl;
        std::cout << "Duration:        " << elapsed << " seconds" << std::endl;
    }

    std::cout << "\n--- NAL Unit Breakdown ---" << std::endl;
    std::cout << "SPS:      " << nal_sps << std::endl;
    std::cout << "PPS:      " << nal_pps << std::endl;
    std::cout << "IDR (I):  " << nal_idr << std::endl;
    std::cout << "P-frames: " << nal_p << std::endl;
    std::cout << "SEI:      " << nal_sei << std::endl;
    std::cout << "Other:    " << nal_other << std::endl;

    // Show SPS/PPS info
    const auto& sps = encoder.getSPS();
    const auto& pps = encoder.getPPS();
    if (!sps.empty()) {
        std::cout << "\nSPS cached: " << sps.size() << " bytes" << std::endl;
    }
    if (!pps.empty()) {
        std::cout << "PPS cached: " << pps.size() << " bytes" << std::endl;
    }

    std::cout << "\nOutput saved to: output.h264" << std::endl;
    std::cout << "Verify with: ffplay output.h264" << std::endl;
    std::cout << "Inspect with: ffprobe output.h264" << std::endl;

    std::cout << "\n=== Test completed ===" << std::endl;
    return 0;
}

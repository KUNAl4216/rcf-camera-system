#include "mjpeg_streamer.h"
#include <iostream>
#include <cstring>
#include <chrono>
#include <thread>
#include <unistd.h>
#include <sys/socket.h>
#include <jpeglib.h>

static const char* MJPEG_BOUNDARY = "mjpeg_frame_boundary";

MJPEGStreamer::MJPEGStreamer() : m_frame_count(0) {
}

MJPEGStreamer::~MJPEGStreamer() {
}

// ============================================================
// YUYV → RGB24 conversion
// ============================================================

static inline uint8_t clamp(int val) {
    if (val < 0) return 0;
    if (val > 255) return 255;
    return (uint8_t)val;
}

void MJPEGStreamer::yuyvToRgb(const uint8_t* yuyv, uint8_t* rgb,
                               int width, int height) {
    // YUYV: [Y0 U0 Y1 V0] [Y2 U2 Y3 V2] ...
    // Each 4 bytes → 2 pixels
    for (int i = 0; i < width * height; i += 2) {
        int yuyv_idx = i * 2;
        int y0 = yuyv[yuyv_idx + 0];
        int u  = yuyv[yuyv_idx + 1];
        int y1 = yuyv[yuyv_idx + 2];
        int v  = yuyv[yuyv_idx + 3];

        int c0 = y0 - 16;
        int c1 = y1 - 16;
        int d  = u - 128;
        int e  = v - 128;

        int rgb_idx = i * 3;
        // Pixel 0
        rgb[rgb_idx + 0] = clamp((298 * c0 + 409 * e + 128) >> 8);
        rgb[rgb_idx + 1] = clamp((298 * c0 - 100 * d - 208 * e + 128) >> 8);
        rgb[rgb_idx + 2] = clamp((298 * c0 + 516 * d + 128) >> 8);
        // Pixel 1
        rgb[rgb_idx + 3] = clamp((298 * c1 + 409 * e + 128) >> 8);
        rgb[rgb_idx + 4] = clamp((298 * c1 - 100 * d - 208 * e + 128) >> 8);
        rgb[rgb_idx + 5] = clamp((298 * c1 + 516 * d + 128) >> 8);
    }
}

// ============================================================
// RGB24 → JPEG compression
// ============================================================

bool MJPEGStreamer::rgbToJpeg(const uint8_t* rgb, int width, int height,
                               int quality, std::vector<uint8_t>& jpeg_out) {
    struct jpeg_compress_struct cinfo;
    struct jpeg_error_mgr jerr;

    cinfo.err = jpeg_std_error(&jerr);
    jpeg_create_compress(&cinfo);

    // Output to memory buffer
    unsigned char* out_buffer = nullptr;
    unsigned long out_size = 0;
    jpeg_mem_dest(&cinfo, &out_buffer, &out_size);

    cinfo.image_width = width;
    cinfo.image_height = height;
    cinfo.input_components = 3;
    cinfo.in_color_space = JCS_RGB;

    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, quality, TRUE);

    jpeg_start_compress(&cinfo, TRUE);

    // Write scanlines
    int row_stride = width * 3;
    while (cinfo.next_scanline < cinfo.image_height) {
        const uint8_t* row = rgb + cinfo.next_scanline * row_stride;
        JSAMPROW row_ptr = const_cast<JSAMPROW>(row);
        jpeg_write_scanlines(&cinfo, &row_ptr, 1);
    }

    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);

    // Copy to output vector
    jpeg_out.assign(out_buffer, out_buffer + out_size);
    free(out_buffer);

    return true;
}

// ============================================================
// Push frame (called from camera capture thread)
// ============================================================

void MJPEGStreamer::pushFrame(const uint8_t* yuyv_data, int width, int height,
                               int quality) {
    // Ensure RGB buffer is allocated
    size_t rgb_size = width * height * 3;
    if (m_rgb_buffer.size() != rgb_size) {
        m_rgb_buffer.resize(rgb_size);
    }

    // Convert YUYV → RGB
    yuyvToRgb(yuyv_data, m_rgb_buffer.data(), width, height);

    // Compress RGB → JPEG
    std::vector<uint8_t> jpeg;
    if (!rgbToJpeg(m_rgb_buffer.data(), width, height, quality, jpeg)) {
        std::cerr << "MJPEG: JPEG compression failed" << std::endl;
        return;
    }

    // Store latest JPEG (thread-safe)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_jpeg_buffer = std::move(jpeg);
    }

    m_frame_count++;
}

// ============================================================
// Get latest JPEG frame
// ============================================================

bool MJPEGStreamer::getLatestJPEG(std::vector<uint8_t>& jpeg_out) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_jpeg_buffer.empty()) {
        return false;
    }
    jpeg_out = m_jpeg_buffer;
    return true;
}

// ============================================================
// Stream MJPEG to HTTP client (blocking, runs in client thread)
// ============================================================

void MJPEGStreamer::streamToClient(int client_fd, int target_fps) {
    // Send multipart headers
    char header[256];
    snprintf(header, sizeof(header),
             "HTTP/1.1 200 OK\r\n"
             "Content-Type: multipart/x-mixed-replace; boundary=%s\r\n"
             "Cache-Control: no-cache, no-store\r\n"
             "Connection: close\r\n"
             "Access-Control-Allow-Origin: *\r\n"
             "\r\n",
             MJPEG_BOUNDARY);

    if (send(client_fd, header, strlen(header), MSG_NOSIGNAL) < 0) {
        ::close(client_fd);
        return;
    }

    auto frame_interval = std::chrono::milliseconds(1000 / target_fps);
    uint64_t last_frame = 0;

    while (true) {
        // Wait for new frame
        uint64_t current_frame = m_frame_count.load();
        if (current_frame == last_frame) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        last_frame = current_frame;

        // Get latest JPEG
        std::vector<uint8_t> jpeg;
        if (!getLatestJPEG(jpeg) || jpeg.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        // Send MJPEG frame part
        char part_header[256];
        snprintf(part_header, sizeof(part_header),
                 "--%s\r\n"
                 "Content-Type: image/jpeg\r\n"
                 "Content-Length: %zu\r\n"
                 "\r\n",
                 MJPEG_BOUNDARY, jpeg.size());

        // Send part header
        if (send(client_fd, part_header, strlen(part_header), MSG_NOSIGNAL) < 0) {
            break;  // Client disconnected
        }

        // Send JPEG data
        if (send(client_fd, jpeg.data(), jpeg.size(), MSG_NOSIGNAL) < 0) {
            break;  // Client disconnected
        }

        // Send part terminator
        const char* terminator = "\r\n";
        if (send(client_fd, terminator, 2, MSG_NOSIGNAL) < 0) {
            break;
        }

        // Pace to target FPS
        std::this_thread::sleep_for(frame_interval);
    }

    ::close(client_fd);
}

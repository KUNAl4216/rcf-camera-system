#ifndef MJPEG_STREAMER_H
#define MJPEG_STREAMER_H

#include <cstdint>
#include <vector>
#include <mutex>
#include <atomic>

/**
 * @brief MJPEG streamer - converts YUYV frames to JPEG and streams to HTTP clients
 *
 * Thread-safe: one producer (camera thread) pushes frames,
 * multiple consumers (HTTP client threads) read the latest JPEG.
 */
class MJPEGStreamer {
public:
    MJPEGStreamer();
    ~MJPEGStreamer();

    MJPEGStreamer(const MJPEGStreamer&) = delete;
    MJPEGStreamer& operator=(const MJPEGStreamer&) = delete;

    /**
     * @brief Push a YUYV frame - converts to JPEG and stores
     * @param yuyv_data Raw YUYV frame data
     * @param width Frame width
     * @param height Frame height
     * @param quality JPEG quality (1-100, default 80)
     */
    void pushFrame(const uint8_t* yuyv_data, int width, int height, int quality = 80);

    /**
     * @brief Get the latest JPEG frame
     * @param jpeg_out Output: JPEG data copied here
     * @return true if a frame was available
     */
    bool getLatestJPEG(std::vector<uint8_t>& jpeg_out);

    /**
     * @brief Stream MJPEG to a connected HTTP client (blocking)
     *
     * Sends multipart/x-mixed-replace stream until client disconnects.
     * Call this from the HTTP route handler.
     * @param client_fd Client socket
     * @param target_fps Target frame rate for streaming
     */
    void streamToClient(int client_fd, int target_fps = 30);

    /**
     * @brief Get current frame sequence number
     */
    uint64_t getFrameCount() const { return m_frame_count; }

private:
    /**
     * @brief Convert YUYV to RGB24 buffer
     */
    void yuyvToRgb(const uint8_t* yuyv, uint8_t* rgb, int width, int height);

    /**
     * @brief Compress RGB24 to JPEG
     */
    bool rgbToJpeg(const uint8_t* rgb, int width, int height, int quality,
                   std::vector<uint8_t>& jpeg_out);

    std::vector<uint8_t> m_jpeg_buffer;  // Latest JPEG frame
    std::vector<uint8_t> m_rgb_buffer;   // Reusable RGB conversion buffer
    mutable std::mutex m_mutex;
    std::atomic<uint64_t> m_frame_count;
};

#endif // MJPEG_STREAMER_H

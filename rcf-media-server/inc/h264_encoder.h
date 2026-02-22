#ifndef H264_ENCODER_H
#define H264_ENCODER_H

#include "media_types.h"
#include "camera_types.h"
#include <string>
#include <vector>
#include <cstdint>

/**
 * @brief H.264 video encoder
 *
 * Encodes raw YUYV frames from V4L2Capture into H.264 Annex B bitstream.
 *
 * Backends:
 *   1. V4L2 M2M hardware encoder (Raspberry Pi: /dev/video11)
 *   2. libx264 software encoder (fallback for development)
 *
 * Auto-detects available backend at init time.
 */
class H264Encoder {
public:
    H264Encoder();
    ~H264Encoder();

    // Non-copyable
    H264Encoder(const H264Encoder&) = delete;
    H264Encoder& operator=(const H264Encoder&) = delete;

    /**
     * @brief Initialize encoder
     * @param config Encoder configuration
     * @return true if encoder initialized (hardware or software)
     */
    bool init(const EncoderConfig& config);

    /**
     * @brief Encode one raw frame
     * @param raw_frame Input frame (YUYV format from camera)
     * @param encoded_frame Output encoded H.264 frame
     * @return true if encoding succeeded
     */
    bool encode(const Frame& raw_frame, EncodedFrame& encoded_frame);

    /**
     * @brief Get cached SPS for RTSP SDP generation
     */
    const std::vector<uint8_t>& getSPS() const { return m_sps; }

    /**
     * @brief Get cached PPS for RTSP SDP generation
     */
    const std::vector<uint8_t>& getPPS() const { return m_pps; }

    bool isInitialized() const { return m_initialized; }
    bool isHardwareEncoder() const { return m_hardware; }

    /**
     * @brief Close encoder and free resources
     */
    void close();

private:
    // --- V4L2 M2M backend ---
    bool initV4L2M2M(const EncoderConfig& config);
    bool encodeV4L2M2M(const uint8_t* yuv420p, size_t yuv_size,
                       EncodedFrame& encoded_frame);
    void closeV4L2M2M();

    // --- x264 software backend ---
    bool initSoftware(const EncoderConfig& config);
    bool encodeSoftware(const uint8_t* yuv420p, size_t yuv_size,
                        EncodedFrame& encoded_frame);
    void closeSoftware();

    // --- Pixel format conversion ---
    void yuyvToYuv420p(const uint8_t* yuyv, uint8_t* yuv420p,
                       int width, int height);

    // --- State ---
    EncoderConfig m_config;
    bool m_initialized;
    bool m_hardware;

    // V4L2 M2M members
    int m_encoder_fd;
    struct MmapBuffer {
        void* start;
        size_t length;
    };
    std::vector<MmapBuffer> m_output_buffers;   // Raw frames go in (OUTPUT queue)
    std::vector<MmapBuffer> m_capture_buffers;  // Encoded data comes out (CAPTURE queue)

    // x264 members (opaque to avoid header dependency)
    void* m_x264_encoder;   // x264_t*
    void* m_x264_pic;       // x264_picture_t* (reusable input picture)

    // YUV420P conversion buffer
    std::vector<uint8_t> m_yuv_buffer;

    // Cached SPS/PPS for RTSP
    std::vector<uint8_t> m_sps;
    std::vector<uint8_t> m_pps;

    // Timestamp/sequence tracking
    uint64_t m_frame_count;
};

#endif // H264_ENCODER_H

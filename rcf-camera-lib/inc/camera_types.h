#ifndef CAMERA_TYPES_H
#define CAMERA_TYPES_H

#include <cstdint>
#include <cstddef>
#include <string>

/**
 * @brief Pixel format enumeration
 */
enum class PixelFormat {
    UNKNOWN = 0,
    YUYV,           // YUV 4:2:2 packed
    MJPEG,          // Motion JPEG
    H264,           // H.264 compressed
    RGB24,          // RGB 24-bit
    YUV420          // YUV 4:2:0 planar
};

/**
 * @brief Video format information
 */
struct VideoFormat {
    PixelFormat format;
    int width;
    int height;
    int fps;
    std::string description;
};

/**
 * @brief Frame buffer structure
 */
struct Frame {
    uint8_t* data;              ///< Pointer to frame data
    size_t size;                ///< Size in bytes
    uint64_t timestamp_us;      ///< Timestamp in microseconds
    uint32_t sequence;          ///< Frame sequence number
    int width;                  ///< Frame width
    int height;                 ///< Frame height
    PixelFormat format;         ///< Pixel format

    Frame() : data(nullptr), size(0), timestamp_us(0),
              sequence(0), width(0), height(0),
              format(PixelFormat::UNKNOWN) {}
};

/**
 * @brief Camera capability information
 */
struct CameraCapability {
    std::string driver;
    std::string card;
    std::string bus_info;
    uint32_t version;
    bool can_capture;
    bool can_stream;
};

#endif // CAMERA_TYPES_H

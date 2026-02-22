#ifndef V4L2_CAPTURE_H
#define V4L2_CAPTURE_H

#include "camera_types.h"
#include <string>
#include <vector>
#include <memory>

/**
 * @brief V4L2 Camera Capture Interface
 *
 * Provides low-level V4L2 camera access with:
 * - Device initialization
 * - Format negotiation
 * - Buffer management (MMAP)
 * - Frame capture
 */
class V4L2Capture {
public:
    /**
     * @brief Constructor
     */
    V4L2Capture();

    /**
     * @brief Destructor
     */
    ~V4L2Capture();

    // Delete copy constructor and assignment
    V4L2Capture(const V4L2Capture&) = delete;
    V4L2Capture& operator=(const V4L2Capture&) = delete;

    /**
     * @brief Initialize camera device
     * @param device Device path (e.g., /dev/video0)
     * @param width Desired width
     * @param height Desired height
     * @param fps Desired frame rate
     * @param format Desired pixel format (default: YUYV)
     * @return true if successful
     */
    bool init(const std::string& device, int width, int height,
              int fps, PixelFormat format = PixelFormat::YUYV);

    /**
     * @brief Start video capture
     * @return true if successful
     */
    bool startCapture();

    /**
     * @brief Stop video capture
     */
    void stopCapture();

    /**
     * @brief Get one frame (blocking)
     * @param frame Output frame
     * @param timeout_ms Timeout in milliseconds (0 = infinite)
     * @return true if frame captured successfully
     */
    bool getFrame(Frame& frame, int timeout_ms = 1000);

    /**
     * @brief Release frame back to driver
     * @param frame Frame to release
     */
    void releaseFrame(const Frame& frame);

    /**
     * @brief Get camera capabilities
     * @return Camera capability info
     */
    CameraCapability getCapabilities() const;

    /**
     * @brief Get supported formats
     * @return List of supported video formats
     */
    std::vector<VideoFormat> getSupportedFormats();

    /**
     * @brief Get current format
     * @return Current video format
     */
    VideoFormat getCurrentFormat() const;

    /**
     * @brief Check if camera is open
     * @return true if open
     */
    bool isOpen() const { return m_fd >= 0; }

    /**
     * @brief Check if streaming
     * @return true if streaming
     */
    bool isStreaming() const { return m_streaming; }

    /**
     * @brief Close camera device
     */
    void close();

private:
    /**
     * @brief Open V4L2 device
     */
    bool openDevice(const std::string& device);

    /**
     * @brief Initialize MMAP buffers
     */
    bool initMmap();

    /**
     * @brief Cleanup MMAP buffers
     */
    void cleanupMmap();

    /**
     * @brief Convert V4L2 pixel format to PixelFormat enum
     */
    PixelFormat v4l2ToPixelFormat(uint32_t v4l2_format) const;

    /**
     * @brief Convert PixelFormat enum to V4L2 pixel format
     */
    uint32_t pixelFormatToV4l2(PixelFormat format) const;

    /**
     * @brief Buffer structure for MMAP
     */
    struct Buffer {
        void* start;
        size_t length;
    };

    int m_fd;                           ///< File descriptor
    std::string m_device;               ///< Device path
    std::vector<Buffer> m_buffers;      ///< MMAP buffers
    bool m_streaming;                   ///< Streaming state
    VideoFormat m_current_format;       ///< Current format
    CameraCapability m_capability;      ///< Camera capabilities
    uint32_t m_frame_sequence;          ///< Frame counter
};

#endif // V4L2_CAPTURE_H

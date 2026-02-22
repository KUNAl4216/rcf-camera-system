#include "v4l2_capture.h"
#include <iostream>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <linux/videodev2.h>
#include <errno.h>

#define CLEAR(x) memset(&(x), 0, sizeof(x))

V4L2Capture::V4L2Capture()
    : m_fd(-1), m_streaming(false), m_frame_sequence(0) {
}

V4L2Capture::~V4L2Capture() {
    close();
}

bool V4L2Capture::openDevice(const std::string& device) {
    m_device = device;

    // Open device with non-blocking mode
    m_fd = ::open(device.c_str(), O_RDWR | O_NONBLOCK, 0);

    if (m_fd < 0) {
        std::cerr << "Failed to open device " << device << ": "
                  << strerror(errno) << std::endl;
        return false;
    }

    // Query capabilities
    struct v4l2_capability cap;
    CLEAR(cap);

    if (ioctl(m_fd, VIDIOC_QUERYCAP, &cap) < 0) {
        std::cerr << "VIDIOC_QUERYCAP failed: " << strerror(errno) << std::endl;
        ::close(m_fd);
        m_fd = -1;
        return false;
    }

    // Store capabilities
    m_capability.driver = reinterpret_cast<const char*>(cap.driver);
    m_capability.card = reinterpret_cast<const char*>(cap.card);
    m_capability.bus_info = reinterpret_cast<const char*>(cap.bus_info);
    m_capability.version = cap.version;
    m_capability.can_capture = (cap.capabilities & V4L2_CAP_VIDEO_CAPTURE) != 0;
    m_capability.can_stream = (cap.capabilities & V4L2_CAP_STREAMING) != 0;

    std::cout << "Camera opened: " << m_capability.card << std::endl;
    std::cout << "Driver: " << m_capability.driver << std::endl;
    std::cout << "Bus: " << m_capability.bus_info << std::endl;

    if (!m_capability.can_capture) {
        std::cerr << "Device does not support video capture" << std::endl;
        ::close(m_fd);
        m_fd = -1;
        return false;
    }

    if (!m_capability.can_stream) {
        std::cerr << "Device does not support streaming I/O" << std::endl;
        ::close(m_fd);
        m_fd = -1;
        return false;
    }

    return true;
}

bool V4L2Capture::init(const std::string& device, int width, int height,
                       int fps, PixelFormat format) {
    if (!openDevice(device)) {
        return false;
    }

    // Set format
    struct v4l2_format fmt;
    CLEAR(fmt);

    fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    fmt.fmt.pix.width = width;
    fmt.fmt.pix.height = height;
    fmt.fmt.pix.pixelformat = pixelFormatToV4l2(format);
    fmt.fmt.pix.field = V4L2_FIELD_NONE;

    if (ioctl(m_fd, VIDIOC_S_FMT, &fmt) < 0) {
        std::cerr << "VIDIOC_S_FMT failed: " << strerror(errno) << std::endl;
        close();
        return false;
    }

    // Verify format (driver may change it)
    if (fmt.fmt.pix.width != (uint32_t)width || fmt.fmt.pix.height != (uint32_t)height) {
        std::cout << "Warning: Format changed to " << fmt.fmt.pix.width
                  << "x" << fmt.fmt.pix.height << std::endl;
    }

    // Store current format
    m_current_format.width = fmt.fmt.pix.width;
    m_current_format.height = fmt.fmt.pix.height;
    m_current_format.format = v4l2ToPixelFormat(fmt.fmt.pix.pixelformat);
    m_current_format.fps = fps;

    // Set frame rate
    struct v4l2_streamparm parm;
    CLEAR(parm);

    parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    parm.parm.capture.timeperframe.numerator = 1;
    parm.parm.capture.timeperframe.denominator = fps;

    if (ioctl(m_fd, VIDIOC_S_PARM, &parm) < 0) {
        std::cout << "Warning: Failed to set frame rate: " << strerror(errno) << std::endl;
    }

    // Initialize MMAP buffers
    if (!initMmap()) {
        close();
        return false;
    }

    std::cout << "Camera initialized: " << m_current_format.width << "x"
              << m_current_format.height << " @ " << fps << " fps" << std::endl;

    return true;
}

bool V4L2Capture::initMmap() {
    // Request buffers
    struct v4l2_requestbuffers req;
    CLEAR(req);

    req.count = 4;  // Request 4 buffers
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;

    if (ioctl(m_fd, VIDIOC_REQBUFS, &req) < 0) {
        std::cerr << "VIDIOC_REQBUFS failed: " << strerror(errno) << std::endl;
        return false;
    }

    if (req.count < 2) {
        std::cerr << "Insufficient buffer memory" << std::endl;
        return false;
    }

    m_buffers.resize(req.count);

    // Map buffers
    for (uint32_t i = 0; i < req.count; ++i) {
        struct v4l2_buffer buf;
        CLEAR(buf);

        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;

        if (ioctl(m_fd, VIDIOC_QUERYBUF, &buf) < 0) {
            std::cerr << "VIDIOC_QUERYBUF failed: " << strerror(errno) << std::endl;
            cleanupMmap();
            return false;
        }

        m_buffers[i].length = buf.length;
        m_buffers[i].start = mmap(NULL, buf.length,
                                   PROT_READ | PROT_WRITE,
                                   MAP_SHARED,
                                   m_fd, buf.m.offset);

        if (m_buffers[i].start == MAP_FAILED) {
            std::cerr << "mmap failed: " << strerror(errno) << std::endl;
            cleanupMmap();
            return false;
        }
    }

    std::cout << "Allocated " << m_buffers.size() << " MMAP buffers" << std::endl;
    return true;
}

void V4L2Capture::cleanupMmap() {
    for (auto& buffer : m_buffers) {
        if (buffer.start != nullptr && buffer.start != MAP_FAILED) {
            munmap(buffer.start, buffer.length);
        }
    }
    m_buffers.clear();
}

bool V4L2Capture::startCapture() {
    if (m_streaming) {
        return true;
    }

    // Queue all buffers
    for (size_t i = 0; i < m_buffers.size(); ++i) {
        struct v4l2_buffer buf;
        CLEAR(buf);

        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;

        if (ioctl(m_fd, VIDIOC_QBUF, &buf) < 0) {
            std::cerr << "VIDIOC_QBUF failed: " << strerror(errno) << std::endl;
            return false;
        }
    }

    // Start streaming
    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(m_fd, VIDIOC_STREAMON, &type) < 0) {
        std::cerr << "VIDIOC_STREAMON failed: " << strerror(errno) << std::endl;
        return false;
    }

    m_streaming = true;
    m_frame_sequence = 0;
    std::cout << "Streaming started" << std::endl;
    return true;
}

void V4L2Capture::stopCapture() {
    if (!m_streaming) {
        return;
    }

    enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (ioctl(m_fd, VIDIOC_STREAMOFF, &type) < 0) {
        std::cerr << "VIDIOC_STREAMOFF failed: " << strerror(errno) << std::endl;
    }

    m_streaming = false;
    std::cout << "Streaming stopped" << std::endl;
}

bool V4L2Capture::getFrame(Frame& frame, int timeout_ms) {
    if (!m_streaming) {
        std::cerr << "Not streaming" << std::endl;
        return false;
    }

    // Wait for frame with timeout
    fd_set fds;
    struct timeval tv;

    FD_ZERO(&fds);
    FD_SET(m_fd, &fds);

    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;

    int r = select(m_fd + 1, &fds, NULL, NULL, &tv);

    if (r < 0) {
        if (errno == EINTR) {
            return false;  // Interrupted
        }
        std::cerr << "select() failed: " << strerror(errno) << std::endl;
        return false;
    }

    if (r == 0) {
        // Timeout
        return false;
    }

    // Dequeue buffer
    struct v4l2_buffer buf;
    CLEAR(buf);

    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;

    if (ioctl(m_fd, VIDIOC_DQBUF, &buf) < 0) {
        if (errno == EAGAIN) {
            return false;
        }
        std::cerr << "VIDIOC_DQBUF failed: " << strerror(errno) << std::endl;
        return false;
    }

    // Fill frame structure
    frame.data = static_cast<uint8_t*>(m_buffers[buf.index].start);
    frame.size = buf.bytesused;
    frame.timestamp_us = buf.timestamp.tv_sec * 1000000ULL + buf.timestamp.tv_usec;
    frame.sequence = m_frame_sequence++;
    frame.width = m_current_format.width;
    frame.height = m_current_format.height;
    frame.format = m_current_format.format;

    // Note: Buffer needs to be requeued after use (call releaseFrame)

    return true;
}

void V4L2Capture::releaseFrame(const Frame& frame) {
    // Find buffer index
    int index = -1;
    for (size_t i = 0; i < m_buffers.size(); ++i) {
        if (m_buffers[i].start == frame.data) {
            index = i;
            break;
        }
    }

    if (index < 0) {
        std::cerr << "Invalid frame buffer" << std::endl;
        return;
    }

    // Requeue buffer
    struct v4l2_buffer buf;
    CLEAR(buf);

    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index = index;

    if (ioctl(m_fd, VIDIOC_QBUF, &buf) < 0) {
        std::cerr << "VIDIOC_QBUF failed: " << strerror(errno) << std::endl;
    }
}

void V4L2Capture::close() {
    if (m_fd < 0) {
        return;
    }

    stopCapture();
    cleanupMmap();

    ::close(m_fd);
    m_fd = -1;
    std::cout << "Camera closed" << std::endl;
}

CameraCapability V4L2Capture::getCapabilities() const {
    return m_capability;
}

VideoFormat V4L2Capture::getCurrentFormat() const {
    return m_current_format;
}

std::vector<VideoFormat> V4L2Capture::getSupportedFormats() {
    std::vector<VideoFormat> formats;

    if (m_fd < 0) {
        return formats;
    }

    struct v4l2_fmtdesc fmtdesc;
    CLEAR(fmtdesc);

    fmtdesc.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;

    for (fmtdesc.index = 0; ioctl(m_fd, VIDIOC_ENUM_FMT, &fmtdesc) == 0; ++fmtdesc.index) {
        // For each format, try common resolutions
        int resolutions[][2] = {
            {1920, 1080}, {1280, 720}, {640, 480}, {320, 240}
        };

        for (const auto& res : resolutions) {
            VideoFormat fmt;
            fmt.format = v4l2ToPixelFormat(fmtdesc.pixelformat);
            fmt.width = res[0];
            fmt.height = res[1];
            fmt.fps = 30;
            fmt.description = reinterpret_cast<const char*>(fmtdesc.description);

            formats.push_back(fmt);
        }
    }

    return formats;
}

PixelFormat V4L2Capture::v4l2ToPixelFormat(uint32_t v4l2_format) const {
    switch (v4l2_format) {
        case V4L2_PIX_FMT_YUYV:
            return PixelFormat::YUYV;
        case V4L2_PIX_FMT_MJPEG:
            return PixelFormat::MJPEG;
        case V4L2_PIX_FMT_H264:
            return PixelFormat::H264;
        case V4L2_PIX_FMT_RGB24:
            return PixelFormat::RGB24;
        case V4L2_PIX_FMT_YUV420:
            return PixelFormat::YUV420;
        default:
            return PixelFormat::UNKNOWN;
    }
}

uint32_t V4L2Capture::pixelFormatToV4l2(PixelFormat format) const {
    switch (format) {
        case PixelFormat::YUYV:
            return V4L2_PIX_FMT_YUYV;
        case PixelFormat::MJPEG:
            return V4L2_PIX_FMT_MJPEG;
        case PixelFormat::H264:
            return V4L2_PIX_FMT_H264;
        case PixelFormat::RGB24:
            return V4L2_PIX_FMT_RGB24;
        case PixelFormat::YUV420:
            return V4L2_PIX_FMT_YUV420;
        default:
            return V4L2_PIX_FMT_YUYV;  // Default to YUYV
    }
}

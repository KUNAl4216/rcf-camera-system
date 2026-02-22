#include "h264_encoder.h"
#include "nal_parser.h"
#include <iostream>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <linux/videodev2.h>
#include <errno.h>
#include <dirent.h>

#ifdef HAS_X264
#include <x264.h>
#endif

#define CLEAR(x) memset(&(x), 0, sizeof(x))

// Number of MMAP buffers for M2M encoder
static const int NUM_M2M_BUFFERS = 4;

// ============================================================
// Constructor / Destructor
// ============================================================

H264Encoder::H264Encoder()
    : m_initialized(false), m_hardware(false),
      m_encoder_fd(-1), m_x264_encoder(nullptr),
      m_x264_pic(nullptr), m_frame_count(0) {
}

H264Encoder::~H264Encoder() {
    close();
}

// ============================================================
// Public API
// ============================================================

bool H264Encoder::init(const EncoderConfig& config) {
    if (m_initialized) {
        close();
    }

    m_config = config;
    m_frame_count = 0;

    // Allocate YUV420P conversion buffer
    // YUV420P size = width * height * 3/2
    size_t yuv_size = config.width * config.height * 3 / 2;
    m_yuv_buffer.resize(yuv_size);

    // Try V4L2 M2M hardware encoder first
    if (config.use_hardware) {
        if (initV4L2M2M(config)) {
            m_hardware = true;
            m_initialized = true;
            std::cout << "H264 encoder: Using V4L2 M2M hardware encoder" << std::endl;
            return true;
        }
        std::cout << "H264 encoder: V4L2 M2M not available, trying software..." << std::endl;
    }

    // Fall back to software encoding
    if (initSoftware(config)) {
        m_hardware = false;
        m_initialized = true;
        std::cout << "H264 encoder: Using x264 software encoder" << std::endl;
        return true;
    }

    std::cerr << "H264 encoder: No encoder backend available" << std::endl;
    return false;
}

bool H264Encoder::encode(const Frame& raw_frame, EncodedFrame& encoded_frame) {
    if (!m_initialized) {
        std::cerr << "Encoder not initialized" << std::endl;
        return false;
    }

    // Convert YUYV to YUV420P
    yuyvToYuv420p(raw_frame.data, m_yuv_buffer.data(),
                  m_config.width, m_config.height);

    size_t yuv_size = m_config.width * m_config.height * 3 / 2;

    // Set timestamps
    encoded_frame.pts = raw_frame.timestamp_us;
    encoded_frame.dts = raw_frame.timestamp_us;
    encoded_frame.sequence = m_frame_count;

    bool result;
    if (m_hardware) {
        result = encodeV4L2M2M(m_yuv_buffer.data(), yuv_size, encoded_frame);
    } else {
        result = encodeSoftware(m_yuv_buffer.data(), yuv_size, encoded_frame);
    }

    if (result) {
        // Parse NAL units from encoded data
        encoded_frame.nal_units = NALParser::parse(
            encoded_frame.data.data(), encoded_frame.data.size());

        // Determine if keyframe
        encoded_frame.is_keyframe = false;
        for (const auto& nal : encoded_frame.nal_units) {
            if (NALParser::isKeyframe(nal.type)) {
                encoded_frame.is_keyframe = true;
            }
            // Cache SPS/PPS on first encounter
            if (nal.type == NALUnitType::SPS && m_sps.empty()) {
                m_sps.assign(nal.data, nal.data + nal.size);
            }
            if (nal.type == NALUnitType::PPS && m_pps.empty()) {
                m_pps.assign(nal.data, nal.data + nal.size);
            }
        }

        m_frame_count++;
    }

    return result;
}

void H264Encoder::close() {
    if (!m_initialized) {
        return;
    }

    if (m_hardware) {
        closeV4L2M2M();
    } else {
        closeSoftware();
    }

    m_yuv_buffer.clear();
    m_sps.clear();
    m_pps.clear();
    m_initialized = false;
    m_frame_count = 0;
    std::cout << "H264 encoder closed" << std::endl;
}

// ============================================================
// YUYV → YUV420P Conversion
// ============================================================

void H264Encoder::yuyvToYuv420p(const uint8_t* yuyv, uint8_t* yuv420p,
                                 int width, int height) {
    // YUYV (packed): Y0 U0 Y1 V0  Y2 U2 Y3 V2  ...
    // YUV420P (planar): [Y plane] [U plane (1/4 size)] [V plane (1/4 size)]

    int frame_size = width * height;
    uint8_t* y_plane = yuv420p;
    uint8_t* u_plane = yuv420p + frame_size;
    uint8_t* v_plane = yuv420p + frame_size + frame_size / 4;

    for (int row = 0; row < height; row++) {
        const uint8_t* src = yuyv + row * width * 2;

        for (int col = 0; col < width; col += 2) {
            // Extract Y for both pixels
            y_plane[row * width + col]     = src[col * 2 + 0];  // Y0
            y_plane[row * width + col + 1] = src[col * 2 + 2];  // Y1

            // Downsample U and V (take from even rows only for 4:2:0)
            if (row % 2 == 0) {
                int uv_row = row / 2;
                int uv_col = col / 2;
                u_plane[uv_row * (width / 2) + uv_col] = src[col * 2 + 1];  // U
                v_plane[uv_row * (width / 2) + uv_col] = src[col * 2 + 3];  // V
            }
        }
    }
}

// ============================================================
// V4L2 M2M Hardware Encoder
// ============================================================

bool H264Encoder::initV4L2M2M(const EncoderConfig& config) {
    // Scan for M2M encoder device
    // On Raspberry Pi: /dev/video11 (bcm2835-codec-encode)
    const char* devices[] = {"/dev/video11", "/dev/video10", nullptr};

    m_encoder_fd = -1;

    for (int i = 0; devices[i] != nullptr; i++) {
        int fd = ::open(devices[i], O_RDWR | O_NONBLOCK);
        if (fd < 0) continue;

        // Check if this is an M2M encoder
        struct v4l2_capability cap;
        CLEAR(cap);
        if (ioctl(fd, VIDIOC_QUERYCAP, &cap) < 0) {
            ::close(fd);
            continue;
        }

        // M2M devices have both OUTPUT and CAPTURE capabilities
        bool has_m2m = (cap.capabilities & V4L2_CAP_VIDEO_M2M_MPLANE) ||
                       (cap.capabilities & V4L2_CAP_VIDEO_M2M);

        if (!has_m2m) {
            ::close(fd);
            continue;
        }

        std::cout << "Found M2M encoder: " << devices[i]
                  << " (" << cap.card << ")" << std::endl;
        m_encoder_fd = fd;
        break;
    }

    if (m_encoder_fd < 0) {
        return false;
    }

    // Set OUTPUT format (raw YUV420 input)
    struct v4l2_format fmt_out;
    CLEAR(fmt_out);
    fmt_out.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    fmt_out.fmt.pix_mp.width = config.width;
    fmt_out.fmt.pix_mp.height = config.height;
    fmt_out.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_YUV420;
    fmt_out.fmt.pix_mp.num_planes = 1;
    fmt_out.fmt.pix_mp.plane_fmt[0].sizeimage = config.width * config.height * 3 / 2;

    if (ioctl(m_encoder_fd, VIDIOC_S_FMT, &fmt_out) < 0) {
        std::cerr << "M2M: Failed to set OUTPUT format: " << strerror(errno) << std::endl;
        ::close(m_encoder_fd);
        m_encoder_fd = -1;
        return false;
    }

    // Set CAPTURE format (H.264 output)
    struct v4l2_format fmt_cap;
    CLEAR(fmt_cap);
    fmt_cap.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    fmt_cap.fmt.pix_mp.width = config.width;
    fmt_cap.fmt.pix_mp.height = config.height;
    fmt_cap.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_H264;
    fmt_cap.fmt.pix_mp.num_planes = 1;
    fmt_cap.fmt.pix_mp.plane_fmt[0].sizeimage = config.width * config.height;

    if (ioctl(m_encoder_fd, VIDIOC_S_FMT, &fmt_cap) < 0) {
        std::cerr << "M2M: Failed to set CAPTURE format: " << strerror(errno) << std::endl;
        ::close(m_encoder_fd);
        m_encoder_fd = -1;
        return false;
    }

    // Set encoding parameters via V4L2 controls
    struct v4l2_control ctrl;

    // Bitrate
    CLEAR(ctrl);
    ctrl.id = V4L2_CID_MPEG_VIDEO_BITRATE;
    ctrl.value = config.bitrate_kbps * 1000;
    if (ioctl(m_encoder_fd, VIDIOC_S_CTRL, &ctrl) < 0) {
        std::cout << "M2M: Warning: Failed to set bitrate" << std::endl;
    }

    // GOP size (keyframe interval)
    CLEAR(ctrl);
    ctrl.id = V4L2_CID_MPEG_VIDEO_GOP_SIZE;
    ctrl.value = config.gop_size;
    if (ioctl(m_encoder_fd, VIDIOC_S_CTRL, &ctrl) < 0) {
        std::cout << "M2M: Warning: Failed to set GOP size" << std::endl;
    }

    // H.264 profile
    CLEAR(ctrl);
    ctrl.id = V4L2_CID_MPEG_VIDEO_H264_PROFILE;
    if (config.profile == "baseline") {
        ctrl.value = V4L2_MPEG_VIDEO_H264_PROFILE_BASELINE;
    } else if (config.profile == "main") {
        ctrl.value = V4L2_MPEG_VIDEO_H264_PROFILE_MAIN;
    } else {
        ctrl.value = V4L2_MPEG_VIDEO_H264_PROFILE_HIGH;
    }
    if (ioctl(m_encoder_fd, VIDIOC_S_CTRL, &ctrl) < 0) {
        std::cout << "M2M: Warning: Failed to set H.264 profile" << std::endl;
    }

    // Request OUTPUT buffers (raw frames in)
    struct v4l2_requestbuffers reqbuf_out;
    CLEAR(reqbuf_out);
    reqbuf_out.count = NUM_M2M_BUFFERS;
    reqbuf_out.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    reqbuf_out.memory = V4L2_MEMORY_MMAP;

    if (ioctl(m_encoder_fd, VIDIOC_REQBUFS, &reqbuf_out) < 0) {
        std::cerr << "M2M: Failed to request OUTPUT buffers: " << strerror(errno) << std::endl;
        ::close(m_encoder_fd);
        m_encoder_fd = -1;
        return false;
    }

    // Map OUTPUT buffers
    m_output_buffers.resize(reqbuf_out.count);
    for (uint32_t i = 0; i < reqbuf_out.count; i++) {
        struct v4l2_buffer buf;
        struct v4l2_plane planes[1];
        CLEAR(buf);
        CLEAR(planes[0]);

        buf.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.m.planes = planes;
        buf.length = 1;

        if (ioctl(m_encoder_fd, VIDIOC_QUERYBUF, &buf) < 0) {
            std::cerr << "M2M: Failed to query OUTPUT buffer " << i << std::endl;
            ::close(m_encoder_fd);
            m_encoder_fd = -1;
            return false;
        }

        m_output_buffers[i].length = planes[0].length;
        m_output_buffers[i].start = mmap(NULL, planes[0].length,
                                          PROT_READ | PROT_WRITE, MAP_SHARED,
                                          m_encoder_fd, planes[0].m.mem_offset);

        if (m_output_buffers[i].start == MAP_FAILED) {
            std::cerr << "M2M: mmap OUTPUT failed" << std::endl;
            ::close(m_encoder_fd);
            m_encoder_fd = -1;
            return false;
        }
    }

    // Request CAPTURE buffers (encoded data out)
    struct v4l2_requestbuffers reqbuf_cap;
    CLEAR(reqbuf_cap);
    reqbuf_cap.count = NUM_M2M_BUFFERS;
    reqbuf_cap.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    reqbuf_cap.memory = V4L2_MEMORY_MMAP;

    if (ioctl(m_encoder_fd, VIDIOC_REQBUFS, &reqbuf_cap) < 0) {
        std::cerr << "M2M: Failed to request CAPTURE buffers: " << strerror(errno) << std::endl;
        closeV4L2M2M();
        return false;
    }

    // Map CAPTURE buffers
    m_capture_buffers.resize(reqbuf_cap.count);
    for (uint32_t i = 0; i < reqbuf_cap.count; i++) {
        struct v4l2_buffer buf;
        struct v4l2_plane planes[1];
        CLEAR(buf);
        CLEAR(planes[0]);

        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.m.planes = planes;
        buf.length = 1;

        if (ioctl(m_encoder_fd, VIDIOC_QUERYBUF, &buf) < 0) {
            std::cerr << "M2M: Failed to query CAPTURE buffer " << i << std::endl;
            closeV4L2M2M();
            return false;
        }

        m_capture_buffers[i].length = planes[0].length;
        m_capture_buffers[i].start = mmap(NULL, planes[0].length,
                                           PROT_READ | PROT_WRITE, MAP_SHARED,
                                           m_encoder_fd, planes[0].m.mem_offset);

        if (m_capture_buffers[i].start == MAP_FAILED) {
            std::cerr << "M2M: mmap CAPTURE failed" << std::endl;
            closeV4L2M2M();
            return false;
        }
    }

    // Queue all CAPTURE buffers
    for (uint32_t i = 0; i < reqbuf_cap.count; i++) {
        struct v4l2_buffer buf;
        struct v4l2_plane planes[1];
        CLEAR(buf);
        CLEAR(planes[0]);

        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.m.planes = planes;
        buf.length = 1;

        if (ioctl(m_encoder_fd, VIDIOC_QBUF, &buf) < 0) {
            std::cerr << "M2M: Failed to queue CAPTURE buffer" << std::endl;
            closeV4L2M2M();
            return false;
        }
    }

    // Start streaming on both queues
    enum v4l2_buf_type type_out = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    enum v4l2_buf_type type_cap = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

    if (ioctl(m_encoder_fd, VIDIOC_STREAMON, &type_out) < 0) {
        std::cerr << "M2M: STREAMON OUTPUT failed: " << strerror(errno) << std::endl;
        closeV4L2M2M();
        return false;
    }

    if (ioctl(m_encoder_fd, VIDIOC_STREAMON, &type_cap) < 0) {
        std::cerr << "M2M: STREAMON CAPTURE failed: " << strerror(errno) << std::endl;
        closeV4L2M2M();
        return false;
    }

    std::cout << "M2M encoder initialized: " << config.width << "x" << config.height
              << " @ " << config.bitrate_kbps << " kbps" << std::endl;
    return true;
}

bool H264Encoder::encodeV4L2M2M(const uint8_t* yuv420p, size_t yuv_size,
                                  EncodedFrame& encoded_frame) {
    // Use buffer index based on frame count (round-robin)
    int buf_idx = m_frame_count % m_output_buffers.size();

    // Copy YUV data into OUTPUT buffer
    size_t copy_size = std::min(yuv_size, m_output_buffers[buf_idx].length);
    memcpy(m_output_buffers[buf_idx].start, yuv420p, copy_size);

    // Queue OUTPUT buffer (raw frame in)
    struct v4l2_buffer buf_out;
    struct v4l2_plane planes_out[1];
    CLEAR(buf_out);
    CLEAR(planes_out[0]);

    buf_out.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    buf_out.memory = V4L2_MEMORY_MMAP;
    buf_out.index = buf_idx;
    buf_out.m.planes = planes_out;
    buf_out.length = 1;
    planes_out[0].bytesused = copy_size;

    if (ioctl(m_encoder_fd, VIDIOC_QBUF, &buf_out) < 0) {
        std::cerr << "M2M encode: QBUF OUTPUT failed: " << strerror(errno) << std::endl;
        return false;
    }

    // Dequeue CAPTURE buffer (encoded data out)
    struct v4l2_buffer buf_cap;
    struct v4l2_plane planes_cap[1];
    CLEAR(buf_cap);
    CLEAR(planes_cap[0]);

    buf_cap.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    buf_cap.memory = V4L2_MEMORY_MMAP;
    buf_cap.m.planes = planes_cap;
    buf_cap.length = 1;

    if (ioctl(m_encoder_fd, VIDIOC_DQBUF, &buf_cap) < 0) {
        if (errno == EAGAIN) {
            // Not ready yet - could use select() to wait
            return false;
        }
        std::cerr << "M2M encode: DQBUF CAPTURE failed: " << strerror(errno) << std::endl;
        return false;
    }

    // Copy encoded data from CAPTURE buffer
    size_t encoded_size = planes_cap[0].bytesused;
    const uint8_t* encoded_data =
        static_cast<const uint8_t*>(m_capture_buffers[buf_cap.index].start);

    encoded_frame.data.assign(encoded_data, encoded_data + encoded_size);

    // Dequeue the OUTPUT buffer (it's been consumed)
    struct v4l2_buffer buf_out_dq;
    struct v4l2_plane planes_out_dq[1];
    CLEAR(buf_out_dq);
    CLEAR(planes_out_dq[0]);
    buf_out_dq.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    buf_out_dq.memory = V4L2_MEMORY_MMAP;
    buf_out_dq.m.planes = planes_out_dq;
    buf_out_dq.length = 1;
    ioctl(m_encoder_fd, VIDIOC_DQBUF, &buf_out_dq);

    // Re-queue CAPTURE buffer
    CLEAR(buf_cap);
    CLEAR(planes_cap[0]);
    buf_cap.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    buf_cap.memory = V4L2_MEMORY_MMAP;
    buf_cap.index = buf_cap.index;
    buf_cap.m.planes = planes_cap;
    buf_cap.length = 1;

    ioctl(m_encoder_fd, VIDIOC_QBUF, &buf_cap);

    return true;
}

void H264Encoder::closeV4L2M2M() {
    if (m_encoder_fd < 0) {
        return;
    }

    // Stop streaming
    enum v4l2_buf_type type_out = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
    enum v4l2_buf_type type_cap = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;
    ioctl(m_encoder_fd, VIDIOC_STREAMOFF, &type_out);
    ioctl(m_encoder_fd, VIDIOC_STREAMOFF, &type_cap);

    // Unmap OUTPUT buffers
    for (auto& buf : m_output_buffers) {
        if (buf.start && buf.start != MAP_FAILED) {
            munmap(buf.start, buf.length);
        }
    }
    m_output_buffers.clear();

    // Unmap CAPTURE buffers
    for (auto& buf : m_capture_buffers) {
        if (buf.start && buf.start != MAP_FAILED) {
            munmap(buf.start, buf.length);
        }
    }
    m_capture_buffers.clear();

    ::close(m_encoder_fd);
    m_encoder_fd = -1;
}

// ============================================================
// x264 Software Encoder
// ============================================================

#ifdef HAS_X264

bool H264Encoder::initSoftware(const EncoderConfig& config) {
    x264_param_t param;

    // Ultrafast preset, baseline profile for low latency
    if (x264_param_default_preset(&param, "ultrafast", "zerolatency") < 0) {
        std::cerr << "x264: Failed to set preset" << std::endl;
        return false;
    }

    // Resolution and frame rate
    param.i_width = config.width;
    param.i_height = config.height;
    param.i_fps_num = config.fps;
    param.i_fps_den = 1;
    param.i_csp = X264_CSP_I420;

    // Bitrate control
    param.rc.i_rc_method = X264_RC_ABR;
    param.rc.i_bitrate = config.bitrate_kbps;
    param.rc.i_vbv_max_bitrate = config.bitrate_kbps * 2;
    param.rc.i_vbv_buffer_size = config.bitrate_kbps;

    // GOP / keyframe interval
    param.i_keyint_max = config.gop_size;
    param.i_keyint_min = config.gop_size;

    // Annex B output (start codes, not length-prefixed)
    param.b_annexb = 1;
    param.b_repeat_headers = 1;  // SPS/PPS with every keyframe

    // Apply profile
    if (config.profile == "baseline") {
        x264_param_apply_profile(&param, "baseline");
    } else if (config.profile == "main") {
        x264_param_apply_profile(&param, "main");
    } else {
        x264_param_apply_profile(&param, "high");
    }

    // Open encoder
    x264_t* encoder = x264_encoder_open(&param);
    if (!encoder) {
        std::cerr << "x264: Failed to open encoder" << std::endl;
        return false;
    }
    m_x264_encoder = encoder;

    // Allocate reusable input picture
    x264_picture_t* pic = new x264_picture_t;
    x264_picture_alloc(pic, X264_CSP_I420, config.width, config.height);
    m_x264_pic = pic;

    // Extract SPS/PPS from encoder headers
    x264_nal_t* nals;
    int num_nals;
    x264_encoder_headers(encoder, &nals, &num_nals);

    // Collect all header NALs into a temporary buffer and parse
    std::vector<uint8_t> header_data;
    for (int i = 0; i < num_nals; i++) {
        header_data.insert(header_data.end(),
                          nals[i].p_payload,
                          nals[i].p_payload + nals[i].i_payload);
    }

    NALParser::extractSPS(header_data.data(), header_data.size(), m_sps);
    NALParser::extractPPS(header_data.data(), header_data.size(), m_pps);

    std::cout << "x264 encoder initialized: " << config.width << "x" << config.height
              << " @ " << config.bitrate_kbps << " kbps, "
              << config.profile << " profile" << std::endl;

    if (!m_sps.empty()) {
        std::cout << "  SPS: " << m_sps.size() << " bytes" << std::endl;
    }
    if (!m_pps.empty()) {
        std::cout << "  PPS: " << m_pps.size() << " bytes" << std::endl;
    }

    return true;
}

bool H264Encoder::encodeSoftware(const uint8_t* yuv420p, size_t /*yuv_size*/,
                                  EncodedFrame& encoded_frame) {
    x264_t* encoder = static_cast<x264_t*>(m_x264_encoder);
    x264_picture_t* pic_in = static_cast<x264_picture_t*>(m_x264_pic);
    x264_picture_t pic_out;
    x264_nal_t* nals;
    int num_nals;

    // Fill input picture planes with our YUV420P data
    int width = m_config.width;
    int height = m_config.height;
    int y_size = width * height;
    int uv_size = y_size / 4;

    memcpy(pic_in->img.plane[0], yuv420p, y_size);               // Y
    memcpy(pic_in->img.plane[1], yuv420p + y_size, uv_size);     // U
    memcpy(pic_in->img.plane[2], yuv420p + y_size + uv_size, uv_size); // V

    pic_in->i_pts = m_frame_count;

    // Encode
    int frame_size = x264_encoder_encode(encoder, &nals, &num_nals, pic_in, &pic_out);

    if (frame_size < 0) {
        std::cerr << "x264: Encoding failed" << std::endl;
        return false;
    }

    if (frame_size == 0) {
        // Encoder is buffering, no output yet
        return false;
    }

    // Collect encoded NAL units into output
    encoded_frame.data.clear();
    for (int i = 0; i < num_nals; i++) {
        encoded_frame.data.insert(encoded_frame.data.end(),
                                  nals[i].p_payload,
                                  nals[i].p_payload + nals[i].i_payload);
    }

    return true;
}

void H264Encoder::closeSoftware() {
    if (m_x264_pic) {
        x264_picture_t* pic = static_cast<x264_picture_t*>(m_x264_pic);
        x264_picture_clean(pic);
        delete pic;
        m_x264_pic = nullptr;
    }

    if (m_x264_encoder) {
        x264_t* encoder = static_cast<x264_t*>(m_x264_encoder);
        x264_encoder_close(encoder);
        m_x264_encoder = nullptr;
    }
}

#else // !HAS_X264

bool H264Encoder::initSoftware(const EncoderConfig& /*config*/) {
    std::cerr << "x264 software encoder not available (compiled without HAS_X264)" << std::endl;
    std::cerr << "Install libx264-dev and rebuild with -DHAS_X264=1" << std::endl;
    return false;
}

bool H264Encoder::encodeSoftware(const uint8_t* /*yuv420p*/, size_t /*yuv_size*/,
                                  EncodedFrame& /*encoded_frame*/) {
    return false;
}

void H264Encoder::closeSoftware() {
}

#endif // HAS_X264

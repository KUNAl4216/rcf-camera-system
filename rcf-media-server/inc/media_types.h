#ifndef MEDIA_TYPES_H
#define MEDIA_TYPES_H

#include <cstdint>
#include <cstddef>
#include <vector>
#include <string>

/**
 * @brief H.264 NAL unit types (ITU-T H.264 Table 7-1)
 */
enum class NALUnitType {
    UNSPECIFIED     = 0,
    NON_IDR_SLICE   = 1,    // P-frame (predicted)
    IDR_SLICE       = 5,    // I-frame (keyframe, instantaneous decoder refresh)
    SEI             = 6,    // Supplemental Enhancement Information
    SPS             = 7,    // Sequence Parameter Set
    PPS             = 8,    // Picture Parameter Set
    AUD             = 9     // Access Unit Delimiter
};

/**
 * @brief Single NAL unit parsed from Annex B bitstream
 *
 * Points into the parent EncodedFrame's data buffer.
 * Only valid while the parent EncodedFrame exists.
 */
struct NALUnit {
    NALUnitType type;
    const uint8_t* data;    ///< Pointer to NAL data (including header byte)
    size_t size;            ///< Size in bytes (including header byte)
};

/**
 * @brief Encoder configuration
 */
struct EncoderConfig {
    int width           = 640;
    int height          = 480;
    int fps             = 30;
    int bitrate_kbps    = 2500;
    int gop_size        = 60;       ///< Keyframe interval in frames
    std::string profile = "baseline";
    bool use_hardware   = true;     ///< Try V4L2 M2M encoder first
};

/**
 * @brief Encoded H.264 frame
 *
 * Owns its data buffer. NALUnit pointers in nal_units
 * reference into this buffer.
 */
struct EncodedFrame {
    std::vector<uint8_t> data;      ///< H.264 Annex B bitstream
    uint64_t pts;                   ///< Presentation timestamp (microseconds)
    uint64_t dts;                   ///< Decode timestamp (microseconds)
    bool is_keyframe;               ///< Contains IDR slice
    uint32_t sequence;              ///< Frame sequence number
    std::vector<NALUnit> nal_units; ///< Parsed NAL units (pointers into data)

    EncodedFrame() : pts(0), dts(0), is_keyframe(false), sequence(0) {}
};

#endif // MEDIA_TYPES_H

#ifndef NAL_PARSER_H
#define NAL_PARSER_H

#include "media_types.h"
#include <vector>
#include <cstdint>

/**
 * @brief H.264 Annex B NAL unit parser
 *
 * Parses H.264 bitstreams in Annex B format where NAL units
 * are separated by start codes (0x00 0x00 0x00 0x01 or 0x00 0x00 0x01).
 */
class NALParser {
public:
    /**
     * @brief Parse bitstream into individual NAL units
     * @param data Pointer to H.264 Annex B bitstream
     * @param size Size of bitstream in bytes
     * @return Vector of NAL units (pointers reference input data)
     */
    static std::vector<NALUnit> parse(const uint8_t* data, size_t size);

    /**
     * @brief Get NAL unit type from header byte
     * @param nal_header First byte of NAL unit (after start code)
     * @return NAL unit type
     */
    static NALUnitType getType(uint8_t nal_header);

    /**
     * @brief Get human-readable name for NAL type
     */
    static const char* typeName(NALUnitType type);

    /**
     * @brief Check if NAL type represents a keyframe
     */
    static bool isKeyframe(NALUnitType type);

    /**
     * @brief Extract SPS NAL unit from bitstream
     * @param data Bitstream data
     * @param size Bitstream size
     * @param sps Output: SPS bytes (without start code)
     * @return true if SPS found
     */
    static bool extractSPS(const uint8_t* data, size_t size,
                           std::vector<uint8_t>& sps);

    /**
     * @brief Extract PPS NAL unit from bitstream
     * @param data Bitstream data
     * @param size Bitstream size
     * @param pps Output: PPS bytes (without start code)
     * @return true if PPS found
     */
    static bool extractPPS(const uint8_t* data, size_t size,
                           std::vector<uint8_t>& pps);

private:
    /**
     * @brief Find next start code in bitstream
     * @param data Search start
     * @param size Bytes remaining
     * @param start_code_size Output: 3 or 4 byte start code
     * @return Offset to start code, or -1 if not found
     */
    static int findStartCode(const uint8_t* data, size_t size,
                             int& start_code_size);
};

#endif // NAL_PARSER_H

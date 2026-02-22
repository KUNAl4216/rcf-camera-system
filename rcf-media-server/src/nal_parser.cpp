#include "nal_parser.h"

std::vector<NALUnit> NALParser::parse(const uint8_t* data, size_t size) {
    std::vector<NALUnit> units;

    if (!data || size < 4) {
        return units;
    }

    size_t pos = 0;

    // Find first start code
    int sc_size = 0;
    int offset = findStartCode(data + pos, size - pos, sc_size);
    if (offset < 0) {
        return units;
    }
    pos += offset + sc_size;

    // Parse NAL units between consecutive start codes
    while (pos < size) {
        const uint8_t* nal_start = data + pos;

        // Find next start code (marks end of current NAL)
        int next_sc_size = 0;
        int next_offset = findStartCode(data + pos, size - pos, next_sc_size);

        NALUnit unit;
        unit.data = nal_start;

        if (next_offset < 0) {
            // Last NAL unit - extends to end of buffer
            unit.size = size - pos;
            unit.type = getType(nal_start[0]);
            units.push_back(unit);
            break;
        } else {
            // NAL unit extends to next start code
            unit.size = next_offset;
            unit.type = getType(nal_start[0]);
            units.push_back(unit);
            pos += next_offset + next_sc_size;
        }
    }

    return units;
}

NALUnitType NALParser::getType(uint8_t nal_header) {
    // NAL unit type is in bits 0-4 of the header byte
    uint8_t type = nal_header & 0x1F;

    switch (type) {
        case 1:  return NALUnitType::NON_IDR_SLICE;
        case 5:  return NALUnitType::IDR_SLICE;
        case 6:  return NALUnitType::SEI;
        case 7:  return NALUnitType::SPS;
        case 8:  return NALUnitType::PPS;
        case 9:  return NALUnitType::AUD;
        default: return NALUnitType::UNSPECIFIED;
    }
}

const char* NALParser::typeName(NALUnitType type) {
    switch (type) {
        case NALUnitType::NON_IDR_SLICE: return "P-frame";
        case NALUnitType::IDR_SLICE:     return "IDR (keyframe)";
        case NALUnitType::SEI:           return "SEI";
        case NALUnitType::SPS:           return "SPS";
        case NALUnitType::PPS:           return "PPS";
        case NALUnitType::AUD:           return "AUD";
        default:                         return "Unknown";
    }
}

bool NALParser::isKeyframe(NALUnitType type) {
    return type == NALUnitType::IDR_SLICE;
}

bool NALParser::extractSPS(const uint8_t* data, size_t size,
                           std::vector<uint8_t>& sps) {
    auto units = parse(data, size);
    for (const auto& unit : units) {
        if (unit.type == NALUnitType::SPS) {
            sps.assign(unit.data, unit.data + unit.size);
            return true;
        }
    }
    return false;
}

bool NALParser::extractPPS(const uint8_t* data, size_t size,
                           std::vector<uint8_t>& pps) {
    auto units = parse(data, size);
    for (const auto& unit : units) {
        if (unit.type == NALUnitType::PPS) {
            pps.assign(unit.data, unit.data + unit.size);
            return true;
        }
    }
    return false;
}

int NALParser::findStartCode(const uint8_t* data, size_t size,
                             int& start_code_size) {
    // Search for 0x00 0x00 0x01 (3-byte) or 0x00 0x00 0x00 0x01 (4-byte)
    for (size_t i = 0; i + 2 < size; ++i) {
        if (data[i] == 0x00 && data[i + 1] == 0x00) {
            // Check 4-byte start code first
            if (i + 3 < size && data[i + 2] == 0x00 && data[i + 3] == 0x01) {
                start_code_size = 4;
                return static_cast<int>(i);
            }
            // Check 3-byte start code
            if (data[i + 2] == 0x01) {
                start_code_size = 3;
                return static_cast<int>(i);
            }
        }
    }

    start_code_size = 0;
    return -1;
}

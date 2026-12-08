#pragma once

#include <bit>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <vector>

namespace bluenoise {

static_assert(std::endian::native == std::endian::little, "float containers are written little endian");

// What the rank field is quantized to while it is generated
enum class GenerationFormat { Gray8, Gray16, Gray16F, Gray32F };

// What ends up in the file. Gray is replicated into RGB, alpha is opaque.
enum class ExportFormat { RGBA8, RGBA16, RGBA16F, RGBA32F };

inline std::string_view name(GenerationFormat f) {
    switch (f) {
    case GenerationFormat::Gray8:   return "gray8";
    case GenerationFormat::Gray16:  return "gray16";
    case GenerationFormat::Gray16F: return "gray16f";
    case GenerationFormat::Gray32F: return "gray32f";
    }
    return {};
}

inline std::string_view name(ExportFormat f) {
    switch (f) {
    case ExportFormat::RGBA8:    return "rgba8";
    case ExportFormat::RGBA16:   return "rgba16";
    case ExportFormat::RGBA16F:  return "rgba16f";
    case ExportFormat::RGBA32F:  return "rgba32f";
    }
    return {};
}

// IEEE binary16, round to nearest even (after Giesen)
inline std::uint16_t floatToHalf(float value) {
    std::uint32_t f = std::bit_cast<std::uint32_t>(value);
    const std::uint32_t sign = f & 0x80000000u;
    f ^= sign;

    std::uint32_t out;
    if (f >= 0x47800000u) {                       // >= 2^16: inf or nan
        out = f > 0x7f800000u ? 0x7e00u : 0x7c00u;
    } else if (f < 0x38800000u) {                 // < 2^-14: subnormal or zero
        constexpr std::uint32_t magic = 0x3f000000u; // 0.5f aligns the mantissa; the FP add rounds
        out = std::bit_cast<std::uint32_t>(std::bit_cast<float>(f) + std::bit_cast<float>(magic)) - magic;
    } else {
        const std::uint32_t odd = (f >> 13) & 1u;
        f += (std::uint32_t{15} - 127u) << 23;
        f += 0xfffu + odd;
        out = f >> 13;
    }
    return static_cast<std::uint16_t>(out | sign >> 16);
}

inline float halfToFloat(std::uint16_t h) {
    const std::uint32_t sign = std::uint32_t{h & 0x8000u} << 16;
    const std::uint32_t exponent = (h >> 10) & 0x1fu;
    const std::uint32_t mantissa = h & 0x3ffu;

    if (exponent == 0) {
        const float v = std::ldexp(static_cast<float>(mantissa), -24);
        return sign ? -v : v;
    }
    if (exponent == 31)
        return std::bit_cast<float>(sign | 0x7f800000u | mantissa << 13);
    return std::bit_cast<float>(sign | (exponent + 112u) << 23 | mantissa << 13);
}

// rank in [0, count) -> level of an unorm format with `levels` steps.
// More pixels than levels: equal-sized buckets (flat histogram). Fewer: spread over the full range.
inline double quantizeUnorm(std::uint32_t rank, std::uint32_t count, std::uint32_t levels) {
    const double index = count >= levels
        ? std::floor(static_cast<double>(rank) * levels / count)
        : std::round(static_cast<double>(rank) * (levels - 1) / (count - 1));
    return index / (levels - 1);
}

// The noise value in [0, 1] of a pixel, exactly representable in the generation format
inline double generate(GenerationFormat f, std::uint32_t rank, std::uint32_t count) {
    const auto unit = static_cast<float>(static_cast<double>(rank) / (count - 1));
    switch (f) {
    case GenerationFormat::Gray8:   return quantizeUnorm(rank, count, 256);
    case GenerationFormat::Gray16:  return quantizeUnorm(rank, count, 65536);
    case GenerationFormat::Gray16F: return halfToFloat(floatToHalf(unit));
    case GenerationFormat::Gray32F: return unit;
    }
    return 0;
}

// Interleaved RGBA in the byte order of the container the format goes to:
// big endian for RGBA16 (PNG), little endian for the float formats (KTX)
inline std::vector<std::uint8_t> pack(ExportFormat f, const std::vector<double>& values) {
    std::vector<std::uint8_t> out;
    const auto put16 = [&](std::uint16_t v, bool bigEndian) {
        out.push_back(static_cast<std::uint8_t>(bigEndian ? v >> 8 : v));
        out.push_back(static_cast<std::uint8_t>(bigEndian ? v : v >> 8));
    };
    const auto put32f = [&](float v) {
        const auto bits = std::bit_cast<std::uint32_t>(v);
        for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(bits >> (8 * i)));
    };

    for (const double v : values) {
        for (int c = 0; c < 4; ++c) {
            const bool alpha = c == 3;
            switch (f) {
            case ExportFormat::RGBA8:
                out.push_back(alpha ? 255 : static_cast<std::uint8_t>(std::lround(v * 255.0)));
                break;
            case ExportFormat::RGBA16:
                put16(alpha ? 65535 : static_cast<std::uint16_t>(std::lround(v * 65535.0)), true);
                break;
            case ExportFormat::RGBA16F:
                put16(floatToHalf(alpha ? 1.0f : static_cast<float>(v)), false);
                break;
            case ExportFormat::RGBA32F:
                put32f(alpha ? 1.0f : static_cast<float>(v));
                break;
            }
        }
    }
    return out;
}

} // namespace bluenoise

#pragma once

#include "formats.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace bluenoise {

using Bytes = std::vector<std::uint8_t>;

// Qt's Image loads PNG; KTX (1.1) is the standard container for the float formats
// (note: Qt Quick's own KTX loader only accepts compressed formats)
inline const char* extension(ExportFormat f) {
    return f == ExportFormat::RGBA8 || f == ExportFormat::RGBA16 ? "png" : "ktx";
}

namespace detail {

inline void put32be(Bytes& b, std::uint32_t v) {
    for (int i = 3; i >= 0; --i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

inline void put32le(Bytes& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

inline std::uint32_t crc32(const std::uint8_t* p, std::size_t n, std::uint32_t crc = 0) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ c >> 1 : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (std::size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 0xff] ^ crc >> 8;
    return ~crc;
}

inline void chunk(Bytes& out, const char (&type)[5], const Bytes& data) {
    put32be(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    put32be(out, crc32(&out[start], out.size() - start));
}

// zlib stream made of stored blocks: no deflate dependency, and the image stays readable
// in the binary (the resource is embedded uncompressed anyway)
inline Bytes zlibStored(const Bytes& raw) {
    Bytes z{0x78, 0x01};
    std::size_t pos = 0;
    do {
        const std::size_t len = std::min<std::size_t>(65535, raw.size() - pos);
        const bool last = pos + len == raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(static_cast<std::uint8_t>(len));
        z.push_back(static_cast<std::uint8_t>(len >> 8));
        z.push_back(static_cast<std::uint8_t>(~len));
        z.push_back(static_cast<std::uint8_t>(~len >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + len);
        pos += len;
    } while (pos < raw.size());

    std::uint32_t a = 1, b = 0;
    for (const std::uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    put32be(z, b << 16 | a);
    return z;
}

} // namespace detail

// `text` goes into a tEXt chunk (keyword "Comment").
// RGBA8 is gray with opaque alpha (see pack()), so it is stored as an 8 bit palette whose
// entry i is (i, i, i): a quarter of the size, and the decoded pixels are identical.
inline Bytes encodePng(int size, ExportFormat f, const Bytes& rgba, const std::string& text) {
    using namespace detail;
    const bool palette = f == ExportFormat::RGBA8;
    const std::ptrdiff_t bytesPerPixel = f == ExportFormat::RGBA16 ? 8 : 4;

    Bytes raw;
    for (int y = 0; y < size; ++y) {
        raw.push_back(0); // filter: none
        const auto row = rgba.begin() + static_cast<std::ptrdiff_t>(y) * size * bytesPerPixel;
        if (palette) {
            for (int x = 0; x < size; ++x) raw.push_back(row[x * bytesPerPixel]);
        } else {
            raw.insert(raw.end(), row, row + size * bytesPerPixel);
        }
    }

    Bytes out{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    Bytes ihdr;
    put32be(ihdr, size);
    put32be(ihdr, size);
    // depth, colour type (3 palette, 6 RGBA), deflate, filter 0, no interlace
    ihdr.insert(ihdr.end(), {static_cast<std::uint8_t>(palette ? 8 : bytesPerPixel * 2),
                             static_cast<std::uint8_t>(palette ? 3 : 6), 0, 0, 0});
    chunk(out, "IHDR", ihdr);

    if (palette) {
        Bytes plte;
        for (int i = 0; i < 256; ++i)
            plte.insert(plte.end(), 3, static_cast<std::uint8_t>(i));
        chunk(out, "PLTE", plte);
    }

    // keyword, NUL, text; the newline ends the printable run for `strings`. Built as a string
    // and copied once: growing a vector sized by an initializer list trips a false
    // -Wstringop-overflow in recent GCC
    const std::string comment = std::string("Comment\0", 8) + text + '\n';
    chunk(out, "tEXt", Bytes(comment.begin(), comment.end()));

    chunk(out, "IDAT", zlibStored(raw));
    chunk(out, "IEND", {});
    return out;
}

// KTX 1.1, one uncompressed level, no mipmaps; `text` goes into the key/value data
inline Bytes encodeKtx(int size, ExportFormat f, const Bytes& rgba, const std::string& text) {
    using namespace detail;
    const bool half = f == ExportFormat::RGBA16F;

    Bytes kv;
    {
        const std::string key = "NonameBlueNoise";
        put32le(kv, static_cast<std::uint32_t>(key.size() + 1 + text.size() + 1));
        kv.insert(kv.end(), key.begin(), key.end());
        kv.push_back(0);
        kv.insert(kv.end(), text.begin(), text.end());
        kv.push_back(0);
        while (kv.size() % 4) kv.push_back(0);
    }

    Bytes out{0xAB, 'K', 'T', 'X', ' ', '1', '1', 0xBB, 0x0d, 0x0a, 0x1a, 0x0a};
    put32le(out, 0x04030201);              // endianness
    put32le(out, half ? 0x140B : 0x1406);  // glType: HALF_FLOAT / FLOAT
    put32le(out, half ? 2 : 4);            // glTypeSize
    put32le(out, 0x1908);                  // glFormat: RGBA
    put32le(out, half ? 0x881A : 0x8814);  // glInternalFormat: RGBA16F / RGBA32F
    put32le(out, 0x1908);                  // glBaseInternalFormat: RGBA
    put32le(out, size);                    // pixelWidth
    put32le(out, size);                    // pixelHeight
    put32le(out, 0);                       // pixelDepth
    put32le(out, 0);                       // numberOfArrayElements
    put32le(out, 1);                       // numberOfFaces
    put32le(out, 1);                       // numberOfMipmapLevels
    put32le(out, static_cast<std::uint32_t>(kv.size()));
    out.insert(out.end(), kv.begin(), kv.end());
    put32le(out, static_cast<std::uint32_t>(rgba.size())); // imageSize
    out.insert(out.end(), rgba.begin(), rgba.end());
    return out;
}

inline Bytes encode(int size, ExportFormat f, const Bytes& rgba, const std::string& text) {
    return std::string_view{extension(f)} == "png" ? encodePng(size, f, rgba, text)
                                                   : encodeKtx(size, f, rgba, text);
}

} // namespace bluenoise

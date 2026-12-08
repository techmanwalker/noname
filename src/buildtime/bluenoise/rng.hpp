#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <tuple>

namespace bluenoise {

// 384 bit seed: 256 bit ChaCha20 key + 128 bit initial counter/nonce block
using Seed = std::array<std::uint8_t, 48>;

inline std::optional<Seed> parseSeed(std::string_view hex) {
    if (hex.size() != 2 * std::tuple_size_v<Seed>) return std::nullopt;

    const auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };

    Seed seed{};
    for (std::size_t i = 0; i < seed.size(); ++i) {
        const int hi = nibble(hex[2 * i]);
        const int lo = nibble(hex[2 * i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        seed[i] = static_cast<std::uint8_t>(hi << 4 | lo);
    }
    return seed;
}

// ChaCha20 keystream (RFC 8439) used as a PRNG. Unlike std::mt19937 + std::*_distribution,
// every output is fully specified, so a seed reproduces the same texture on any toolchain,
// and all 384 seed bits take part.
class Rng {
public:
    explicit Rng(const Seed& seed) {
        state_[0] = 0x61707865; state_[1] = 0x3320646e;
        state_[2] = 0x79622d32; state_[3] = 0x6b206574;
        for (std::size_t i = 0; i < 12; ++i)
            state_[4 + i] = loadLE(&seed[4 * i]);
    }

    std::uint32_t next() {
        if (pos_ == 16) refill();
        return block_[pos_++];
    }

    // unbiased in [0, n), n > 0 (Lemire)
    std::uint32_t below(std::uint32_t n) {
        std::uint64_t m = std::uint64_t{next()} * n;
        auto low = static_cast<std::uint32_t>(m);
        if (low < n) {
            const std::uint32_t threshold = (0u - n) % n;
            while (low < threshold) {
                m = std::uint64_t{next()} * n;
                low = static_cast<std::uint32_t>(m);
            }
        }
        return static_cast<std::uint32_t>(m >> 32);
    }

private:
    static std::uint32_t loadLE(const std::uint8_t* p) {
        return std::uint32_t{p[0]} | std::uint32_t{p[1]} << 8 | std::uint32_t{p[2]} << 16 | std::uint32_t{p[3]} << 24;
    }

    static std::uint32_t rotl(std::uint32_t v, int n) { return v << n | v >> (32 - n); }

    static void quarter(std::uint32_t& a, std::uint32_t& b, std::uint32_t& c, std::uint32_t& d) {
        a += b; d ^= a; d = rotl(d, 16);
        c += d; b ^= c; b = rotl(b, 12);
        a += b; d ^= a; d = rotl(d, 8);
        c += d; b ^= c; b = rotl(b, 7);
    }

    void refill() {
        block_ = state_;
        for (int i = 0; i < 10; ++i) {
            quarter(block_[0], block_[4], block_[8],  block_[12]);
            quarter(block_[1], block_[5], block_[9],  block_[13]);
            quarter(block_[2], block_[6], block_[10], block_[14]);
            quarter(block_[3], block_[7], block_[11], block_[15]);
            quarter(block_[0], block_[5], block_[10], block_[15]);
            quarter(block_[1], block_[6], block_[11], block_[12]);
            quarter(block_[2], block_[7], block_[8],  block_[13]);
            quarter(block_[3], block_[4], block_[9],  block_[14]);
        }
        for (std::size_t i = 0; i < 16; ++i) block_[i] += state_[i];
        if (++state_[12] == 0) ++state_[13];
        pos_ = 0;
    }

    std::array<std::uint32_t, 16> state_{};
    std::array<std::uint32_t, 16> block_{};
    std::size_t pos_ = 16;
};

} // namespace bluenoise

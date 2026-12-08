#include "formats.hpp"
#include "rng.hpp"
#include "vac.hpp"

#include <cstdio>
#include <stdexcept>

using namespace bluenoise;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static Seed seedFrom(std::uint8_t fill) {
    Seed s{};
    for (std::size_t i = 0; i < s.size(); ++i) s[i] = static_cast<std::uint8_t>(fill + i * 7);
    return s;
}

int main() {
    // ChaCha20 block, RFC 8439 2.3.2: key 00..1f, counter 1, nonce 00:00:00:09:00:00:00:4a:00:00:00:00
    {
        Seed s{};
        for (int i = 0; i < 32; ++i) s[i] = static_cast<std::uint8_t>(i);
        s[32] = 1; s[39] = 9; s[43] = 0x4a;
        Rng rng(s);
        const std::uint32_t expected[] = {0xe4e7f110, 0x15593bd1, 0x1fdd0f50, 0xc47120a3,
                                          0xc7f4d1c7, 0x0368c033, 0x9aaa2204, 0x4e6cd4c3};
        for (const auto e : expected) CHECK(rng.next() == e);
    }

    // every half survives half -> float -> half
    for (std::uint32_t h = 0; h < 65536; ++h) {
        if ((h & 0x7c00u) == 0x7c00u && (h & 0x3ffu)) continue; // nan
        CHECK(floatToHalf(halfToFloat(static_cast<std::uint16_t>(h))) == h);
    }
    CHECK(floatToHalf(1.0f) == 0x3c00);

    // 8 bit generation: flat histogram, mean exactly 0.5
    {
        std::vector<int> hist(256);
        double sum = 0;
        for (std::uint32_t r = 0; r < 4096; ++r) {
            const double v = generate(GenerationFormat::Gray8, r, 4096);
            ++hist[static_cast<std::size_t>(std::lround(v * 255))];
            sum += v;
        }
        for (const int h : hist) CHECK(h == 16);
        CHECK(std::abs(sum / 4096 - 0.5) < 1e-12);
    }

    // void-and-cluster: permutation, reproducible, seed dependent, anticorrelated neighbours
    {
        constexpr int n = 32;
        const auto run = [&](const Seed& s) { Rng rng(s); return VoidAndCluster(n, 1.5, rng).run(); };
        const auto a = run(seedFrom(1)), b = run(seedFrom(1)), c = run(seedFrom(2));
        CHECK(a == b);
        CHECK(a != c);

        std::vector<int> seen(n * n);
        for (const auto r : a) { CHECK(r < n * n); ++seen[r]; }
        for (const int s : seen) CHECK(s == 1);

        double corr = 0;
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                const double v0 = a[y * n + x] / double(n * n - 1) - 0.5;
                const double v1 = a[y * n + (x + 1) % n] / double(n * n - 1) - 0.5;
                corr += v0 * v1 * 12; // variance of a uniform [0,1] is 1/12
            }
        corr /= n * n;
        std::printf("lag-1 correlation %.3f (white noise: ~0)\n", corr);
        CHECK(corr < -0.1);
    }

    // the row summaries and incremental energies agree with a brute-force scan at every step,
    // including sizes where the kernel wraps onto itself (n < 13) and non-square-friendly ones
    for (const int n : {8, 12, 13, 24, 31}) {
        try {
            Rng rng(seedFrom(static_cast<std::uint8_t>(n)));
            const auto verified = VoidAndCluster(n, 1.5, rng, true).run();
            Rng again(seedFrom(static_cast<std::uint8_t>(n)));
            CHECK(verified == VoidAndCluster(n, 1.5, again).run()); // verifying changes nothing
        } catch (const std::logic_error& e) {
            std::printf("FAIL n=%d: %s\n", n, e.what());
            ++failures;
        }
    }

    std::puts(failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}

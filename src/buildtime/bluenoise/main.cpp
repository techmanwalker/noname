// Build-time blue noise texture factory. Driven by cmake/BlueNoise.cmake, see blue_noise_texture().

#include "containers.hpp"
#include "vac.hpp"

#include <CLI/CLI.hpp>

#include <cstdio>
#include <fstream>
#include <map>
#include <string>

using namespace bluenoise;

int main(int argc, char** argv) {
    CLI::App app{"Generates a tileable blue noise texture with void-and-cluster"};

    std::string textureName, seedHex, output;
    int size = 64;
    double sigma = 1.5;
    GenerationFormat generation = GenerationFormat::Gray8;
    ExportFormat exportFormat = ExportFormat::RGBA8;

    const std::map<std::string, GenerationFormat> generationFormats{
        {"gray8", GenerationFormat::Gray8},   {"gray16", GenerationFormat::Gray16},
        {"gray16f", GenerationFormat::Gray16F}, {"gray32f", GenerationFormat::Gray32F}};
    const std::map<std::string, ExportFormat> exportFormats{
        {"rgba8", ExportFormat::RGBA8},     {"rgba16", ExportFormat::RGBA16},
        {"rgba16f", ExportFormat::RGBA16F}, {"rgba32f", ExportFormat::RGBA32F}};

    app.add_option("--name", textureName)->required();
    app.add_option("--size", size)->check(CLI::Range(8, 1024));
    app.add_option("--generation-format", generation)
        ->transform(CLI::CheckedTransformer(generationFormats, CLI::ignore_case));
    app.add_option("--export-format", exportFormat)
        ->transform(CLI::CheckedTransformer(exportFormats, CLI::ignore_case));
    app.add_option("--seed", seedHex, "96 hex digits (384 bit)")->required();
    app.add_option("--sigma", sigma, "Gaussian sigma of the energy filter, in pixels")->check(CLI::PositiveNumber);
    app.add_option("--output", output)->required();
    CLI11_PARSE(app, argc, argv);

    const auto seed = parseSeed(seedHex);
    if (!seed) {
        std::fprintf(stderr, "bluenoise_gen: --seed must be exactly 96 hex digits\n");
        return 2;
    }
    for (auto& c : seedHex) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    Rng rng(*seed);
    const auto rank = VoidAndCluster(size, sigma, rng).run();

    const auto count = static_cast<std::uint32_t>(rank.size());
    std::vector<double> values(rank.size());
    for (std::size_t i = 0; i < rank.size(); ++i)
        values[i] = generate(generation, rank[i], count);

    // greppable with `strings` in the final binary (the resource is embedded uncompressed)
    char sigmaText[32];
    std::snprintf(sigmaText, sizeof sigmaText, "%g", sigma);
    const std::string text = "background-bluenoise v1 name=" + textureName + " size=" + std::to_string(size)
        + " gen=" + std::string(name(generation)) + " export=" + std::string(name(exportFormat))
        + " sigma=" + sigmaText + " seed=" + seedHex;

    const auto file = encode(size, exportFormat, pack(exportFormat, values), text);

    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
    if (!out) {
        std::fprintf(stderr, "bluenoise_gen: cannot write %s\n", output.c_str());
        return 1;
    }
    std::puts(text.c_str());
    return 0;
}

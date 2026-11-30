#include "frame.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>

namespace lunar::golden {
namespace {

constexpr std::array<char, 8> kMagic{'L', 'U', 'N', 'A', 'R', 'G', 'F', '1'};
constexpr std::uint32_t kFormatRgba8 = 0;
constexpr std::uint32_t kHeaderBytes = 24;

[[nodiscard]] std::uint32_t read_u32(const std::uint8_t* bytes) noexcept {
    return static_cast<std::uint32_t>(bytes[0])
        | (static_cast<std::uint32_t>(bytes[1]) << 8U)
        | (static_cast<std::uint32_t>(bytes[2]) << 16U)
        | (static_cast<std::uint32_t>(bytes[3]) << 24U);
}

} // namespace

Frame load_frame(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("unable to open golden frame: " + path.string());
    }

    std::array<std::uint8_t, kHeaderBytes> header{};
    input.read(reinterpret_cast<char*>(header.data()), header.size());
    if (!input || input.gcount() != static_cast<std::streamsize>(header.size())) {
        throw std::runtime_error("golden frame header is truncated: " + path.string());
    }
    if (!std::equal(kMagic.begin(), kMagic.end(), header.begin())) {
        throw std::runtime_error("golden frame magic is invalid: " + path.string());
    }

    Frame frame;
    frame.width = read_u32(header.data() + 8);
    frame.height = read_u32(header.data() + 12);
    const std::uint32_t format = read_u32(header.data() + 16);
    frame.flags = read_u32(header.data() + 20);
    if (format != kFormatRgba8) {
        throw std::runtime_error("golden frame format is not RGBA8: " + path.string());
    }
    if (frame.width == 0 || frame.height == 0) {
        throw std::runtime_error("golden frame has zero dimensions: " + path.string());
    }

    const std::size_t byte_count = static_cast<std::size_t>(frame.width) * frame.height * 4U;
    frame.rgba8.resize(byte_count);
    input.read(reinterpret_cast<char*>(frame.rgba8.data()), static_cast<std::streamsize>(byte_count));
    if (!input || input.gcount() != static_cast<std::streamsize>(byte_count)) {
        throw std::runtime_error("golden frame payload is truncated: " + path.string());
    }
    return frame;
}

double psnr(const Frame& actual, const Frame& expected) {
    if (actual.width != expected.width || actual.height != expected.height) {
        throw std::invalid_argument("golden frame dimensions do not match");
    }
    if (actual.rgba8.size() != expected.rgba8.size()) {
        throw std::invalid_argument("golden frame channel counts do not match");
    }

    long double squared_error = 0.0L;
    std::size_t samples = 0;
    for (std::size_t index = 0; index < actual.rgba8.size(); index += 4U) {
        for (std::size_t channel = 0; channel < 3U; ++channel) {
            const long double difference =
                (static_cast<long double>(actual.rgba8[index + channel])
                 - static_cast<long double>(expected.rgba8[index + channel]))
                / 255.0L;
            squared_error += difference * difference;
            ++samples;
        }
    }
    if (samples == 0) {
        return 0.0;
    }
    const long double mse = squared_error / static_cast<long double>(samples);
    if (mse <= 0.0L) {
        return std::numeric_limits<double>::infinity();
    }
    return static_cast<double>(10.0L * std::log10(1.0L / mse));
}

} // namespace lunar::golden

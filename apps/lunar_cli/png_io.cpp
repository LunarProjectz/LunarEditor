#include "png_io.hpp"

#include <png.h>

#include <cstddef>
#include <stdexcept>
#include <string>

namespace lunar::cli {

void write_png(
    const std::filesystem::path& path,
    std::uint32_t width,
    std::uint32_t height,
    std::span<const std::uint8_t> rgba8) {
    if (width == 0 || height == 0) {
        throw std::runtime_error("PNG dimensions must be positive");
    }
    const std::size_t expected =
        static_cast<std::size_t>(width) * height * 4U;
    if (rgba8.size() != expected) {
        throw std::runtime_error("PNG pixel buffer has the wrong size");
    }

    if (!path.parent_path().empty()) {
        std::filesystem::create_directories(path.parent_path());
    }

    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = width;
    image.height = height;
    image.format = PNG_FORMAT_RGBA;

    const std::string file = path.string();
    if (png_image_write_to_file(
            &image,
            file.c_str(),
            0,
            rgba8.data(),
            0,
            nullptr)
        == 0) {
        throw std::runtime_error("unable to write PNG: " + file + ": " + image.message);
    }
}

} // namespace lunar::cli

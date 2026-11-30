#include "lunar/gpu/shader_loader.hpp"

#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace lunar::gpu {

ShaderSource::ShaderSource(std::filesystem::path path, std::string source)
    : path_(std::move(path)), source_(std::move(source)) {
    std::error_code error;
    modified_ = std::filesystem::last_write_time(path_, error);
    if (!error) {
        size_ = std::filesystem::file_size(path_, error);
        if (error) {
            size_ = source_.size();
        }
    } else {
        size_ = source_.size();
    }
}

ShaderSource ShaderSource::from_file(const std::filesystem::path& path) {
    return ShaderSource(path, read_file(path));
}

ShaderSource::ShaderSource(ShaderSource&& other) noexcept
    : path_(std::move(other.path_)),
      source_(std::move(other.source_)),
      modified_(other.modified_),
      size_(other.size_) {}

ShaderSource& ShaderSource::operator=(ShaderSource&& other) noexcept {
    if (this != &other) {
        path_ = std::move(other.path_);
        source_ = std::move(other.source_);
        modified_ = other.modified_;
        size_ = other.size_;
    }
    return *this;
}

std::string ShaderSource::read_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        throw std::runtime_error("unable to open WGSL file: " + path.string());
    }
    std::string source{
        std::istreambuf_iterator<char>(input),
        std::istreambuf_iterator<char>()};
    if (!input.eof() && input.fail()) {
        throw std::runtime_error("unable to read WGSL file: " + path.string());
    }
    return source;
}

bool ShaderSource::metadata_changed() const {
    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path_, error);
    if (error) {
        return false;
    }
    const auto size = std::filesystem::file_size(path_, error);
    if (error) {
        return false;
    }
    return modified != modified_ || size != size_;
}

bool ShaderSource::reload_if_changed() {
    std::lock_guard lock(mutex_);
    if (!metadata_changed()) {
        return false;
    }

    std::string updated;
    try {
        updated = read_file(path_);
    } catch (const std::exception&) {
        return false;
    }

    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path_, error);
    if (!error) {
        modified_ = modified;
    }
    const auto size = std::filesystem::file_size(path_, error);
    size_ = error ? updated.size() : size;
    source_ = std::move(updated);
    return true;
}

std::string ShaderSource::source() const {
    std::lock_guard lock(mutex_);
    return source_;
}

bool ShaderSource::file_changed() const {
    std::lock_guard lock(mutex_);
    return metadata_changed();
}

ShaderFileSnapshot ShaderSource::read_snapshot() const {
    struct FileMeta {
        std::filesystem::file_time_type modified{};
        std::uintmax_t size{0};
    };
    const auto read_meta = [this]() -> FileMeta {
        std::error_code error;
        const auto modified = std::filesystem::last_write_time(path_, error);
        if (error) {
            return {};
        }
        const auto size = std::filesystem::file_size(path_, error);
        return {modified, error ? 0 : size};
    };

    const FileMeta before = read_meta();
    std::string source = read_file(path_);
    FileMeta after = read_meta();
    if (after.modified != before.modified || after.size != before.size) {
        // The file changed while it was being read; re-read once and record the
        // metadata observed after the second read.
        source = read_file(path_);
        after = read_meta();
    }

    const std::uintmax_t size = after.size != 0 ? after.size : source.size();
    return {std::move(source), after.modified, size};
}

void ShaderSource::commit(ShaderFileSnapshot snapshot) {
    std::lock_guard lock(mutex_);
    modified_ = snapshot.modified;
    size_ = snapshot.size;
    source_ = std::move(snapshot.source);
}

std::string ShaderSource::snapshot() const {
    std::lock_guard lock(mutex_);
    return source_;
}

const std::filesystem::path& ShaderSource::path() const noexcept {
    return path_;
}

} // namespace lunar::gpu

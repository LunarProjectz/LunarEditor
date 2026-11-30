#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace lunar::io_aep {

enum class AepFormat {
    BinaryRifx,
    Xml,
};

struct AepAttribute {
    std::string name;
    std::string value;

    [[nodiscard]] friend bool operator==(const AepAttribute&, const AepAttribute&) = default;
};

/// Format-neutral node. Binary nodes use FourCC `kind`, raw `data`, and file
/// `offset`. A LIST uses its list type as `kind` and stores its payload as
/// children. XML nodes use element `kind`, attributes, and direct `text`.
struct AepNode {
    std::string kind;
    std::vector<std::uint8_t> data;
    std::string text;
    std::vector<AepAttribute> attributes;
    std::vector<AepNode> children;
    std::size_t offset{0};

    [[nodiscard]] friend bool operator==(const AepNode&, const AepNode&) = default;
};

struct AepDocument {
    AepFormat format{AepFormat::BinaryRifx};
    AepNode root;

    [[nodiscard]] friend bool operator==(const AepDocument&, const AepDocument&) = default;
};

class AepParseError final : public std::runtime_error {
public:
    AepParseError(std::string message, std::size_t offset = 0);

    [[nodiscard]] std::size_t offset() const noexcept;

private:
    std::size_t offset_;
};

inline constexpr std::size_t kMaxAepInputBytes = 2ULL * 1024ULL * 1024ULL * 1024ULL;
inline constexpr std::size_t kMaxAepDepth = 128;
inline constexpr std::size_t kMaxAepNodes = 1'000'000;

[[nodiscard]] AepDocument parse_aep(std::span<const std::uint8_t> bytes);
[[nodiscard]] AepDocument parse_aep_binary(std::span<const std::uint8_t> bytes);
[[nodiscard]] AepDocument parse_aep_xml(std::string_view text);
[[nodiscard]] AepDocument parse_aep_file(const std::filesystem::path& path);

[[nodiscard]] const AepNode* find_child(const AepNode& node, std::string_view kind);
[[nodiscard]] std::vector<const AepNode*> find_children(
    const AepNode& node,
    std::string_view kind);

} // namespace lunar::io_aep

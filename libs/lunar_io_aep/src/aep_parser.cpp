#include "lunar/io_aep/aep_ast.hpp"

#include <pugixml.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lunar::io_aep {
namespace {

[[nodiscard]] std::uint32_t read_be32(
    std::span<const std::uint8_t> bytes,
    std::size_t offset,
    std::string_view context) {
    if (offset > bytes.size() || bytes.size() - offset < 4) {
        throw AepParseError(std::string(context) + ": truncated 32-bit field", offset);
    }
    return (static_cast<std::uint32_t>(bytes[offset]) << 24)
        | (static_cast<std::uint32_t>(bytes[offset + 1]) << 16)
        | (static_cast<std::uint32_t>(bytes[offset + 2]) << 8)
        | static_cast<std::uint32_t>(bytes[offset + 3]);
}

[[nodiscard]] std::string fourcc_at(
    std::span<const std::uint8_t> bytes,
    std::size_t offset) {
    if (offset > bytes.size() || bytes.size() - offset < 4) {
        throw AepParseError("RIFX: truncated FourCC", offset);
    }
    return std::string(
        reinterpret_cast<const char*>(bytes.data() + offset),
        4);
}

[[nodiscard]] bool is_container_chunk(std::string_view kind) noexcept {
    // Inferred clean-room container set. Unknown chunks remain opaque.
    return kind == "Fold" || kind == "Item" || kind == "Comp" || kind == "Layr"
        || kind == "tdgp" || kind == "eflp";
}

[[nodiscard]] std::vector<AepNode> parse_chunk_list(
    std::span<const std::uint8_t> bytes,
    std::size_t begin,
    std::size_t end,
    std::size_t depth,
    std::size_t& node_count) {
    if (depth > kMaxAepDepth) {
        throw AepParseError("RIFX: maximum nesting depth exceeded", begin);
    }

    std::vector<AepNode> children;
    std::size_t position = begin;
    while (position < end) {
        if (end - position < 8) {
            throw AepParseError("RIFX: truncated chunk header", position);
        }
        if (node_count >= kMaxAepNodes) {
            throw AepParseError("RIFX: maximum node count exceeded", position);
        }

        const std::string kind = fourcc_at(bytes, position);
        const std::uint32_t size = read_be32(bytes, position + 4, "RIFX chunk");
        const std::uint64_t data_begin = static_cast<std::uint64_t>(position) + 8U;
        const std::uint64_t data_end = data_begin + static_cast<std::uint64_t>(size);
        const std::uint64_t padded_end = data_end + static_cast<std::uint64_t>(size & 1U);
        if (data_end > end) {
            throw AepParseError("RIFX: chunk payload exceeds its container", position);
        }
        if (padded_end > end) {
            throw AepParseError("RIFX: missing odd-size padding byte", position);
        }

        AepNode node;
        node.kind = kind;
        node.offset = position;
        const auto payload_begin = bytes.begin() + static_cast<std::ptrdiff_t>(data_begin);
        const auto payload_end = bytes.begin() + static_cast<std::ptrdiff_t>(data_end);
        node.data.assign(payload_begin, payload_end);

        if (is_container_chunk(kind)) {
            node.children = parse_chunk_list(
                bytes,
                static_cast<std::size_t>(data_begin),
                static_cast<std::size_t>(data_end),
                depth + 1,
                node_count);
        }

        children.push_back(std::move(node));
        ++node_count;
        position = static_cast<std::size_t>(padded_end);
    }

    if (position != end) {
        throw AepParseError("RIFX: chunk padding overran its container", position);
    }
    return children;
}

[[nodiscard]] AepNode xml_to_node(
    const pugi::xml_node& element,
    std::size_t depth,
    std::size_t& node_count) {
    if (depth > kMaxAepDepth) {
        throw AepParseError("XML: maximum nesting depth exceeded");
    }
    if (node_count >= kMaxAepNodes) {
        throw AepParseError("XML: maximum node count exceeded");
    }

    AepNode node;
    node.kind = element.name();
    for (const auto& attribute : element.attributes()) {
        node.attributes.push_back(AepAttribute{attribute.name(), attribute.value()});
    }
    for (const auto& child : element.children()) {
        if (child.type() == pugi::node_element) {
            node.children.push_back(xml_to_node(child, depth + 1, node_count));
        } else if (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata) {
            node.text.append(child.value());
        }
    }
    ++node_count;
    return node;
}

[[nodiscard]] std::size_t first_non_whitespace(std::string_view text) noexcept {
    std::size_t index = 0;
    if (text.size() >= 3
        && static_cast<std::uint8_t>(text[0]) == 0xEF
        && static_cast<std::uint8_t>(text[1]) == 0xBB
        && static_cast<std::uint8_t>(text[2]) == 0xBF) {
        index = 3;
    }
    while (index < text.size()) {
        const char character = text[index];
        if (character != ' ' && character != '\t' && character != '\r' && character != '\n') {
            break;
        }
        ++index;
    }
    return index;
}

} // namespace

AepParseError::AepParseError(std::string message, std::size_t offset)
    : std::runtime_error(std::move(message)), offset_(offset) {}

std::size_t AepParseError::offset() const noexcept {
    return offset_;
}

AepDocument parse_aep_binary(std::span<const std::uint8_t> bytes) {
    if (bytes.size() > kMaxAepInputBytes) {
        throw AepParseError("RIFX: input exceeds the 2 GiB safety limit");
    }
    if (bytes.size() < 12) {
        throw AepParseError("RIFX: input is too short for the form header", 0);
    }
    if (fourcc_at(bytes, 0) != "RIFX") {
        throw AepParseError("RIFX: expected RIFX magic", 0);
    }

    const std::uint32_t form_size = read_be32(bytes, 4, "RIFX form");
    if (form_size < 4) {
        throw AepParseError("RIFX: form size does not include Egg!", 4);
    }
    const std::uint64_t total_size = static_cast<std::uint64_t>(form_size) + 8U;
    if (total_size > bytes.size()) {
        throw AepParseError("RIFX: declared form is truncated", 4);
    }
    if (total_size != bytes.size()) {
        throw AepParseError("RIFX: trailing bytes after the form", static_cast<std::size_t>(total_size));
    }
    if (fourcc_at(bytes, 8) != "Egg!") {
        throw AepParseError("RIFX: expected Egg! form type", 8);
    }

    AepDocument document;
    document.format = AepFormat::BinaryRifx;
    document.root.kind = "Egg!";
    document.root.offset = 8;
    std::size_t node_count = 0;
    document.root.children = parse_chunk_list(
        bytes,
        12,
        static_cast<std::size_t>(total_size),
        1,
        node_count);
    return document;
}

AepDocument parse_aep_xml(std::string_view text) {
    if (text.size() > kMaxAepInputBytes) {
        throw AepParseError("XML: input exceeds the 2 GiB safety limit");
    }
    if (text.size() >= 2
        && ((static_cast<std::uint8_t>(text[0]) == 0xFF
             && static_cast<std::uint8_t>(text[1]) == 0xFE)
            || (static_cast<std::uint8_t>(text[0]) == 0xFE
                && static_cast<std::uint8_t>(text[1]) == 0xFF))) {
        throw AepParseError("XML: UTF-16 input is not supported; provide UTF-8");
    }
    if (text.find("<!DOCTYPE") != std::string_view::npos
        || text.find("<!ENTITY") != std::string_view::npos) {
        throw AepParseError("XML: DTD and entity declarations are not allowed");
    }

    pugi::xml_document xml;
    const auto result = xml.load_buffer(text.data(), text.size(), pugi::parse_default);
    if (!result) {
        throw AepParseError(
            std::string("XML: ") + result.description(),
            static_cast<std::size_t>(result.offset));
    }
    const auto root = xml.document_element();
    if (!root) {
        throw AepParseError("XML: document has no root element");
    }

    std::size_t node_count = 0;
    AepDocument document;
    document.format = AepFormat::Xml;
    document.root = xml_to_node(root, 1, node_count);
    return document;
}

AepDocument parse_aep(std::span<const std::uint8_t> bytes) {
    if (bytes.size() > kMaxAepInputBytes) {
        throw AepParseError("AEP: input exceeds the 2 GiB safety limit");
    }
    if (bytes.empty()) {
        throw AepParseError("AEP: empty input");
    }
    if (bytes.size() >= 4 && fourcc_at(bytes, 0) == "RIFX") {
        return parse_aep_binary(bytes);
    }

    const std::string_view text(
        reinterpret_cast<const char*>(bytes.data()),
        bytes.size());
    if (first_non_whitespace(text) < text.size() && text[first_non_whitespace(text)] == '<') {
        return parse_aep_xml(text);
    }
    throw AepParseError("AEP: unsupported format; expected RIFX or XML");
}

AepDocument parse_aep_file(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) {
        throw AepParseError("AEP: unable to open input file");
    }
    const auto end = input.tellg();
    if (end < 0) {
        throw AepParseError("AEP: unable to determine input file size");
    }
    const auto unsigned_size = static_cast<std::uint64_t>(static_cast<std::streamoff>(end));
    if (unsigned_size > kMaxAepInputBytes) {
        throw AepParseError("AEP: input file exceeds the 2 GiB safety limit");
    }

    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(unsigned_size));
    input.seekg(0, std::ios::beg);
    if (!bytes.empty()) {
        input.read(
            reinterpret_cast<char*>(bytes.data()),
            static_cast<std::streamsize>(bytes.size()));
        if (!input) {
            throw AepParseError("AEP: failed to read the complete input file");
        }
    }
    return parse_aep(bytes);
}

const AepNode* find_child(const AepNode& node, std::string_view kind) {
    for (const auto& child : node.children) {
        if (child.kind == kind) {
            return &child;
        }
    }
    return nullptr;
}

std::vector<const AepNode*> find_children(const AepNode& node, std::string_view kind) {
    std::vector<const AepNode*> matches;
    for (const auto& child : node.children) {
        if (child.kind == kind) {
            matches.push_back(&child);
        }
    }
    return matches;
}

} // namespace lunar::io_aep

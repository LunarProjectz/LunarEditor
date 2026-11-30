#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers.hpp>

#include "lunar/io_aep/aep_ast.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using lunar::io_aep::AepDocument;
using lunar::io_aep::AepNode;
using lunar::io_aep::AepParseError;
using Bytes = std::vector<std::uint8_t>;

void append_u32(Bytes& bytes, std::uint32_t value) {
    bytes.push_back(static_cast<std::uint8_t>(value >> 24));
    bytes.push_back(static_cast<std::uint8_t>(value >> 16));
    bytes.push_back(static_cast<std::uint8_t>(value >> 8));
    bytes.push_back(static_cast<std::uint8_t>(value));
}

void append_fourcc(Bytes& bytes, std::string_view fourcc) {
    for (const char character : fourcc) {
        bytes.push_back(static_cast<std::uint8_t>(character));
    }
}

void append_chunk(Bytes& bytes, std::string_view fourcc, const Bytes& payload) {
    append_fourcc(bytes, fourcc);
    append_u32(bytes, static_cast<std::uint32_t>(payload.size()));
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    if ((payload.size() & 1U) != 0U) {
        bytes.push_back(0);
    }
}

[[nodiscard]] Bytes payload(std::string_view text) {
    return Bytes(text.begin(), text.end());
}

[[nodiscard]] Bytes make_rifx(const std::vector<AepNode>& chunks) {
    Bytes form;
    append_fourcc(form, "Egg!");
    for (const auto& chunk : chunks) {
        append_chunk(form, chunk.kind, chunk.data);
    }
    Bytes result;
    append_fourcc(result, "RIFX");
    append_u32(result, static_cast<std::uint32_t>(form.size()));
    result.insert(result.end(), form.begin(), form.end());
    return result;
}

void append_list(Bytes& bytes, std::string_view type, const Bytes& children) {
    Bytes list = payload(type);
    list.insert(list.end(), children.begin(), children.end());
    append_chunk(bytes, "LIST", list);
}

[[nodiscard]] Bytes with_eflp_and_folder(bool legacy = false) {
    const auto append_container = legacy ? append_chunk : append_list;
    Bytes effects;
    append_chunk(effects, "pjef", payload("ADBE Test Effect"));
    append_chunk(effects, "pjef", payload("S_Test"));

    Bytes property;
    if (legacy) {
        append_chunk(property, "tdmn", payload("property"));
    } else {
        Bytes parameters;
        append_chunk(parameters, "tdmn", payload("property"));
        append_list(property, "parT", parameters);
    }
    Bytes layer;
    append_container(layer, "tdgp", property);
    append_chunk(layer, "pard", Bytes{0, 1, 2, 3, 4});
    append_chunk(layer, "ldat", payload("layer-data"));
    append_chunk(layer, "lhd3", payload("header"));
    append_chunk(layer, "cdat", payload("comments"));
    Bytes comp;
    append_container(comp, "Layr", layer);
    Bytes item;
    append_container(item, "Comp", comp);
    Bytes folder;
    append_container(folder, "Item", item);

    Bytes result;
    append_fourcc(result, "RIFX");
    Bytes form;
    append_fourcc(form, "Egg!");
    append_chunk(form, "head", payload("version"));
    append_container(form, "eflp", effects);
    append_container(form, "Fold", folder);
    append_u32(result, static_cast<std::uint32_t>(form.size()));
    result.insert(result.end(), form.begin(), form.end());
    return result;
}

} // namespace

TEST_CASE("RIFX parses the Egg form and named top-level chunks", "[aep][binary]") {
    const Bytes bytes = with_eflp_and_folder();
    const AepDocument document = lunar::io_aep::parse_aep_binary(bytes);

    REQUIRE(document.format == lunar::io_aep::AepFormat::BinaryRifx);
    REQUIRE(document.root.kind == "Egg!");
    REQUIRE(document.root.offset == 8);
    REQUIRE(document.root.children.size() == 3);
    REQUIRE(document.root.children[0].kind == "head");
    REQUIRE(document.root.children[0].data == payload("version"));
    REQUIRE(document.root.children[0].offset == 12);
    REQUIRE(document.root.children[1].kind == "eflp");
    REQUIRE(document.root.children[2].kind == "Fold");
}

TEST_CASE("RIFX parses nested containers and preserves raw payloads", "[aep][binary]") {
    bool legacy = false;
    SECTION("standard LIST framing") {}
    SECTION("legacy bare containers") { legacy = true; }
    const AepDocument document = lunar::io_aep::parse_aep_binary(with_eflp_and_folder(legacy));
    const auto& root = document.root;

    const auto* effects = lunar::io_aep::find_child(root, "eflp");
    REQUIRE(effects != nullptr);
    REQUIRE(lunar::io_aep::find_children(*effects, "pjef").size() == 2);
    REQUIRE(effects->children[0].data == payload("ADBE Test Effect"));

    const auto* folder = lunar::io_aep::find_child(root, "Fold");
    REQUIRE(folder != nullptr);
    const auto* item = lunar::io_aep::find_child(*folder, "Item");
    REQUIRE(item != nullptr);
    const auto* comp = lunar::io_aep::find_child(*item, "Comp");
    REQUIRE(comp != nullptr);
    const auto* layer = lunar::io_aep::find_child(*comp, "Layr");
    REQUIRE(layer != nullptr);
    const auto* group = lunar::io_aep::find_child(*layer, "tdgp");
    REQUIRE(group != nullptr);
    const auto* parameters = legacy ? group : lunar::io_aep::find_child(*group, "parT");
    REQUIRE(parameters != nullptr);
    const auto* property = lunar::io_aep::find_child(*parameters, "tdmn");
    REQUIRE(property != nullptr);
    REQUIRE(property->data == payload("property"));
    REQUIRE(lunar::io_aep::find_child(*layer, "pard")->data == Bytes{0, 1, 2, 3, 4});
    REQUIRE(lunar::io_aep::find_child(*layer, "ldat")->data == payload("layer-data"));
    REQUIRE(lunar::io_aep::find_child(*layer, "lhd3")->data == payload("header"));
    REQUIRE(lunar::io_aep::find_child(*layer, "cdat")->data == payload("comments"));
}

TEST_CASE("Unknown chunks remain opaque", "[aep][binary]") {
    Bytes unknown;
    append_chunk(unknown, "zzzz", Bytes{0xFF, 0x00, 0x80, 0x01});
    const auto document = lunar::io_aep::parse_aep_binary(
        make_rifx({AepNode{"zzzz", unknown, {}, {}, {}, 0}}));

    REQUIRE(document.root.children.size() == 1);
    REQUIRE(document.root.children[0].kind == "zzzz");
    REQUIRE(document.root.children[0].data == unknown);
    REQUIRE(document.root.children[0].children.empty());
}

TEST_CASE("Format detection accepts RIFX and XML", "[aep][binary][xml]") {
    REQUIRE(lunar::io_aep::parse_aep(with_eflp_and_folder()).format
            == lunar::io_aep::AepFormat::BinaryRifx);
    REQUIRE(lunar::io_aep::parse_aep(payload("<aep/>")).format
            == lunar::io_aep::AepFormat::Xml);
}

TEST_CASE("RIFX rejects invalid magic and form type", "[aep][binary]") {
    Bytes bytes = with_eflp_and_folder();
    bytes[0] = 'X';
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_binary(bytes), AepParseError);

    bytes = with_eflp_and_folder();
    bytes[8] = 'X';
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_binary(bytes), AepParseError);
}

TEST_CASE("RIFX rejects truncated headers payloads and padding", "[aep][binary]") {
    Bytes bytes = with_eflp_and_folder();
    for (const std::size_t size : {std::size_t{0}, std::size_t{4}, std::size_t{11}, bytes.size() - 1}) {
        CAPTURE(size);
        const Bytes truncated(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size));
        REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_binary(truncated), AepParseError);
    }

    Bytes odd;
    append_fourcc(odd, "RIFX");
    append_u32(odd, 13);
    append_fourcc(odd, "Egg!");
    append_fourcc(odd, "head");
    append_u32(odd, 1);
    odd.push_back('x');
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_binary(odd), AepParseError);
}

TEST_CASE("RIFX rejects oversized chunk lengths and trailing bytes", "[aep][binary]") {
    Bytes bytes = with_eflp_and_folder();
    bytes.push_back(0);
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_binary(bytes), AepParseError);

    Bytes form;
    append_fourcc(form, "Egg!");
    append_fourcc(form, "head");
    append_u32(form, 0xFFFF'FFFFU);
    Bytes result;
    append_fourcc(result, "RIFX");
    append_u32(result, static_cast<std::uint32_t>(form.size()));
    result.insert(result.end(), form.begin(), form.end());
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_binary(result), AepParseError);
}

TEST_CASE("RIFX rejects malformed nested containers", "[aep][binary]") {
    Bytes layer;
    append_fourcc(layer, "Layr");
    append_u32(layer, 4);
    append_fourcc(layer, "bad");
    const auto document = make_rifx({AepNode{"Layr", layer, {}, {}, {}, 0}});
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_binary(document), AepParseError);
}

TEST_CASE("RIFX LIST checks its type and bounds before reading children", "[aep][binary]") {
    Bytes list = payload("parT");
    SECTION("short type") { list.pop_back(); }
    SECTION("truncated child header") { append_fourcc(list, "tdmn"); }
    SECTION("child payload overrun") {
        append_fourcc(list, "tdmn");
        append_u32(list, 10);
    }
    SECTION("little-endian child size") {
        append_chunk(list, "tdmn", payload("x"));
        list[8] = 1;
        list[11] = 0;
    }
    SECTION("a LIST's own padding cannot satisfy a child padding requirement") {
        append_chunk(list, "tdmn", payload("x"));
        list.pop_back();
    }
    const auto bytes = make_rifx({
        AepNode{"LIST", list, {}, {}, {}, 0},
        AepNode{"head", payload("sibling"), {}, {}, {}, 0},
    });
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_binary(bytes), AepParseError);
}

TEST_CASE("RIFX accepts an empty LIST followed by a sibling", "[aep][binary]") {
    const auto document = lunar::io_aep::parse_aep_binary(make_rifx({
        AepNode{"LIST", payload("parT"), {}, {}, {}, 0},
        AepNode{"head", payload("x"), {}, {}, {}, 0},
    }));
    REQUIRE(document.root.children.size() == 2);
    REQUIRE(document.root.children[0].kind == "parT");
    REQUIRE(document.root.children[0].children.empty());
    REQUIRE(document.root.children[1].offset == 24);
}

TEST_CASE("Bare legacy names inside a standard LIST remain opaque", "[aep][binary]") {
    Bytes list = payload("parT");
    append_chunk(list, "Layr", payload("raw"));
    const auto document = lunar::io_aep::parse_aep_binary(
        make_rifx({AepNode{"LIST", list, {}, {}, {}, 0}}));
    const auto& layer = document.root.children.at(0).children.at(0);
    REQUIRE(layer.kind == "Layr");
    REQUIRE(layer.data == payload("raw"));
    REQUIRE(layer.children.empty());
}

TEST_CASE("RIFX enforces a depth limit", "[aep][binary]") {
    Bytes nested;
    for (int depth = 0; depth < 130; ++depth) {
        Bytes wrapper;
        append_list(wrapper, "Fold", nested);
        nested = std::move(wrapper);
    }
    auto root_list = payload("Fold");
    root_list.insert(root_list.end(), nested.begin(), nested.end());
    REQUIRE_THROWS_WITH(
        lunar::io_aep::parse_aep_binary(make_rifx({AepNode{"LIST", root_list, {}, {}, {}, 0}})),
        "RIFX: maximum nesting depth exceeded");
}

TEST_CASE("AEP file parsing roundtrips bytes", "[aep][binary]") {
    const Bytes bytes = with_eflp_and_folder();
    const auto path = std::filesystem::temp_directory_path() / "lunar_aep_parser_test.aep";
    {
        std::ofstream output(path, std::ios::binary);
        output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    const auto document = lunar::io_aep::parse_aep_file(path);
    std::filesystem::remove(path);

    REQUIRE(document.root.children.size() == 3);
}

TEST_CASE("XML builds the same AST with attributes and text", "[aep][xml]") {
    const std::string xml =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
        "<aep version=\"26\"><project name=\"Demo\"><comp width=\"1080\">"
        "Hello &amp; goodbye<layer id=\"7\"/></comp></project></aep>";
    const AepDocument document = lunar::io_aep::parse_aep_xml(xml);

    REQUIRE(document.format == lunar::io_aep::AepFormat::Xml);
    REQUIRE(document.root.kind == "aep");
    REQUIRE(document.root.attributes.size() == 1);
    REQUIRE(document.root.attributes[0].name == "version");
    REQUIRE(document.root.attributes[0].value == "26");
    const auto* project = lunar::io_aep::find_child(document.root, "project");
    REQUIRE(project != nullptr);
    REQUIRE(project->attributes[0].value == "Demo");
    const auto* comp = lunar::io_aep::find_child(*project, "comp");
    REQUIRE(comp != nullptr);
    REQUIRE(comp->text == "Hello & goodbye");
    REQUIRE(lunar::io_aep::find_child(*comp, "layer") != nullptr);
}

TEST_CASE("XML rejects malformed documents DTDs and unsupported UTF-16", "[aep][xml]") {
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_xml("<aep><project></aep>"), AepParseError);
    REQUIRE_THROWS_AS(
        lunar::io_aep::parse_aep_xml("<!DOCTYPE aep [<!ENTITY x \"boom\">]><aep>&x;</aep>"),
        AepParseError);
    const std::array<std::uint8_t, 2> utf16_bom{0xFF, 0xFE};
    const std::string utf16(reinterpret_cast<const char*>(utf16_bom.data()), utf16_bom.size());
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_xml(utf16), AepParseError);
}

TEST_CASE("XML enforces a depth limit", "[aep][xml]") {
    std::string xml;
    for (int depth = 0; depth < 130; ++depth) {
        xml += "<x>";
    }
    xml += "leaf";
    for (int depth = 0; depth < 130; ++depth) {
        xml += "</x>";
    }
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_xml(xml), AepParseError);
}

TEST_CASE("Missing input files are rejected", "[aep]") {
    const auto path = std::filesystem::temp_directory_path() / "lunar_aep_missing_test_file_20261129.aep";
    REQUIRE_FALSE(std::filesystem::exists(path));
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep_file(path), AepParseError);
}

TEST_CASE("Format detection accepts UTF-8 BOM and leading whitespace", "[aep][xml]") {
    const Bytes bytes = payload("\xEF\xBB\xBF \n\t<aep/>");
    REQUIRE(lunar::io_aep::parse_aep(bytes).format == lunar::io_aep::AepFormat::Xml);
}

TEST_CASE("Unsupported input is rejected", "[aep]") {
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep(payload("not an AEP")), AepParseError);
    REQUIRE_THROWS_AS(lunar::io_aep::parse_aep({}), AepParseError);
}

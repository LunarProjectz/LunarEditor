#include <catch2/catch_test_macros.hpp>

#include "lunar/core/project.hpp"
#include "lunar/core/validate.hpp"
#include "lunar/io_aep/importer.hpp"

#include <string>
#include <vector>

namespace {

[[nodiscard]] lunar::io_aep::AepDocument xml_document(std::string_view xml) {
    return lunar::io_aep::parse_aep_xml(xml);
}

[[nodiscard]] lunar::io_aep::AepNode pjef(std::string name) {
    lunar::io_aep::AepNode node;
    node.kind = "pjef";
    node.data.assign(name.begin(), name.end());
    return node;
}

} // namespace

TEST_CASE("XML import consumes explicit comp and layer metadata", "[aep][import]") {
    const auto document = xml_document(
        "<aep><project name=\"Demo\"><comp name=\"Main\" width=\"1280\" height=\"720\" "
        "frameRate=\"29.97\"><layers><layer name=\"Clip\"/></layers>"
        "<effects><effect matchName=\"ADBE Fill\"/><pjef>S_TriTone</pjef>"
        "<effect matchName=\"Unknown Effect\"/></effects></comp></project></aep>");

    const auto result = lunar::io_aep::import_aep_document(document, "demo.aepx");
    REQUIRE(lunar::is_valid(result.project));
    REQUIRE(result.project.name == "demo");
    REQUIRE(result.project.comps.size() == 1);
    const auto& comp = result.project.comps.front();
    REQUIRE(comp.name == "Main");
    REQUIRE(comp.width == 1280);
    REQUIRE(comp.height == 720);
    REQUIRE(comp.frame_rate == lunar::RationalFps(30000, 1001));
    REQUIRE(comp.layers.size() == 1);
    REQUIRE(comp.layers.front().name == "Clip");
    REQUIRE(comp.layers.front().effects.size() == 3);
    REQUIRE(comp.layers.front().effects[0].match_name == "fx.fused.fill");
    REQUIRE(comp.layers.front().effects[1].match_name == "fx.fused.tritone");
    REQUIRE(comp.layers.front().effects[2].match_name == "Unknown Effect");
    REQUIRE(result.report.entries.size() == 3);
    REQUIRE(result.report.entries[2].status == lunar::io_aep::ImportStatus::Unsupported);
    REQUIRE_FALSE(result.report.warnings.empty());
}

TEST_CASE("Binary import maps discoverable pjef effects", "[aep][import]") {
    lunar::io_aep::AepDocument document;
    document.format = lunar::io_aep::AepFormat::BinaryRifx;
    document.root.kind = "Egg!";
    lunar::io_aep::AepNode effects;
    effects.kind = "eflp";
    effects.children = {pjef("PEDG2"), pjef("ADBE Samurai")};
    document.root.children = {effects};

    const auto result = lunar::io_aep::import_aep_document(document, "benchmark.aep");
    REQUIRE(lunar::is_valid(result.project));
    REQUIRE(result.project.comps.front().layers.front().effects.size() == 2);
    REQUIRE(result.project.comps.front().layers.front().effects[0].match_name == "fx.deep_glow");
    REQUIRE(result.project.comps.front().layers.front().effects[1].match_name == "ml.ai_roto");
    REQUIRE(result.report.entries.size() == 2);
    REQUIRE_FALSE(result.report.warnings.empty());
}

TEST_CASE("Import without effects remains a valid project", "[aep][import]") {
    const auto document = xml_document("<aep><comp name=\"Empty\"/></aep>");
    const auto result = lunar::io_aep::import_aep_document(document, "empty.aepx");
    REQUIRE(lunar::is_valid(result.project));
    REQUIRE(result.project.comps.front().layers.front().effects.empty());
    REQUIRE(result.report.entries.empty());
}

TEST_CASE("Import options override the project name", "[aep][import]") {
    const auto document = xml_document("<aep/>");
    lunar::io_aep::AepImportOptions options;
    options.project_name = "Custom Project";
    const auto result = lunar::io_aep::import_aep_document(document, "source.aepx", options);
    REQUIRE(result.project.name == "Custom Project");
}

TEST_CASE("Empty source names receive a stable fallback", "[aep][import]") {
    const auto document = xml_document("<aep/>");
    const auto result = lunar::io_aep::import_aep_document(document, "");
    REQUIRE(result.project.name == "Imported AE Project");
}

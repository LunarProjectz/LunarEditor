#include <catch2/catch_test_macros.hpp>

#include "lunar/core/project.hpp"
#include "lunar/core/validate.hpp"
#include "lunar/gpu/render_graph.hpp"
#include "lunar/io_aep/importer.hpp"

#include <algorithm>
#include <filesystem>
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

TEST_CASE("XML import scopes effects to their compositions and layers", "[aep][import]") {
    const auto document = xml_document(R"xml(
        <aep>
          <effects><effect matchName="Project Catalog"/></effects>
          <folder><comp name="Main" duration="2.5" width="640">
            <layers>
              <layer name="A"><effects><effect matchName="ADBE Fill"/></effects></layer>
              <layer name="B"><effect matchName="S_TriTone"/></layer>
            </layers>
            <effects><effect matchName="ADBE Tile"/></effects>
          </comp></folder>
          <comp name="Other" durationTicks="123" duration="12" width="320">
            <layer name="C"><pjef>PEDG</pjef></layer>
          </comp>
        </aep>)xml");
    const auto result = lunar::io_aep::import_aep_document(document, "scoped.aepx");
    REQUIRE(lunar::is_valid(result.project));
    REQUIRE(result.project.comps.size() == 2);
    const auto& main = result.project.comps[0];
    const auto& other = result.project.comps[1];
    REQUIRE(main.name == "Main");
    REQUIRE(main.width == 640);
    REQUIRE(main.duration == lunar::kTicksPerSecond * 5 / 2);
    REQUIRE(main.work_area_end == main.duration);
    REQUIRE(main.layers.size() == 3);
    REQUIRE(main.layers[0].name == "A");
    REQUIRE(main.layers[1].name == "B");
    REQUIRE(main.layers[2].name == "Imported Effects");
    REQUIRE(other.name == "Other");
    REQUIRE(other.width == 320);
    REQUIRE(other.duration == 123);
    REQUIRE(other.layers.size() == 1);
    REQUIRE(other.layers[0].name == "C");

    const std::vector<std::string> expected{
        "fx.fused.fill", "fx.fused.tritone", "fx.motion_tile", "fx.deep_glow"};
    std::vector<std::string> actual;
    for (const auto& comp : result.project.comps) {
        for (const auto& layer : comp.layers) {
            REQUIRE(layer.in_point == 0);
            REQUIRE(layer.out_point == comp.duration);
            REQUIRE(layer.effects.size() == 1);
            actual.push_back(layer.effects.front().match_name);
        }
    }
    REQUIRE(actual == expected);
    REQUIRE(result.report.entries.size() == expected.size());
}

TEST_CASE("Invalid XML duration metadata uses a positive fallback", "[aep][import]") {
    for (const auto duration : {"0", "-1", "nan", "inf", "1e100", "1e-30", "2bad"}) {
        CAPTURE(duration);
        const std::string xml = std::string("<comp durationTicks=\"999999999999999999999\" duration=\"")
            + duration + "\"><layer/></comp>";
        const auto result = lunar::io_aep::import_aep_document(xml_document(xml), "duration.aepx");
        const auto& comp = result.project.comps.front();
        REQUIRE(comp.duration == 10 * lunar::kTicksPerSecond);
        REQUIRE(comp.layers.front().out_point == comp.duration);
        REQUIRE(lunar::is_valid(result.project));
    }
}

TEST_CASE("Imported AEP and AEPX effects reach the render graph at frame zero", "[aep][import][dag]") {
    for (const auto filename : {"synthetic.aep", "synthetic.aepx"}) {
        CAPTURE(filename);
        const auto path = std::filesystem::path(LUNAR_PROJECT_SOURCE_DIR) / "tests/fixtures" / filename;
        const auto document = lunar::io_aep::parse_aep_file(path);
        const auto imported = lunar::io_aep::import_aep_document(document, filename);
        REQUIRE(lunar::is_valid(imported.project));
        const auto& comp = imported.project.comps.front();
        const auto& layer = comp.layers.front();
        const auto graph = lunar::gpu::compile_render_graph(comp, lunar::ticks_from_frame(0, comp.frame_rate));
        REQUIRE(graph.stats.layers_rendered == 1);
        REQUIRE(graph.stats.layers_culled == 0);
        REQUIRE(std::any_of(graph.nodes.begin(), graph.nodes.end(), [&](const auto& node) {
            return node.layer_id == layer.id && node.kind == lunar::gpu::RenderNodeKind::PixelOp;
        }));
        REQUIRE(lunar::gpu::compile_render_graph(comp, comp.duration).stats.layers_rendered == 0);
    }
}

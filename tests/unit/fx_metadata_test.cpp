#include <catch2/catch_test_macros.hpp>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

using Json = nlohmann::json;

struct Descriptor {
    std::string file;
    std::string id;
};

const std::vector<Descriptor> kDescriptors{{
    {"brightness_contrast.meta.json", "fx.fused.brightness_contrast"},
    {"curves.meta.json", "fx.fused.curves"},
    {"hue_sat.meta.json", "fx.fused.hue_sat"},
    {"change_color.meta.json", "fx.fused.change_color"},
    {"fill.meta.json", "fx.fused.fill"},
    {"invert.meta.json", "fx.fused.invert"},
    {"tritone.meta.json", "fx.fused.tritone"},
    {"motion_tile.meta.json", "fx.motion_tile"},
}};

[[nodiscard]] Json load_json(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
        throw std::runtime_error("missing effect descriptor: " + path.string());
    }
    return Json::parse(input);
}

} // namespace

TEST_CASE("Fused effect descriptors are complete and stable", "[fx][metadata]") {
    const std::filesystem::path shader_root =
        std::filesystem::path(LUNAR_PROJECT_SOURCE_DIR) / "shaders/fx";
    REQUIRE(std::filesystem::exists(shader_root / "fused_pixel_ops.wgsl"));

    for (const Descriptor& descriptor : kDescriptors) {
        CAPTURE(descriptor.file);
        const std::filesystem::path path = shader_root / descriptor.file;
        const Json json = load_json(path);

        REQUIRE(json.at("schema_version").get<int>() == 1);
        REQUIRE(json.at("id").get<std::string>() == descriptor.id);
        REQUIRE(json.at("display_name").is_string());
        REQUIRE(
            json.at("shader").get<std::string>()
            == "shaders/fx/fused_pixel_ops.wgsl");
        REQUIRE(json.at("parameters").is_array());
        REQUIRE_FALSE(json.at("parameters").empty());

        std::set<std::string> names;
        for (const Json& parameter : json.at("parameters")) {
            REQUIRE(parameter.at("name").is_string());
            REQUIRE(parameter.at("label").is_string());
            REQUIRE(parameter.at("type").is_string());
            const std::string name = parameter.at("name").get<std::string>();
            REQUIRE(names.insert(name).second);
            const std::string type = parameter.at("type").get<std::string>();
            const bool type_ok =
                type == "float" || type == "bool" || type == "color"
                || type == "curve" || type == "enum";
            REQUIRE(type_ok);
            REQUIRE(parameter.contains("default"));
        }
    }

    REQUIRE(load_json(shader_root / "brightness_contrast.meta.json")
                .at("parameters")
                .size()
            == 3);
    REQUIRE(load_json(shader_root / "curves.meta.json").at("parameters").size() == 4);
    REQUIRE(load_json(shader_root / "hue_sat.meta.json").at("parameters").size() == 25);
    REQUIRE(load_json(shader_root / "change_color.meta.json").at("parameters").size() == 6);
    REQUIRE(load_json(shader_root / "fill.meta.json").at("parameters").size() == 2);
    REQUIRE(load_json(shader_root / "invert.meta.json").at("parameters").size() == 4);
    REQUIRE(load_json(shader_root / "tritone.meta.json").at("parameters").size() == 4);
    REQUIRE(load_json(shader_root / "motion_tile.meta.json").at("parameters").size() == 6);
}

#include <catch2/catch_test_macros.hpp>

#include "lunar/io_aep/effect_map.hpp"

#include <nlohmann/json.hpp>

#include <array>
#include <fstream>
#include <set>
#include <string>

namespace {

[[nodiscard]] nlohmann::json load_map() {
    std::ifstream input(std::string(LUNAR_PROJECT_SOURCE_DIR) + "/docs/AE_MATCHNAME_MAP.json");
    if (!input) {
        throw std::runtime_error("failed to open AE_MATCHNAME_MAP.json");
    }
    nlohmann::json json;
    input >> json;
    return json;
}

[[nodiscard]] std::string route_name(lunar::io_aep::EffectRoute route) {
    return std::string(lunar::io_aep::effect_route_name(route));
}

} // namespace

TEST_CASE("The V1 map contains 28 unique AE match names", "[aep][effects]") {
    const auto json = load_map();
    REQUIRE(json.at("schema_version").get<int>() == 1);
    const auto& effects = json.at("effects");
    REQUIRE(effects.is_array());
    REQUIRE(effects.size() == 28);
    REQUIRE(lunar::io_aep::kEffectMappings.size() == 28);

    std::set<std::string> names;
    for (const auto& effect : effects) {
        names.insert(effect.at("ae_match_name").get<std::string>());
    }
    REQUIRE(names.size() == 28);
}

TEST_CASE("The C++ map and JSON map stay identical", "[aep][effects]") {
    const auto json = load_map();
    const auto& effects = json.at("effects");
    for (std::size_t index = 0; index < lunar::io_aep::kEffectMappings.size(); ++index) {
        CAPTURE(index);
        const auto& mapping = lunar::io_aep::kEffectMappings[index];
        const auto& entry = effects[index];
        REQUIRE(entry.at("ae_match_name").get<std::string_view>() == mapping.ae_match_name);
        REQUIRE(entry.at("native_node_id").get<std::string_view>() == mapping.native_node_id);
        REQUIRE(entry.at("display_name").get<std::string_view>() == mapping.display_name);
        REQUIRE(entry.at("route").get<std::string>() == route_name(mapping.route));
    }
}

TEST_CASE("Mapping lookup handles known and unknown effects", "[aep][effects]") {
    const auto* deep_glow = lunar::io_aep::find_effect_mapping("PEDG2");
    REQUIRE(deep_glow != nullptr);
    REQUIRE(deep_glow->native_node_id == "fx.deep_glow");
    REQUIRE(deep_glow->route == lunar::io_aep::EffectRoute::Native);

    const auto* roto = lunar::io_aep::find_effect_mapping("ADBE Samurai");
    REQUIRE(roto != nullptr);
    REQUIRE(roto->route == lunar::io_aep::EffectRoute::Ml);

    REQUIRE(lunar::io_aep::find_effect_mapping("Unknown Effect") == nullptr);
}

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "lunar/gpu/render_graph.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace lunar;
using namespace lunar::gpu;

[[nodiscard]] CompState make_comp(std::int32_t width = 64, std::int32_t height = 36) {
    CompState comp;
    comp.width = width;
    comp.height = height;
    comp.background_color = glm::dvec4(0.1, 0.2, 0.3, 1.0);
    comp.duration = 1000;
    return comp;
}

[[nodiscard]] LayerState make_layer(
    std::string name,
    LayerKind kind,
    TimeTicks in_point = 0,
    TimeTicks out_point = 1000) {
    LayerState layer;
    layer.name = std::move(name);
    layer.kind = kind;
    layer.in_point = in_point;
    layer.out_point = out_point;
    layer.start_time = 0;
    return layer;
}

void add_effect(LayerState& layer, std::string match_name, double parameter = 0.0) {
    EffectInstance effect;
    effect.match_name = std::move(match_name);
    effect.name = effect.match_name;
    effect.parameters.push_back(make_animated_property("param", make_number(parameter)));
    layer.effects.push_back(std::move(effect));
}

[[nodiscard]] std::vector<NodeIndex> nodes_of(const RenderGraph& graph, RenderNodeKind kind) {
    std::vector<NodeIndex> result;
    for (NodeIndex index = 0; index < graph.nodes.size(); ++index) {
        if (graph.nodes[index].kind == kind) {
            result.push_back(index);
        }
    }
    return result;
}

[[nodiscard]] std::optional<NodeIndex> find_node(
    const RenderGraph& graph,
    RenderNodeKind kind,
    EntityId layer_id = kInvalidEntityId) {
    for (NodeIndex index = 0; index < graph.nodes.size(); ++index) {
        const RenderNode& node = graph.nodes[index];
        if (node.kind == kind && (layer_id == kInvalidEntityId || node.layer_id == layer_id)) {
            return index;
        }
    }
    return std::nullopt;
}

[[nodiscard]] std::optional<NodeIndex> composite_for(const RenderGraph& graph, EntityId layer_id) {
    return find_node(graph, RenderNodeKind::CompositeBlend, layer_id);
}

[[nodiscard]] MaskVertex make_vertex(double x, double y) {
    MaskVertex vertex;
    vertex.position = glm::dvec2(x, y);
    return vertex;
}

} // namespace

TEST_CASE("Empty comp produces background and display", "[gpu][dag]") {
    CompState comp = make_comp();
    comp.layers.clear();

    const RenderGraph graph = compile_render_graph(comp, 0);
    REQUIRE(graph.nodes.size() == 2);
    REQUIRE(graph.root == 1);
    REQUIRE(graph.nodes[0].kind == RenderNodeKind::SolidColor);
    REQUIRE(graph.nodes[0].color == comp.background_color);
    REQUIRE(graph.nodes[1].kind == RenderNodeKind::OCIODisplay);
    REQUIRE(graph.nodes[1].inputs.size() == 1);
    REQUIRE(graph.nodes[1].inputs[0] == 0);
    REQUIRE(graph.stats.layers_total == 0);
}

TEST_CASE("Layer activity uses half-open in/out points", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState first = make_layer("first", LayerKind::Solid, 0, 10);
    LayerState second = make_layer("second", LayerKind::Solid, 10, 20);
    LayerState third = make_layer("third", LayerKind::Solid, 20, 30);
    const EntityId first_id = first.id;
    const EntityId second_id = second.id;
    const EntityId third_id = third.id;
    comp.layers = {first, second, third};

    const RenderGraph at_fifteen = compile_render_graph(comp, 15);
    REQUIRE(at_fifteen.stats.layers_total == 3);
    REQUIRE(at_fifteen.stats.layers_rendered == 1);
    REQUIRE(at_fifteen.stats.layers_culled == 2);
    const auto composites = nodes_of(at_fifteen, RenderNodeKind::CompositeBlend);
    REQUIRE(composites.size() == 1);
    REQUIRE(at_fifteen.nodes[composites[0]].layer_id == second_id);

    const RenderGraph at_ten = compile_render_graph(comp, 10);
    REQUIRE(at_ten.stats.layers_rendered == 1);
    REQUIRE(at_ten.nodes[nodes_of(at_ten, RenderNodeKind::CompositeBlend)[0]].layer_id == second_id);

    const RenderGraph at_thirty = compile_render_graph(comp, 30);
    REQUIRE(at_thirty.stats.layers_rendered == 0);
    REQUIRE(at_thirty.stats.layers_culled == 3);
    REQUIRE(nodes_of(at_thirty, RenderNodeKind::CompositeBlend).empty());
    REQUIRE(nodes_of(at_ten, RenderNodeKind::CompositeBlend)[0] != 0);
    REQUIRE(first_id != second_id);
    REQUIRE(second_id != third_id);
}

TEST_CASE("Disabled and zero-opacity layers are culled", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState disabled = make_layer("disabled", LayerKind::Solid);
    disabled.enabled = false;
    add_effect(disabled, "fx.fused.invert");

    LayerState transparent = make_layer("transparent", LayerKind::Solid);
    transparent.opacity = make_animated_property("opacity", make_number(0.0));
    add_effect(transparent, "fx.deep_glow");

    comp.layers = {disabled, transparent};

    const RenderGraph graph = compile_render_graph(comp, 0);
    REQUIRE(graph.stats.layers_rendered == 0);
    REQUIRE(graph.stats.layers_culled == 2);
    REQUIRE(nodes_of(graph, RenderNodeKind::CompositeBlend).empty());
    REQUIRE(nodes_of(graph, RenderNodeKind::PixelOp).empty());
    REQUIRE(nodes_of(graph, RenderNodeKind::ComputeFX).empty());
}

TEST_CASE("Layers composite bottom to top", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState top = make_layer("top", LayerKind::Solid);
    LayerState middle = make_layer("middle", LayerKind::Solid);
    LayerState bottom = make_layer("bottom", LayerKind::Solid);
    const EntityId top_id = top.id;
    const EntityId middle_id = middle.id;
    const EntityId bottom_id = bottom.id;
    comp.layers = {top, middle, bottom};

    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto top_composite = composite_for(graph, top_id);
    const auto middle_composite = composite_for(graph, middle_id);
    const auto bottom_composite = composite_for(graph, bottom_id);
    REQUIRE(top_composite.has_value());
    REQUIRE(middle_composite.has_value());
    REQUIRE(bottom_composite.has_value());

    REQUIRE(graph.nodes[*top_composite].inputs[0] == *middle_composite);
    REQUIRE(graph.nodes[*middle_composite].inputs[0] == *bottom_composite);
    REQUIRE(graph.nodes[*bottom_composite].inputs[0] != kInvalidNode);
    REQUIRE(graph.nodes[graph.nodes[*bottom_composite].inputs[0]].kind == RenderNodeKind::SolidColor);
}

TEST_CASE("Adjacent pixel effects fuse and compute effects split the chain", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState layer = make_layer("fx", LayerKind::Solid);
    add_effect(layer, "fx.fused.curves");
    add_effect(layer, "fx.fused.hue_sat");
    add_effect(layer, "fx.fused.brightness_contrast");
    add_effect(layer, "fx.deep_glow");
    add_effect(layer, "fx.fused.invert");
    add_effect(layer, "fx.fused.fill");
    comp.layers = {layer};

    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto pixel_nodes = nodes_of(graph, RenderNodeKind::PixelOp);
    REQUIRE(pixel_nodes.size() == 2);
    REQUIRE(graph.nodes[pixel_nodes[0]].pixel_ops.size() == 3);
    REQUIRE(graph.nodes[pixel_nodes[0]].pixel_ops[0].kind == PixelOpKind::Curves);
    REQUIRE(graph.nodes[pixel_nodes[0]].pixel_ops[1].kind == PixelOpKind::HueSaturation);
    REQUIRE(graph.nodes[pixel_nodes[0]].pixel_ops[2].kind == PixelOpKind::BrightnessContrast);
    REQUIRE(graph.nodes[pixel_nodes[1]].pixel_ops.size() == 2);
    REQUIRE(graph.nodes[pixel_nodes[1]].pixel_ops[0].kind == PixelOpKind::Invert);
    REQUIRE(graph.nodes[pixel_nodes[1]].pixel_ops[1].kind == PixelOpKind::Fill);
    REQUIRE(nodes_of(graph, RenderNodeKind::ComputeFX).size() == 1);
    REQUIRE(graph.stats.pixel_ops_fused == 5);
}

TEST_CASE("Fusion cap splits long pixel chains", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState layer = make_layer("long", LayerKind::Solid);
    for (int index = 0; index < 10; ++index) {
        add_effect(layer, "fx.fused.invert", static_cast<double>(index));
    }
    comp.layers = {layer};

    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto pixel_nodes = nodes_of(graph, RenderNodeKind::PixelOp);
    REQUIRE(pixel_nodes.size() == 2);
    REQUIRE(graph.nodes[pixel_nodes[0]].pixel_ops.size() == 8);
    REQUIRE(graph.nodes[pixel_nodes[1]].pixel_ops.size() == 2);
    REQUIRE(graph.stats.fusion_splits == 1);
}

TEST_CASE("Fusion can be disabled without changing semantics", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState layer = make_layer("unfused", LayerKind::Solid);
    add_effect(layer, "fx.fused.curves");
    add_effect(layer, "fx.fused.invert");
    comp.layers = {layer};

    RenderConfig config;
    config.fuse_pixel_ops = false;
    const RenderGraph graph = compile_render_graph(comp, 0, config);
    REQUIRE(nodes_of(graph, RenderNodeKind::PixelOp).size() == 2);
    REQUIRE(graph.stats.fusion_splits == 0);
}

TEST_CASE("Cache keys are stable and sensitive to pixel changes", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState layer = make_layer("cache", LayerKind::Solid);
    add_effect(layer, "fx.fused.brightness_contrast", 1.0);
    const EntityId layer_id = layer.id;
    comp.layers = {layer};

    const RenderGraph first = compile_render_graph(comp, 0);
    const RenderGraph second = compile_render_graph(comp, 0);
    REQUIRE(first.nodes.size() == second.nodes.size());
    for (std::size_t index = 0; index < first.nodes.size(); ++index) {
        REQUIRE(first.nodes[index].cache_key == second.nodes[index].cache_key);
    }

    LayerState renamed = comp.layers[0];
    renamed.name = "renamed";
    comp.layers[0] = renamed;
    const RenderGraph renamed_graph = compile_render_graph(comp, 0);
    for (std::size_t index = 0; index < first.nodes.size(); ++index) {
        REQUIRE(first.nodes[index].cache_key == renamed_graph.nodes[index].cache_key);
    }

    comp.layers[0].effects[0].parameters[0].base_value = make_number(2.0);
    const RenderGraph changed = compile_render_graph(comp, 0);
    const auto first_pixel = find_node(first, RenderNodeKind::PixelOp, layer_id);
    const auto changed_pixel = find_node(changed, RenderNodeKind::PixelOp, layer_id);
    REQUIRE(first_pixel.has_value());
    REQUIRE(changed_pixel.has_value());
    REQUIRE(first.nodes[*first_pixel].cache_key != changed.nodes[*changed_pixel].cache_key);
    REQUIRE(first.nodes[first.root].cache_key != changed.nodes[changed.root].cache_key);

    RenderConfig high_res;
    high_res.width = 128;
    high_res.height = 72;
    const RenderGraph resized = compile_render_graph(comp, 0, high_res);
    REQUIRE(first.nodes[0].cache_key != resized.nodes[0].cache_key);

    RenderConfig full_precision;
    full_precision.precision = Precision::Full;
    const RenderGraph precise = compile_render_graph(comp, 0, full_precision);
    REQUIRE(first.nodes[0].cache_key != precise.nodes[0].cache_key);
}

TEST_CASE("Parent transforms are baked into child pixel ops", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState parent = make_layer("parent", LayerKind::Null);
    parent.transform.position = make_animated_property("position", make_vec3(glm::dvec3(100.0, 0.0, 0.0)));
    LayerState child = make_layer("child", LayerKind::Solid);
    child.parent_id = parent.id;
    const EntityId child_id = child.id;
    comp.layers = {child, parent};

    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto pixel = find_node(graph, RenderNodeKind::PixelOp, child_id);
    REQUIRE(pixel.has_value());
    REQUIRE(graph.nodes[*pixel].pixel_ops.size() == 1);
    REQUIRE(graph.nodes[*pixel].pixel_ops[0].kind == PixelOpKind::Transform);
    REQUIRE(graph.nodes[*pixel].pixel_ops[0].matrix[3][0] == Catch::Approx(100.0));
    REQUIRE(composite_for(graph, parent.id).has_value() == false);
}

TEST_CASE("Mask shapes and properties are evaluated at the requested time", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState layer = make_layer("masked", LayerKind::Solid);
    MaskPath mask;
    mask.name = "mask";
    mask.feather = make_animated_property("feather", make_number(2.0));
    mask.expansion = make_animated_property("expansion", make_number(3.0));
    mask.opacity = make_animated_property("opacity", make_number(50.0));

    MaskShapeKeyframe first;
    first.time = 0;
    first.vertices = {make_vertex(0.0, 0.0), make_vertex(10.0, 0.0), make_vertex(10.0, 10.0)};
    MaskShapeKeyframe second;
    second.time = 100;
    second.vertices = {make_vertex(0.0, 0.0), make_vertex(20.0, 0.0), make_vertex(20.0, 20.0)};
    mask.shape_keyframes = {first, second};
    layer.masks.push_back(mask);
    const EntityId layer_id = layer.id;
    comp.layers = {layer};

    const RenderGraph graph = compile_render_graph(comp, 50);
    const auto mask_node = find_node(graph, RenderNodeKind::MaskRaster, layer_id);
    REQUIRE(mask_node.has_value());
    REQUIRE(graph.nodes[*mask_node].masks.size() == 1);
    const auto& value = graph.nodes[*mask_node].masks[0];
    REQUIRE(value.vertices.size() == 3);
    REQUIRE(value.vertices[1].position.x == Catch::Approx(15.0));
    REQUIRE(value.vertices[1].position.y == Catch::Approx(0.0));
    REQUIRE(value.feather == Catch::Approx(2.0));
    REQUIRE(value.expansion == Catch::Approx(3.0));
    REQUIRE(value.opacity == Catch::Approx(0.5));
}

TEST_CASE("Track mattes reuse a disabled matte layer without compositing it", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState matte = make_layer("matte", LayerKind::Solid);
    matte.enabled = false;
    LayerState target = make_layer("target", LayerKind::Solid);
    target.mode = TrackMatteMode::Alpha;
    target.track_matte_layer_id = matte.id;
    const EntityId matte_id = matte.id;
    const EntityId target_id = target.id;
    comp.layers = {target, matte};

    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto composite = composite_for(graph, target_id);
    REQUIRE(composite.has_value());
    REQUIRE(graph.nodes[*composite].track_matte == TrackMatteMode::Alpha);
    REQUIRE(graph.nodes[*composite].inputs.size() == 3);
    REQUIRE(graph.nodes[*composite].inputs[2] != kInvalidNode);
    REQUIRE(graph.nodes[graph.nodes[*composite].inputs[2]].layer_id == matte_id);
    REQUIRE_FALSE(composite_for(graph, matte_id).has_value());
}

TEST_CASE("Adjustment layers modify only the accumulated backdrop", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState top = make_layer("top", LayerKind::Solid);
    LayerState adjustment = make_layer("adjustment", LayerKind::Adjustment);
    add_effect(adjustment, "fx.fused.invert");
    LayerState bottom = make_layer("bottom", LayerKind::Solid);
    const EntityId top_id = top.id;
    const EntityId adjustment_id = adjustment.id;
    const EntityId bottom_id = bottom.id;
    comp.layers = {top, adjustment, bottom};

    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto bottom_composite = composite_for(graph, bottom_id);
    const auto top_composite = composite_for(graph, top_id);
    const auto adjustment_node = find_node(graph, RenderNodeKind::PixelOp, adjustment_id);
    REQUIRE(bottom_composite.has_value());
    REQUIRE(top_composite.has_value());
    REQUIRE(adjustment_node.has_value());
    REQUIRE(graph.nodes[*adjustment_node].inputs[0] == *bottom_composite);
    REQUIRE(graph.nodes[*top_composite].inputs[0] == *adjustment_node);
}

TEST_CASE("Opaque full-frame solids cull lower layers", "[gpu][dag]") {
    ProjectState project;
    CompState comp = make_comp();
    project.comps.push_back(comp);

    Asset solid_asset;
    solid_asset.kind = AssetKind::Solid;
    solid_asset.color = glm::dvec4(1.0, 1.0, 1.0, 1.0);
    solid_asset.width = comp.width;
    solid_asset.height = comp.height;
    project.assets.push_back(solid_asset);

    LayerState top = make_layer("cover", LayerKind::Solid);
    top.source_id = solid_asset.id;
    LayerState bottom = make_layer("hidden", LayerKind::Solid);
    bottom.source_id = solid_asset.id;
    const EntityId bottom_id = bottom.id;
    const EntityId top_id = top.id;
    project.comps[0].layers = {top, bottom};

    const RenderGraph graph = compile_render_graph(
        project.comps[0],
        0,
        {},
        RenderContext{&project, nullptr});
    REQUIRE(graph.stats.occluder_culls == 1);
    REQUIRE(composite_for(graph, top_id).has_value());
    REQUIRE_FALSE(composite_for(graph, bottom_id).has_value());
}

TEST_CASE("Precomp layers become explicit deferred boundaries", "[gpu][dag]") {
    ProjectState project;
    CompState child = make_comp(32, 18);
    child.name = "child";
    project.comps.push_back(child);
    const EntityId child_id = project.comps[0].id;

    CompState parent = make_comp();
    parent.name = "parent";
    LayerState precomp = make_layer("precomp", LayerKind::Precomp);
    precomp.source_id = child_id;
    parent.layers = {precomp};
    project.comps.push_back(parent);

    const RenderGraph graph = compile_render_graph(
        project.comps[1],
        0,
        {},
        RenderContext{&project, nullptr});
    const auto precomp_node = find_node(graph, RenderNodeKind::Precomp);
    REQUIRE(precomp_node.has_value());
    REQUIRE(graph.nodes[*precomp_node].status == RenderNodeStatus::Deferred);
    REQUIRE(graph.nodes[*precomp_node].source_comp_index == 0);
}

TEST_CASE("Contiguous 3D layers batch into one deferred scene node", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState upper = make_layer("upper", LayerKind::Solid);
    upper.three_d = true;
    LayerState lower = make_layer("lower", LayerKind::Solid);
    lower.three_d = true;
    LayerState flat = make_layer("flat", LayerKind::Solid);
    comp.layers = {upper, lower, flat};

    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto groups = nodes_of(graph, RenderNodeKind::Scene3DPBR);
    REQUIRE(groups.size() == 1);
    REQUIRE(graph.nodes[groups[0]].status == RenderNodeStatus::Deferred);
    REQUIRE(graph.nodes[groups[0]].layer_indices.size() == 2);
    REQUIRE(graph.nodes[groups[0]].layer_indices[0] == 0);
    REQUIRE(graph.nodes[groups[0]].layer_indices[1] == 1);
}

TEST_CASE("A pure 3D run is preserved in the render graph", "[gpu][dag]") {
    CompState comp = make_comp();
    comp.layers = {make_layer("camera", LayerKind::Camera3D),
                   make_layer("mesh", LayerKind::Mesh3D),
                   make_layer("light", LayerKind::Light3D)};
    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto groups = nodes_of(graph, RenderNodeKind::Scene3DPBR);
    REQUIRE(groups.size() == 1);
    REQUIRE(graph.nodes[groups.front()].status == RenderNodeStatus::Deferred);
    REQUIRE(graph.nodes[groups.front()].layer_indices == std::vector<std::uint32_t>{0, 1, 2});
    const auto composites = nodes_of(graph, RenderNodeKind::CompositeBlend);
    REQUIRE(composites.size() == 1);
    REQUIRE(graph.nodes[composites.front()].inputs[1] == groups.front());
}

TEST_CASE("Masked adjustments retain the backdrop and signed mask expansion", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState adjustment = make_layer("masked invert", LayerKind::Adjustment);
    add_effect(adjustment, "fx.fused.invert");
    MaskPath mask;
    mask.vertices = {make_vertex(0, 0), make_vertex(24, 0), make_vertex(24, 24), make_vertex(0, 24)};
    mask.expansion.base_value = make_number(-2.0);
    adjustment.masks.push_back(mask);
    comp.layers = {adjustment};
    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto composite = composite_for(graph, adjustment.id);
    REQUIRE(composite.has_value());
    const auto& inputs = graph.nodes[*composite].inputs;
    REQUIRE(graph.nodes[inputs[0]].kind == RenderNodeKind::SolidColor);
    const auto& mask_node = graph.nodes[inputs[1]];
    REQUIRE(mask_node.kind == RenderNodeKind::MaskRaster);
    REQUIRE(mask_node.masks.front().expansion == -2.0);
    REQUIRE(graph.nodes[mask_node.inputs.front()].kind == RenderNodeKind::PixelOp);
}

TEST_CASE("Parent cycles terminate with an error", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState first = make_layer("first", LayerKind::Solid);
    LayerState second = make_layer("second", LayerKind::Solid);
    first.parent_id = second.id;
    second.parent_id = first.id;
    comp.layers = {first, second};

    const RenderGraph graph = compile_render_graph(comp, 0);
    REQUIRE(nodes_of(graph, RenderNodeKind::CompositeBlend).size() == 2);
    const bool reported = std::any_of(
        graph.issues.begin(),
        graph.issues.end(),
        [](const CompileIssue& issue) {
            return issue.severity == CompileIssue::Severity::Error;
        });
    REQUIRE(reported);
}

TEST_CASE("Parent and mask changes alter the dependent cache keys", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState parent = make_layer("parent", LayerKind::Null);
    parent.transform.position = make_animated_property("position", make_vec3(glm::dvec3(100.0, 0.0, 0.0)));
    LayerState child = make_layer("child", LayerKind::Solid);
    child.parent_id = parent.id;
    const EntityId child_id = child.id;
    comp.layers = {child, parent};

    const RenderGraph before = compile_render_graph(comp, 0);
    const auto before_pixel = find_node(before, RenderNodeKind::PixelOp, child_id);
    REQUIRE(before_pixel.has_value());

    comp.layers[1].transform.position = make_animated_property(
        "position",
        make_vec3(glm::dvec3(200.0, 0.0, 0.0)));
    const RenderGraph after = compile_render_graph(comp, 0);
    const auto after_pixel = find_node(after, RenderNodeKind::PixelOp, child_id);
    REQUIRE(after_pixel.has_value());
    REQUIRE(before.nodes[*before_pixel].cache_key != after.nodes[*after_pixel].cache_key);

    CompState masked_comp = make_comp();
    LayerState masked = make_layer("masked", LayerKind::Solid);
    MaskPath mask;
    MaskShapeKeyframe key;
    key.time = 0;
    key.vertices = {make_vertex(0.0, 0.0), make_vertex(10.0, 0.0)};
    mask.shape_keyframes = {key};
    masked.masks.push_back(mask);
    const EntityId masked_id = masked.id;
    masked_comp.layers = {masked};

    const RenderGraph mask_before = compile_render_graph(masked_comp, 0);
    const auto mask_before_node = find_node(mask_before, RenderNodeKind::MaskRaster, masked_id);
    REQUIRE(mask_before_node.has_value());

    masked_comp.layers[0].masks[0].shape_keyframes[0].vertices[1] = make_vertex(30.0, 0.0);
    const RenderGraph mask_after = compile_render_graph(masked_comp, 0);
    const auto mask_after_node = find_node(mask_after, RenderNodeKind::MaskRaster, masked_id);
    REQUIRE(mask_after_node.has_value());
    REQUIRE(
        mask_before.nodes[*mask_before_node].cache_key
        != mask_after.nodes[*mask_after_node].cache_key);
}

TEST_CASE("Layer quality affects cache keys only through mask rasterization", "[gpu][dag]") {
    CompState comp = make_comp();
    comp.layers = {make_layer("solid", LayerKind::Solid)};
    auto& layer = comp.layers.front();

    const auto unmasked_best = compile_render_graph(comp, 0);
    layer.quality = LayerQuality::Draft;
    const auto unmasked_draft = compile_render_graph(comp, 0);
    REQUIRE(unmasked_best.nodes.at(unmasked_best.root).cache_key
        == unmasked_draft.nodes.at(unmasked_draft.root).cache_key);

    MaskPath mask;
    mask.vertices = {make_vertex(0, 0), make_vertex(24, 0), make_vertex(24, 24)};
    layer.masks.push_back(mask);
    const auto draft = compile_render_graph(comp, 0);
    layer.quality = LayerQuality::Best;
    const auto best = compile_render_graph(comp, 0);
    const auto draft_mask = find_node(draft, RenderNodeKind::MaskRaster, layer.id);
    const auto best_mask = find_node(best, RenderNodeKind::MaskRaster, layer.id);

    REQUIRE(draft_mask.has_value());
    REQUIRE(best_mask.has_value());
    const auto& draft_node = draft.nodes[*draft_mask];
    const auto& best_node = best.nodes[*best_mask];
    REQUIRE(draft_node.mask_quality == LayerQuality::Draft);
    REQUIRE(best_node.mask_quality == LayerQuality::Best);
    REQUIRE(draft_node.cache_key != best_node.cache_key);
    REQUIRE(draft.nodes.at(draft_node.inputs.front()).cache_key
        == best.nodes.at(best_node.inputs.front()).cache_key);
    REQUIRE(draft.nodes.at(draft.root).cache_key != best.nodes.at(best.root).cache_key);
}

TEST_CASE("Opaque-layer culling is conservative", "[gpu][dag]") {
    ProjectState project;
    CompState comp = make_comp();
    project.comps.push_back(comp);

    Asset solid_asset;
    solid_asset.kind = AssetKind::Solid;
    solid_asset.color = glm::dvec4(1.0, 1.0, 1.0, 1.0);
    solid_asset.width = comp.width;
    solid_asset.height = comp.height;
    project.assets.push_back(solid_asset);

    LayerState top = make_layer("cover", LayerKind::Solid);
    top.source_id = solid_asset.id;
    LayerState bottom = make_layer("hidden", LayerKind::Solid);
    bottom.source_id = solid_asset.id;
    project.comps[0].layers = {top, bottom};

    project.comps[0].layers[0].opacity = make_animated_property("opacity", make_number(50.0));
    const RenderGraph translucent = compile_render_graph(
        project.comps[0],
        0,
        {},
        RenderContext{&project, nullptr});
    REQUIRE(translucent.stats.occluder_culls == 0);
    REQUIRE(nodes_of(translucent, RenderNodeKind::CompositeBlend).size() == 2);
}

TEST_CASE("Track matte modes change the composite key without duplicating the matte", "[gpu][dag]") {
    CompState comp = make_comp();
    LayerState matte = make_layer("matte", LayerKind::Solid);
    LayerState target = make_layer("target", LayerKind::Solid);
    target.mode = TrackMatteMode::Alpha;
    target.track_matte_layer_id = matte.id;
    const EntityId target_id = target.id;
    const EntityId matte_id = matte.id;
    comp.layers = {target, matte};

    const RenderGraph alpha = compile_render_graph(comp, 0);
    const auto alpha_composite = composite_for(alpha, target_id);
    REQUIRE(alpha_composite.has_value());

    comp.layers[0].mode = TrackMatteMode::Luma;
    const RenderGraph luma = compile_render_graph(comp, 0);
    const auto luma_composite = composite_for(luma, target_id);
    REQUIRE(luma_composite.has_value());
    REQUIRE(alpha.nodes[*alpha_composite].cache_key != luma.nodes[*luma_composite].cache_key);
    REQUIRE(
        alpha.nodes[alpha.nodes[*alpha_composite].inputs[2]].cache_key
        == luma.nodes[luma.nodes[*luma_composite].inputs[2]].cache_key);
    REQUIRE(nodes_of(alpha, RenderNodeKind::SolidColor).size() == nodes_of(luma, RenderNodeKind::SolidColor).size());
    REQUIRE(matte_id != target_id);
}

TEST_CASE("Time jitter offsets the footage source time", "[gpu][dag]") {
    CompState comp = make_comp();
    comp.frame_rate = RationalFps(24, 1);
    LayerState footage = make_layer("footage", LayerKind::Footage);
    add_effect(footage, "dag.time_jitter", 2.0);
    comp.layers = {footage};

    const RenderGraph graph = compile_render_graph(comp, 0);
    const auto source = find_node(graph, RenderNodeKind::MediaDecode, footage.id);
    REQUIRE(source.has_value());
    REQUIRE(graph.nodes[*source].source_time == ticks_from_frame(2, comp.frame_rate));
    REQUIRE(nodes_of(graph, RenderNodeKind::PluginIPC).empty());

    comp.layers.front().effects_enabled = false;
    const RenderGraph bypassed = compile_render_graph(comp, 0);
    const auto bypassed_source = find_node(bypassed, RenderNodeKind::MediaDecode, footage.id);
    REQUIRE(bypassed_source.has_value());
    REQUIRE(bypassed.nodes[*bypassed_source].source_time == 0);
}

TEST_CASE("Display transform can be disabled for intermediate comps", "[gpu][dag]") {
    CompState comp = make_comp();
    comp.layers = {make_layer("layer", LayerKind::Solid)};

    RenderConfig config;
    config.include_display_transform = false;
    const RenderGraph graph = compile_render_graph(comp, 0, config);
    REQUIRE(graph.nodes[graph.root].kind != RenderNodeKind::OCIODisplay);
    REQUIRE(nodes_of(graph, RenderNodeKind::OCIODisplay).empty());
}

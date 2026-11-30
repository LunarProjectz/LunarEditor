#include "session.hpp"

#include "lunar/core/evaluator.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <numbers>
#include <utility>

using namespace lunar;

namespace {

EntityId addSolidAsset(
    ProjectState& project,
    std::string name,
    std::int32_t width,
    std::int32_t height,
    glm::dvec4 color)
{
    Asset asset;
    asset.name = std::move(name);
    asset.kind = AssetKind::Solid;
    asset.width = width;
    asset.height = height;
    asset.color = color;
    const EntityId id = asset.id;
    project.assets.push_back(std::move(asset));
    return id;
}

MaskPath ellipseMask(
    std::string name,
    double cx,
    double cy,
    double rx,
    double ry,
    double angleDeg = 0.0,
    bool inverted = false,
    double feather = 1.0,
    double opacity = 100.0)
{
    constexpr double kappa = 0.5522847498307936;
    const double rad = angleDeg * (std::numbers::pi / 180.0);
    const double c = std::cos(rad);
    const double s = std::sin(rad);
    const auto rot = [c, s](double x, double y) {
        return glm::dvec2{x * c - y * s, x * s + y * c};
    };

    const glm::dvec2 center{cx, cy};
    MaskPath mask;
    mask.name = std::move(name);
    mask.inverted = inverted;
    mask.feather.base_value = feather;
    mask.opacity.base_value = opacity;
    mask.vertices = {
        {center + rot(0.0, -ry), rot(-kappa * rx, 0.0), rot(kappa * rx, 0.0), false},
        {center + rot(rx, 0.0), rot(0.0, -kappa * ry), rot(0.0, kappa * ry), false},
        {center + rot(0.0, ry), rot(kappa * rx, 0.0), rot(-kappa * rx, 0.0), false},
        {center + rot(-rx, 0.0), rot(0.0, kappa * ry), rot(0.0, -kappa * ry), false},
    };
    return mask;
}

MaskPath polyMask(
    std::string name,
    std::initializer_list<glm::dvec2> points,
    bool inverted = false,
    double feather = 0.6,
    double opacity = 100.0)
{
    MaskPath mask;
    mask.name = std::move(name);
    mask.inverted = inverted;
    mask.feather.base_value = feather;
    mask.opacity.base_value = opacity;
    mask.vertices.reserve(points.size());
    for (const auto& pt : points) {
        mask.vertices.push_back({pt, {0.0, 0.0}, {0.0, 0.0}, true});
    }
    return mask;
}

MaskPath rectMask(
    std::string name,
    double x,
    double y,
    double w,
    double h,
    bool inverted = false,
    double feather = 0.6,
    double opacity = 100.0)
{
    return polyMask(
        std::move(name),
        {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}},
        inverted,
        feather,
        opacity);
}

void appendTitleGlyphs(std::vector<MaskPath>& masks)
{
    // Subtle horizon rule and center register mark below the lunar disc.
    masks.push_back(rectMask("Horizon Rule", 192.0, 783.0, 1536.0, 2.5, false, 0.5, 28.0));
    masks.push_back(rectMask("Center Tick", 959.0, 764.0, 2.0, 42.0, false, 0.5, 36.0));

    // Geometric "PENUMBRA" wordmark built purely from additive + subtractive masks.
    constexpr double w = 52.0;
    constexpr double h = 76.0;
    constexpr double s = 10.0;
    constexpr double pitch = 78.0;
    constexpr double x0 = 960.0 - (7.0 * pitch + w) * 0.5;
    constexpr double ty = 838.0;

    const auto at = [](double lx, double dx, double dy) {
        return glm::dvec2{lx + dx, ty + dy};
    };

    // P
    {
        const double lx = x0 + 0.0 * pitch;
        masks.push_back(polyMask("Letter P", {
            at(lx, 0, 0), at(lx, w, 0), at(lx, w, 44),
            at(lx, s, 44), at(lx, s, h), at(lx, 0, h)
        }));
        masks.push_back(rectMask("Letter P Counter", lx + s, ty + s, w - 2.0 * s, 44.0 - 2.0 * s, true));
    }
    // E
    {
        const double lx = x0 + 1.0 * pitch;
        masks.push_back(polyMask("Letter E", {
            at(lx, 0, 0), at(lx, w, 0), at(lx, w, s), at(lx, s, s),
            at(lx, s, 33), at(lx, w - 8, 33), at(lx, w - 8, 43), at(lx, s, 43),
            at(lx, s, h - s), at(lx, w, h - s), at(lx, w, h), at(lx, 0, h)
        }));
    }
    // N
    {
        const double lx = x0 + 2.0 * pitch;
        masks.push_back(polyMask("Letter N", {
            at(lx, 0, h), at(lx, 0, 0), at(lx, s, 0), at(lx, w - s, h - 18),
            at(lx, w - s, 0), at(lx, w, 0), at(lx, w, h), at(lx, w - s, h),
            at(lx, s, 18), at(lx, s, h)
        }));
    }
    // U
    {
        const double lx = x0 + 3.0 * pitch;
        masks.push_back(polyMask("Letter U", {
            at(lx, 0, 0), at(lx, s, 0), at(lx, s, h - s), at(lx, w - s, h - s),
            at(lx, w - s, 0), at(lx, w, 0), at(lx, w, h), at(lx, 0, h)
        }));
    }
    // M
    {
        const double lx = x0 + 4.0 * pitch;
        masks.push_back(polyMask("Letter M", {
            at(lx, 0, h), at(lx, 0, 0), at(lx, s, 0), at(lx, w * 0.5, 34),
            at(lx, w - s, 0), at(lx, w, 0), at(lx, w, h), at(lx, w - s, h),
            at(lx, w - s, 18), at(lx, w * 0.5, 49), at(lx, s, 18), at(lx, s, h)
        }));
    }
    // B
    {
        const double lx = x0 + 5.0 * pitch;
        masks.push_back(polyMask("Letter B", {
            at(lx, 0, 0), at(lx, w - 4, 0), at(lx, w - 4, 33),
            at(lx, w, 38), at(lx, w, h), at(lx, 0, h)
        }));
        masks.push_back(rectMask("Letter B Upper", lx + s, ty + s, w - 2.0 * s - 4.0, 23.0, true));
        masks.push_back(rectMask("Letter B Lower", lx + s, ty + 43.0, w - 2.0 * s, h - 43.0 - s, true));
    }
    // R
    {
        const double lx = x0 + 6.0 * pitch;
        masks.push_back(polyMask("Letter R", {
            at(lx, 0, 0), at(lx, w, 0), at(lx, w, 42), at(lx, w - 16, 42),
            at(lx, w, h), at(lx, w - 12, h), at(lx, w - 28, 42),
            at(lx, s, 42), at(lx, s, h), at(lx, 0, h)
        }));
        masks.push_back(rectMask("Letter R Counter", lx + s, ty + s, w - 2.0 * s, 42.0 - 2.0 * s, true));
    }
    // A
    {
        const double lx = x0 + 7.0 * pitch;
        masks.push_back(polyMask("Letter A", {
            at(lx, w * 0.5 - 5, 0), at(lx, w * 0.5 + 5, 0),
            at(lx, w, h), at(lx, w - 11, h), at(lx, w - 17, 56),
            at(lx, 17, 56), at(lx, 11, h), at(lx, 0, h)
        }));
        masks.push_back(polyMask("Letter A Counter", {
            at(lx, w * 0.5, 16), at(lx, w - 20, 46), at(lx, 20, 46)
        }, true));
    }
}

ProjectState penumbra()
{
    ProjectState project;
    project.name = "Penumbra";

    CompState comp;
    comp.name = project.name;
    comp.duration = comp.work_area_end = 8 * kTicksPerSecond;
    comp.background_color = {0.0022, 0.0036, 0.0072, 1.0};

    // Real solid assets in linear ACEScg working space so every active layer renders natively.
    const EntityId titleAsset = addSolidAsset(project, "Title Ink", comp.width, comp.height, {0.74, 0.90, 0.89, 1.0});
    const EntityId rimAsset = addSolidAsset(project, "Corona Cyan", comp.width, comp.height, {0.40, 1.05, 0.94, 1.0});
    const EntityId discAsset = addSolidAsset(project, "Lunar Slate", comp.width, comp.height, {0.018, 0.046, 0.062, 1.0});
    const EntityId starAsset = addSolidAsset(project, "Starlight", comp.width, comp.height, {0.58, 0.82, 0.88, 1.0});
    const EntityId skyAsset = addSolidAsset(project, "Deep Sky", comp.width, comp.height, {0.012, 0.028, 0.044, 1.0});

    constexpr std::array names{"Title", "Eclipse Rim", "Lunar Disc", "Star Field", "Deep Sky"};
    const std::array sources{titleAsset, rimAsset, discAsset, starAsset, skyAsset};
    for (std::size_t i = 0; i < names.size(); ++i) {
        LayerState layer;
        layer.name = names[i];
        layer.kind = LayerKind::Solid;
        layer.source_id = sources[i];
        layer.effects_enabled = (i == 1 || i == 2);
        layer.out_point = comp.duration;
        comp.layers.push_back(std::move(layer));
    }

    auto& layers = comp.layers;

    // 0: Title — crisp geometric wordmark + horizon line, zero effects.
    auto& title = layers[0];
    title.in_point = ticks_from_frame(24, comp.frame_rate);
    title.opacity.keyframes = {
        {title.in_point, 0.0},
        {ticks_from_frame(52, comp.frame_rate), 100.0},
    };
    appendTitleGlyphs(title.masks);

    // 1: Eclipse Rim — subtractive crescent mask + HDR Deep Glow + animated rotation.
    auto& rim = layers[1];
    rim.in_point = ticks_from_frame(12, comp.frame_rate);
    rim.blend = BlendMode::Add;
    rim.motion_blur = true;
    rim.opacity.keyframes = {
        {rim.in_point, 0.0},
        {ticks_from_frame(68, comp.frame_rate), 100.0},
    };
    rim.transform.anchor_point.base_value = glm::dvec3{960.0, 448.0, 0.0};
    rim.transform.position.base_value = glm::dvec3{960.0, 448.0, 0.0};
    rim.transform.rotation_z.keyframes = {
        {0, -10.0},
        {comp.duration, 10.0},
    };
    rim.masks.push_back(ellipseMask("Rim Outer", 960.0, 448.0, 228.0, 228.0, 0.0, false, 5.0, 100.0));
    rim.masks.push_back(ellipseMask("Rim Cutout", 992.0, 474.0, 216.0, 216.0, 0.0, true, 9.0, 100.0));

    EffectInstance glow;
    glow.name = "Deep Glow";
    glow.match_name = "fx.deep_glow";
    glow.parameters = {
        make_animated_property("threshold", 0.18),
        make_animated_property("radius", 48.0),
        make_animated_property("intensity", 1.35),
        make_animated_property("tint", glm::dvec3{0.46, 0.96, 0.89}),
        make_animated_property("aspect", 1.0),
        make_animated_property("falloff", 1.15),
    };
    rim.effects.push_back(std::move(glow));

    // 2: Lunar Disc — tilted orbital ring (additive - subtractive) + lunar sphere + Bevel Alpha.
    auto& disc = layers[2];
    disc.transform.anchor_point.base_value = glm::dvec3{960.0, 448.0, 0.0};
    disc.transform.position.base_value = glm::dvec3{960.0, 448.0, 0.0};
    disc.transform.rotation_z.keyframes = {
        {0, -4.5},
        {comp.duration, 4.5},
    };
    disc.masks.push_back(ellipseMask("Orbit Ring Outer", 960.0, 448.0, 550.0, 108.0, -14.0, false, 1.5, 62.0));
    disc.masks.push_back(ellipseMask("Orbit Ring Inner", 960.0, 448.0, 541.0, 99.0, -14.0, true, 1.5, 100.0));
    disc.masks.push_back(ellipseMask("Disc Sphere", 960.0, 448.0, 218.0, 218.0, 0.0, false, 2.0, 100.0));

    EffectInstance bevel;
    bevel.name = "Bevel Alpha";
    bevel.match_name = "fx.bevel_alpha";
    bevel.parameters = {
        make_animated_property("depth", 14.0),
        make_animated_property("intensity", 44.0),
        make_animated_property("light_angle", 135.0),
        make_animated_property("light_color", glm::dvec3{0.52, 0.95, 0.89}),
    };
    disc.effects.push_back(std::move(bevel));

    // 3: Star Field — soft nebula haze + crisp stars with gentle cosmic parallax drift.
    auto& stars = layers[3];
    stars.shy = true;
    stars.blend = BlendMode::Screen;
    stars.transform.anchor_point.base_value = glm::dvec3{960.0, 540.0, 0.0};
    stars.transform.position.keyframes = {
        {0, glm::dvec3{946.0, 548.0, 0.0}},
        {comp.duration, glm::dvec3{974.0, 532.0, 0.0}},
    };
    stars.masks.push_back(ellipseMask("Nebula Haze", 960.0, 448.0, 680.0, 220.0, -14.0, false, 180.0, 16.0));
    constexpr std::array<std::array<double, 4>, 18> starCoords{{
        {176.0, 136.0, 3.2, 85.0}, {324.0, 248.0, 2.4, 62.0}, {468.0, 116.0, 4.6, 95.0},
        {612.0, 218.0, 2.6, 70.0}, {1326.0, 162.0, 4.2, 92.0}, {1484.0, 128.0, 2.8, 68.0},
        {1652.0, 256.0, 4.8, 96.0}, {1754.0, 164.0, 2.6, 72.0}, {244.0, 512.0, 3.8, 86.0},
        {386.0, 654.0, 2.6, 65.0}, {1546.0, 548.0, 3.6, 82.0}, {1692.0, 684.0, 3.0, 74.0},
        {284.0, 916.0, 3.4, 78.0}, {518.0, 964.0, 2.4, 58.0}, {1412.0, 948.0, 3.2, 74.0},
        {1628.0, 912.0, 4.0, 88.0}, {736.0, 134.0, 2.8, 76.0}, {1198.0, 124.0, 3.0, 80.0},
    }};
    for (std::size_t i = 0; i < starCoords.size(); ++i) {
        const auto& s = starCoords[i];
        stars.masks.push_back(ellipseMask(
            "Star " + std::to_string(i + 1),
            s[0], s[1], s[2], s[2], 0.0, false, 1.4, s[3]));
    }

    // 4: Deep Sky — atmospheric radial glow over midnight background.
    auto& sky = layers[4];
    sky.masks.push_back(ellipseMask("Atmosphere Glow", 960.0, 448.0, 720.0, 520.0, 0.0, false, 360.0, 100.0));

    // Secondary composition: Eclipse Rig — also 100% natively renderable.
    CompState rig;
    rig.name = "Eclipse Rig";
    rig.duration = rig.work_area_end = comp.duration;
    rig.background_color = {0.003, 0.005, 0.009, 1.0};
    {
        LayerState ring;
        ring.name = "Calibration Ring";
        ring.kind = LayerKind::Solid;
        ring.source_id = rimAsset;
        ring.blend = BlendMode::Add;
        ring.effects_enabled = false;
        ring.out_point = rig.duration;
        ring.transform.anchor_point.base_value = glm::dvec3{960.0, 540.0, 0.0};
        ring.transform.position.base_value = glm::dvec3{960.0, 540.0, 0.0};
        ring.transform.rotation_z.keyframes = {{0, 0.0}, {rig.duration, 18.0}};
        ring.masks.push_back(ellipseMask("Outer Ring", 960.0, 540.0, 310.0, 310.0, 0.0, false, 2.0, 85.0));
        ring.masks.push_back(ellipseMask("Inner Cutout", 960.0, 540.0, 296.0, 296.0, 0.0, true, 2.0, 100.0));
        rig.layers.push_back(std::move(ring));

        LayerState rigSky;
        rigSky.name = "Rig Sky";
        rigSky.kind = LayerKind::Solid;
        rigSky.source_id = skyAsset;
        rigSky.effects_enabled = false;
        rigSky.out_point = rig.duration;
        rigSky.masks.push_back(ellipseMask("Rig Glow", 960.0, 540.0, 620.0, 420.0, 0.0, false, 280.0, 100.0));
        rig.layers.push_back(std::move(rigSky));
    }

    project.comps = {std::move(comp), std::move(rig)};
    return project;
}

class ChangeComposition final : public ICommand {
public:
    ChangeComposition(CompState before, CompState after, std::optional<CompState> added,
                      std::optional<Asset> addedAsset = {})
        : before_(std::move(before)),
          after_(std::move(after)),
          added_(std::move(added)),
          addedAsset_(std::move(addedAsset))
    {}

    void apply(ProjectState& project) override
    {
        auto added = added_;
        if (added)
            project.comps.reserve(project.comps.size() + 1);
        replace(project, after_);
        if (added)
            project.comps.push_back(std::move(*added));
        if (addedAsset_)
            project.assets.push_back(*addedAsset_);
    }

    void revert(ProjectState& project) override
    {
        replace(project, before_);
        if (added_)
            std::erase_if(project.comps, [this](const CompState& comp) { return comp.id == added_->id; });
        if (addedAsset_)
            std::erase_if(project.assets, [this](const Asset& asset) { return asset.id == addedAsset_->id; });
    }

    bool try_merge(const ICommand&) noexcept override { return false; }

private:
    static void replace(ProjectState& project, CompState replacement)
    {
        auto comp = std::ranges::find(project.comps, replacement.id, &CompState::id);
        if (comp != project.comps.end())
            *comp = std::move(replacement);
    }

    CompState before_;
    CompState after_;
    std::optional<CompState> added_;
    std::optional<Asset> addedAsset_;
};

class AddComposition final : public ICommand {
public:
    explicit AddComposition(CompState comp) : comp_(std::move(comp)) {}
    void apply(ProjectState& project) override { project.comps.push_back(comp_); }
    void revert(ProjectState& project) override
    {
        std::erase_if(project.comps, [this](const CompState& c) { return c.id == comp_.id; });
    }
    bool try_merge(const ICommand&) noexcept override { return false; }

private:
    CompState comp_;
};

auto findLayer(CompState& comp, EntityId id)
{
    return std::ranges::find(comp.layers, id, &LayerState::id);
}

template <typename Layer, typename Visitor>
void visitProperties(Layer& layer, Visitor visit)
{
    auto& t = layer.transform;
    for (auto* prop : {&layer.opacity, &t.anchor_point, &t.position, &t.scale, &t.orientation,
                      &t.rotation_x, &t.rotation_y, &t.rotation_z})
        visit(*prop);
    for (auto& mask : layer.masks)
        for (auto* prop : {&mask.feather, &mask.expansion, &mask.opacity})
            visit(*prop);
    for (auto& effect : layer.effects)
        for (auto& prop : effect.parameters)
            visit(prop);
    for (auto& modifier : layer.modifiers)
        for (auto& prop : modifier.parameters)
            visit(prop);
}

LayerState cloneLayerFreshIds(const LayerState& source)
{
    LayerState copy = source;
    copy.id = next_entity_id();
    visitProperties(copy, [](AnimatedProperty& prop) { prop.id = next_entity_id(); });
    for (auto& mask : copy.masks)
        mask.id = next_entity_id();
    for (auto& effect : copy.effects)
        effect.id = next_entity_id();
    for (auto& modifier : copy.modifiers)
        modifier.id = next_entity_id();
    return copy;
}

} // namespace

StudioSession::StudioSession(QObject* parent) : QObject(parent), document_(penumbra())
{
    const auto& comp = document_.project().comps.front();
    (void)document_.set_active_comp(comp.id);
    publishProjectSnapshot();
    selectedLayer_ = comp.layers[1].id;
    selectedLayers_ = {selectedLayer_};
    selectedProperty_ = comp.layers[1].opacity.id;
    playhead_ = ticks_from_frame(68, comp.frame_rate);
    timer_.setInterval(8);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &StudioSession::advance);
}

StudioSession::ProjectSnapshotPtr StudioSession::projectSnapshot() const
{
    return std::atomic_load(&projectSnapshot_);
}

bool StudioSession::isLayerSelected(EntityId id) const
{
    return std::ranges::find(selectedLayers_, id) != selectedLayers_.end();
}

void StudioSession::publishProjectSnapshot()
{
    auto next = std::make_shared<const ProjectState>(document_.project());
    std::atomic_store(&projectSnapshot_, std::move(next));
}

void StudioSession::openComposition(EntityId id)
{
    if (id == document_.active_comp_id() || !document_.set_active_comp(id))
        return;
    if (playing())
        togglePlayback();
    playhead_ = 0;
    selectedLayer_ = {};
    selectedLayers_.clear();
    selectedProperty_ = {};
    publish();
    emit timeChanged();
    emit propertySelectionChanged();
}

void StudioSession::selectLayer(EntityId id)
{
    const bool samePrimary = (id == selectedLayer_);
    const bool sameMulti = (id == kInvalidEntityId ? selectedLayers_.empty()
                                                   : (selectedLayers_.size() == 1 && selectedLayers_.front() == id));
    if (samePrimary && sameMulti)
        return;
    selectedLayer_ = id;
    selectedLayers_.clear();
    if (id != kInvalidEntityId)
        selectedLayers_.push_back(id);
    selectedProperty_ = kInvalidEntityId;
    emit selectionChanged();
    emit propertySelectionChanged();
}

void StudioSession::selectLayers(std::vector<EntityId> ids, EntityId primary)
{
    std::vector<EntityId> clean;
    for (EntityId id : ids) {
        if (id != kInvalidEntityId && std::ranges::find(clean, id) == clean.end())
            clean.push_back(id);
    }
    if (primary == kInvalidEntityId && !clean.empty())
        primary = clean.back();
    if (selectedLayers_ == clean && selectedLayer_ == primary)
        return;
    selectedLayers_ = std::move(clean);
    selectedLayer_ = primary;
    emit selectionChanged();
}

void StudioSession::toggleLayerSelection(EntityId id)
{
    if (id == kInvalidEntityId)
        return;
    const auto it = std::ranges::find(selectedLayers_, id);
    if (it != selectedLayers_.end()) {
        selectedLayers_.erase(it);
        if (selectedLayer_ == id)
            selectedLayer_ = selectedLayers_.empty() ? kInvalidEntityId : selectedLayers_.back();
    } else {
        selectedLayers_.push_back(id);
        selectedLayer_ = id;
    }
    emit selectionChanged();
}

void StudioSession::selectProperty(EntityId layerId, EntityId propertyId)
{
    const bool layerChanged = (layerId != kInvalidEntityId && layerId != selectedLayer_);
    if (layerChanged) {
        selectedLayer_ = layerId;
        selectedLayers_ = {layerId};
    }
    const bool propChanged = (propertyId != selectedProperty_);
    selectedProperty_ = propertyId;
    if (layerChanged)
        emit selectionChanged();
    if (propChanged || layerChanged)
        emit propertySelectionChanged();
}

void StudioSession::seek(TimeTicks time)
{
    const auto comp = snapshot();
    if (!comp)
        return;
    const auto finalFrame = std::max<std::int64_t>(0, frame_from_ticks(comp->duration, comp->frame_rate) - 1);
    const auto frame = std::clamp<std::int64_t>(frame_from_ticks(time, comp->frame_rate), 0, finalFrame);
    seekExact(ticks_from_frame(frame, comp->frame_rate));
}

void StudioSession::seekExact(TimeTicks time)
{
    const auto comp = snapshot();
    if (!comp)
        return;
    const auto next = std::clamp(time, TimeTicks{0}, comp->duration);
    if (next == playhead_)
        return;
    playhead_ = next;
    if (playing()) {
        playbackOrigin_ = playhead_;
        clock_.restart();
    }
    emit timeChanged();
}

void StudioSession::stepFrames(std::int64_t deltaFrames)
{
    const auto comp = snapshot();
    if (!comp)
        return;
    const auto cur = frame_from_ticks(playhead_, comp->frame_rate);
    const auto maxFrame = std::max<std::int64_t>(0, frame_from_ticks(comp->duration, comp->frame_rate) - 1);
    const auto nextFrame = std::clamp<std::int64_t>(cur + deltaFrames, 0, maxFrame);
    seekExact(ticks_from_frame(nextFrame, comp->frame_rate));
}

void StudioSession::jumpToWorkAreaEdge(bool end)
{
    const auto comp = snapshot();
    if (!comp)
        return;
    if (!end) {
        seek(comp->work_area_start);
    } else {
        const auto last = std::max<std::int64_t>(0, frame_from_ticks(comp->work_area_end, comp->frame_rate) - 1);
        seekExact(ticks_from_frame(last, comp->frame_rate));
    }
}

void StudioSession::jumpToKeyframe(bool next)
{
    const auto comp = snapshot();
    if (!comp)
        return;
    std::vector<TimeTicks> times;
    const auto collect = [&](const LayerState& layer) {
        visitProperties(layer, [&](const AnimatedProperty& prop) {
            for (const auto& k : prop.keyframes)
                times.push_back(k.time);
        });
    };
    const auto sel = std::ranges::find(comp->layers, selectedLayer_, &LayerState::id);
    if (sel != comp->layers.end()) {
        collect(*sel);
    } else {
        for (const auto& layer : comp->layers)
            collect(layer);
    }
    std::ranges::sort(times);
    times.erase(std::unique(times.begin(), times.end()), times.end());
    if (times.empty())
        return;
    if (next) {
        const auto it = std::ranges::upper_bound(times, playhead_);
        if (it != times.end())
            seekExact(*it);
    } else {
        const auto it = std::ranges::lower_bound(times, playhead_);
        if (it != times.begin())
            seekExact(*std::prev(it));
    }
}

void StudioSession::toggleReveal(Reveal reveal)
{
    reveal_ = reveal == reveal_ ? Reveal::None : reveal;
    emit revealChanged();
}

void StudioSession::togglePlayback()
{
    if (playing()) {
        timer_.stop();
    } else {
        const auto comp = snapshot();
        if (!comp || comp->work_area_end <= comp->work_area_start)
            return;
        if (playhead_ < comp->work_area_start || playhead_ >= comp->work_area_end)
            seek(comp->work_area_start);
        playbackOrigin_ = playhead_;
        clock_.start();
        timer_.start();
    }
    emit playbackChanged();
}

void StudioSession::setLoopPlayback(bool loop)
{
    if (loopPlayback_ == loop)
        return;
    loopPlayback_ = loop;
    emit playbackChanged();
}

void StudioSession::setActiveTool(Tool tool)
{
    if (activeTool_ == tool)
        return;
    activeTool_ = tool;
    emit toolChanged();
}

void StudioSession::setSnapping(bool enabled)
{
    if (snapping_ == enabled)
        return;
    snapping_ = enabled;
    emit snappingChanged();
}

void StudioSession::advance()
{
    const auto comp = snapshot();
    const auto length = comp ? comp->work_area_end - comp->work_area_start : 0;
    if (!comp || length <= 0) {
        togglePlayback();
        return;
    }
    const auto elapsed = clock_.elapsed();
    const auto ticks = elapsed / 1000 * kTicksPerSecond + elapsed % 1000 * kTicksPerSecond / 1000;
    const auto offset = std::max<TimeTicks>(0, playbackOrigin_ - comp->work_area_start);
    if (!loopPlayback_ && offset + ticks >= length) {
        const auto last = std::max<std::int64_t>(0, frame_from_ticks(comp->work_area_end, comp->frame_rate) - 1);
        seekExact(ticks_from_frame(last, comp->frame_rate));
        togglePlayback();
        return;
    }
    const auto frame = frame_from_ticks(comp->work_area_start + (offset + ticks) % length, comp->frame_rate);
    auto next = ticks_from_frame(frame, comp->frame_rate);
    if (next >= comp->work_area_end)
        next = comp->work_area_start;
    if (next != playhead_) {
        playhead_ = next;
        emit timeChanged();
    }
}

void StudioSession::setWorkArea(bool start)
{
    auto comp = *snapshot();
    if (start) {
        comp.work_area_start = playhead_;
        if (comp.work_area_end <= playhead_)
            comp.work_area_end = comp.duration;
    } else {
        const auto frame = frame_from_ticks(playhead_, comp.frame_rate);
        comp.work_area_end = std::min(comp.duration, ticks_from_frame(frame + 1, comp.frame_rate));
        if (comp.work_area_start >= comp.work_area_end)
            comp.work_area_start = 0;
    }
    replaceComposition(std::move(comp));
}

void StudioSession::toggleLayerSwitch(int column)
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, selectedLayer_);
    if (layer == comp.layers.end() || layer->locked)
        return;
    switch (column) {
    case 0: layer->enabled = !layer->enabled; break;
    case 1: layer->shy = !layer->shy; break;
    case 2: layer->collapse_transformations = !layer->collapse_transformations; break;
    case 3:
        layer->quality = layer->quality == LayerQuality::Best ? LayerQuality::Draft : LayerQuality::Best;
        break;
    case 4: layer->effects_enabled = !layer->effects_enabled; break;
    case 5: layer->frame_blend = !layer->frame_blend; break;
    case 6: layer->motion_blur = !layer->motion_blur; break;
    case 8: layer->three_d = !layer->three_d; break;
    default: return;
    }
    replaceComposition(std::move(comp));
}

void StudioSession::toggleLayerSolo(EntityId id)
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, id);
    if (layer == comp.layers.end() || layer->locked)
        return;
    layer->solo = !layer->solo;
    replaceComposition(std::move(comp));
}

void StudioSession::toggleLayerLock(EntityId id)
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, id);
    if (layer == comp.layers.end())
        return;
    layer->locked = !layer->locked;
    replaceComposition(std::move(comp));
}

void StudioSession::easyEase()
{
    applyEaseToSelected(EaseKind::EasyEase);
}

void StudioSession::applyEaseToSelected(EaseKind kind)
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, selectedLayer_);
    if (layer == comp.layers.end() || layer->locked)
        return;
    visitProperties(*layer, [this, kind](AnimatedProperty& property) {
        auto key = std::ranges::find(property.keyframes, playhead_, &Keyframe::time);
        if (key == property.keyframes.end())
            return;
        switch (kind) {
        case EaseKind::EasyEase:
            key->in_interp = key->out_interp = InterpMode::Bezier;
            key->in_tangent = key->out_tangent = {};
            key->roving = false;
            break;
        case EaseKind::EasyEaseIn:
            key->in_interp = InterpMode::Bezier;
            key->in_tangent = {1.0 / 3.0, 0.0};
            key->roving = false;
            break;
        case EaseKind::EasyEaseOut:
            key->out_interp = InterpMode::Bezier;
            key->out_tangent = {1.0 / 3.0, 0.0};
            key->roving = false;
            break;
        case EaseKind::Linear:
            key->in_interp = key->out_interp = InterpMode::Linear;
            key->in_tangent = key->out_tangent = {};
            key->roving = false;
            break;
        case EaseKind::Hold:
            key->out_interp = InterpMode::Hold;
            key->roving = false;
            break;
        case EaseKind::AutoBezier:
            key->in_interp = key->out_interp = InterpMode::Bezier;
            key->in_tangent = {1.0 / 3.0, 0.0};
            key->out_tangent = {1.0 / 3.0, 0.0};
            key->roving = false;
            break;
        }
    });
    replaceComposition(std::move(comp));
}

void StudioSession::duplicateLayer()
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, selectedLayer_);
    if (layer == comp.layers.end())
        return;
    LayerState dup = cloneLayerFreshIds(*layer);
    dup.name = layer->name + " 2";
    const EntityId dupId = dup.id;
    comp.layers.insert(layer, std::move(dup));
    replaceComposition(std::move(comp));
    selectLayer(dupId);
}

void StudioSession::deleteSelectedLayers()
{
    auto comp = *snapshot();
    if (selectedLayers_.empty())
        return;
    std::erase_if(comp.layers, [this](const LayerState& layer) {
        return !layer.locked && isLayerSelected(layer.id);
    });
    replaceComposition(std::move(comp));
}

void StudioSession::reorderLayer(int fromRow, int toRow)
{
    auto comp = *snapshot();
    const int count = static_cast<int>(comp.layers.size());
    if (fromRow < 0 || fromRow >= count || toRow < 0 || toRow >= count || fromRow == toRow)
        return;
    LayerState moved = std::move(comp.layers[static_cast<std::size_t>(fromRow)]);
    comp.layers.erase(comp.layers.begin() + fromRow);
    comp.layers.insert(comp.layers.begin() + toRow, std::move(moved));
    replaceComposition(std::move(comp));
}

void StudioSession::addLayer(LayerKind kind)
{
    auto comp = *snapshot();
    LayerState layer;
    layer.kind = kind;
    layer.in_point = 0;
    layer.out_point = comp.duration;
    layer.transform.anchor_point.base_value = glm::dvec3{comp.width * 0.5, comp.height * 0.5, 0.0};
    layer.transform.position.base_value = glm::dvec3{comp.width * 0.5, comp.height * 0.5, 0.0};
    std::optional<Asset> newAsset;
    const auto count = comp.layers.size() + 1;
    switch (kind) {
    case LayerKind::Solid: {
        layer.name = "Solid " + std::to_string(count);
        Asset solid;
        solid.name = layer.name;
        solid.kind = AssetKind::Solid;
        solid.width = comp.width;
        solid.height = comp.height;
        solid.color = {0.16, 0.22, 0.30, 1.0};
        layer.source_id = solid.id;
        newAsset = std::move(solid);
        break;
    }
    case LayerKind::Adjustment:
        layer.name = "Adjustment Layer " + std::to_string(count);
        layer.effects_enabled = true;
        break;
    case LayerKind::Null:
        layer.name = "Null " + std::to_string(count);
        break;
    case LayerKind::Camera3D:
        layer.name = "Camera " + std::to_string(count);
        layer.three_d = true;
        break;
    case LayerKind::Shape:
        layer.name = "Shape Layer " + std::to_string(count);
        break;
    case LayerKind::Text:
        layer.name = "Text Layer " + std::to_string(count);
        break;
    default:
        layer.name = "Layer " + std::to_string(count);
        break;
    }
    const EntityId newId = layer.id;
    comp.layers.insert(comp.layers.begin(), std::move(layer));
    const auto previous = snapshot();
    execute(std::make_unique<ChangeComposition>(*previous, std::move(comp), std::nullopt, std::move(newAsset)));
    selectLayer(newId);
}

void StudioSession::createNewComposition()
{
    const auto active = snapshot();
    CompState comp;
    comp.name = "Comp " + std::to_string(document_.project().comps.size() + 1);
    comp.width = active ? active->width : 1920;
    comp.height = active ? active->height : 1080;
    comp.frame_rate = active ? active->frame_rate : RationalFps{24, 1};
    comp.duration = active ? active->duration : 8 * kTicksPerSecond;
    comp.work_area_end = comp.duration;
    comp.background_color = {0.0, 0.0, 0.0, 1.0};
    const EntityId id = comp.id;
    execute(std::make_unique<AddComposition>(std::move(comp)));
    openComposition(id);
}

void StudioSession::alignSelectedLayers(AlignOp op)
{
    auto comp = *snapshot();
    if (selectedLayers_.empty())
        return;
    bool changed = false;
    for (EntityId id : selectedLayers_) {
        auto it = findLayer(comp, id);
        if (it == comp.layers.end() || it->locked)
            continue;
        const auto cur = std::get<glm::dvec3>(evaluate_property_value_only(it->transform.position, playhead_));
        glm::dvec3 target = cur;
        switch (op) {
        case AlignOp::Left:    target.x = 0.0; break;
        case AlignOp::CenterH: target.x = comp.width * 0.5; break;
        case AlignOp::Right:   target.x = static_cast<double>(comp.width); break;
        case AlignOp::Top:     target.y = 0.0; break;
        case AlignOp::CenterV: target.y = comp.height * 0.5; break;
        case AlignOp::Bottom:  target.y = static_cast<double>(comp.height); break;
        }
        if (target == cur)
            continue;
        changed = true;
        auto& prop = it->transform.position;
        if (prop.keyframes.empty()) {
            prop.base_value = target;
        } else {
            auto key = std::ranges::lower_bound(prop.keyframes, playhead_, {}, &Keyframe::time);
            if (key != prop.keyframes.end() && key->time == playhead_)
                key->value = target;
            else
                prop.keyframes.insert(key, Keyframe{playhead_, target});
        }
    }
    if (changed)
        replaceComposition(std::move(comp));
}

void StudioSession::splitLayer()
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, selectedLayer_);
    if (layer == comp.layers.end() || layer->locked || playhead_ <= layer->in_point || playhead_ >= layer->out_point)
        return;

    LayerState later = cloneLayerFreshIds(*layer);
    later.in_point = playhead_;
    layer->out_point = playhead_;
    const auto laterId = later.id;
    comp.layers.insert(layer, std::move(later));
    replaceComposition(std::move(comp));
    selectLayer(laterId);
}

void StudioSession::precompose()
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, selectedLayer_);
    if (layer == comp.layers.end() || layer->locked || layer->kind == LayerKind::Adjustment
        || layer->three_d || layer->kind == LayerKind::Camera3D || layer->kind == LayerKind::Light3D)
        return;

    CompState child;
    child.name = layer->name + " Precomp";
    child.width = comp.width;
    child.height = comp.height;
    child.pixel_aspect_ratio = comp.pixel_aspect_ratio;
    child.frame_rate = comp.frame_rate;
    child.duration = child.work_area_end = comp.duration;
    child.background_color = glm::dvec4(0.0);

    // Keep the layer's external references and compositing in the parent.
    // The child carries its source and source-time mapping.
    LayerState source;
    source.name = layer->name;
    source.kind = layer->kind;
    source.source_id = layer->source_id;
    source.in_point = layer->in_point;
    source.out_point = layer->out_point;
    source.start_time = layer->start_time;
    source.time_stretch = layer->time_stretch;
    child.layers.push_back(std::move(source));

    layer->kind = LayerKind::Precomp;
    layer->source_id = child.id;
    layer->start_time = 0;
    layer->time_stretch = 1;
    replaceComposition(std::move(comp), std::move(child));
}

void StudioSession::replaceComposition(CompState comp, std::optional<CompState> added)
{
    const auto previous = snapshot();
    if (comp != *previous || added)
        execute(std::make_unique<ChangeComposition>(*previous, std::move(comp), std::move(added)));
}

void StudioSession::execute(std::unique_ptr<ICommand> command)
{
    document_.execute(std::move(command));
    publish();
}

void StudioSession::undo()
{
    if (document_.undo())
        publish();
}

void StudioSession::redo()
{
    if (document_.redo())
        publish();
}

void StudioSession::publish()
{
    auto comp = snapshot();
    if (!comp) {
        (void)document_.set_active_comp(document_.project().comps.front().id);
        comp = snapshot();
    }
    publishProjectSnapshot();
    std::erase_if(selectedLayers_, [&comp](EntityId id) {
        return std::ranges::find(comp->layers, id, &LayerState::id) == comp->layers.end();
    });
    if (std::ranges::find(comp->layers, selectedLayer_, &LayerState::id) == comp->layers.end()) {
        const EntityId fallback = !selectedLayers_.empty() ? selectedLayers_.back()
            : comp->layers.empty() ? kInvalidEntityId : comp->layers.front().id;
        selectLayer(fallback);
    } else if (selectedLayers_.empty() && selectedLayer_ != kInvalidEntityId) {
        selectedLayers_.push_back(selectedLayer_);
    }
    seek(playhead_);
    emit sceneChanged();
}

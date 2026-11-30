#include "session.hpp"

#include <algorithm>
#include <array>

using namespace lunar;

namespace {

ProjectState penumbra()
{
    ProjectState project;
    project.name = "Penumbra";
    CompState comp;
    comp.name = project.name;
    comp.duration = comp.work_area_end = 8 * kTicksPerSecond;

    CompState rig;
    rig.name = "Eclipse Rig";
    rig.duration = rig.work_area_end = comp.duration;

    constexpr std::array names{"Title", "Eclipse Rim", "Lunar Disc", "Star Field", "Deep Sky"};
    constexpr std::array kinds{LayerKind::Text, LayerKind::Shape, LayerKind::Shape, LayerKind::Shape, LayerKind::Solid};
    for (std::size_t i = 0; i < names.size(); ++i) {
        LayerState layer;
        layer.name = names[i];
        layer.kind = kinds[i];
        layer.effects_enabled = i == 1;
        layer.out_point = comp.duration;
        comp.layers.push_back(std::move(layer));
    }

    auto& layers = comp.layers;
    layers[0].in_point = ticks_from_frame(24, comp.frame_rate);
    auto& rim = layers[1];
    rim.in_point = ticks_from_frame(12, comp.frame_rate);
    rim.blend = BlendMode::Add;
    rim.motion_blur = true;
    rim.opacity.keyframes = {{rim.in_point, 0.0}, {ticks_from_frame(68, comp.frame_rate), 100.0}};
    EffectInstance glow;
    glow.name = "Deep Glow";
    glow.match_name = "fx.deep_glow";
    glow.parameters = {make_animated_property("radius", 48.0),
                       make_animated_property("intensity", 1.25),
                       make_animated_property("threshold", 0.64)};
    rim.effects.push_back(std::move(glow));
    MaskPath mask;
    mask.name = "Rim Mask";
    mask.vertices = {{{851.0, 399.0}}, {{960.0, 274.0}}, {{1069.0, 399.0}}};
    rim.masks.push_back(std::move(mask));
    layers[2].three_d = true;
    layers[3].shy = true;
    layers[3].blend = BlendMode::Screen;

    Asset sky;
    sky.name = "Deep Sky";
    sky.kind = AssetKind::Solid;
    sky.width = comp.width;
    sky.height = comp.height;
    sky.color = {0.035, 0.055, 0.082, 1.0};
    layers[4].source_id = sky.id;
    project.assets.push_back(std::move(sky));
    project.comps = {std::move(comp), std::move(rig)};
    return project;
}

class ChangeComposition final : public ICommand {
public:
    ChangeComposition(CompState before, CompState after, std::optional<CompState> added)
        : before_(std::move(before)), after_(std::move(after)), added_(std::move(added)) {}

    void apply(ProjectState& project) override
    {
        auto added = added_;
        if (added)
            project.comps.reserve(project.comps.size() + 1);
        replace(project, after_);
        if (added)
            project.comps.push_back(std::move(*added));
    }

    void revert(ProjectState& project) override
    {
        replace(project, before_);
        if (added_)
            std::erase_if(project.comps, [this](const CompState& comp) { return comp.id == added_->id; });
    }

    bool try_merge(const ICommand&) noexcept override { return false; }

private:
    static void replace(ProjectState& project, CompState replacement)
    {
        auto comp = std::ranges::find(project.comps, replacement.id, &CompState::id);
        *comp = std::move(replacement);
    }

    CompState before_;
    CompState after_;
    std::optional<CompState> added_;
};

auto findLayer(CompState& comp, EntityId id)
{
    return std::ranges::find(comp.layers, id, &LayerState::id);
}

template <typename Visitor>
void visitProperties(LayerState& layer, Visitor visit)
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

} // namespace

StudioSession::StudioSession(QObject* parent) : QObject(parent), document_(penumbra())
{
    const auto& comp = document_.project().comps.front();
    (void)document_.set_active_comp(comp.id);
    selectedLayer_ = comp.layers[1].id;
    playhead_ = ticks_from_frame(68, comp.frame_rate);
    timer_.setInterval(8);
    timer_.setTimerType(Qt::PreciseTimer);
    connect(&timer_, &QTimer::timeout, this, &StudioSession::advance);
}

void StudioSession::openComposition(EntityId id)
{
    if (id == document_.active_comp_id() || !document_.set_active_comp(id))
        return;
    if (playing())
        togglePlayback();
    playhead_ = 0;
    selectedLayer_ = {};
    publish();
    emit timeChanged();
}

void StudioSession::selectLayer(EntityId id)
{
    if (id == selectedLayer_)
        return;
    selectedLayer_ = id;
    emit selectionChanged();
}

void StudioSession::seek(TimeTicks time)
{
    const auto comp = snapshot();
    if (!comp)
        return;
    const auto finalFrame = std::max<std::int64_t>(0, frame_from_ticks(comp->duration, comp->frame_rate) - 1);
    const auto frame = std::clamp<std::int64_t>(frame_from_ticks(time, comp->frame_rate), 0, finalFrame);
    const auto next = ticks_from_frame(frame, comp->frame_rate);
    if (next == playhead_)
        return;
    playhead_ = next;
    if (playing()) {
        playbackOrigin_ = playhead_;
        clock_.restart();
    }
    emit timeChanged();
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
    case 4: layer->effects_enabled = !layer->effects_enabled; break;
    case 5: layer->frame_blend = !layer->frame_blend; break;
    case 6: layer->motion_blur = !layer->motion_blur; break;
    case 8: layer->three_d = !layer->three_d; break;
    default: return;
    }
    replaceComposition(std::move(comp));
}

void StudioSession::easyEase()
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, selectedLayer_);
    if (layer == comp.layers.end() || layer->locked)
        return;
    visitProperties(*layer, [this](AnimatedProperty& property) {
        auto key = std::ranges::find(property.keyframes, playhead_, &Keyframe::time);
        if (key != property.keyframes.end()) {
            key->in_interp = key->out_interp = InterpMode::Bezier;
            key->in_tangent = key->out_tangent = {};
            key->roving = false;
        }
    });
    replaceComposition(std::move(comp));
}

void StudioSession::splitLayer()
{
    auto comp = *snapshot();
    auto layer = findLayer(comp, selectedLayer_);
    if (layer == comp.layers.end() || layer->locked || playhead_ <= layer->in_point || playhead_ >= layer->out_point)
        return;

    LayerState later = *layer;
    later.id = next_entity_id();
    visitProperties(later, [](AnimatedProperty& prop) { prop.id = next_entity_id(); });
    for (auto& mask : later.masks)
        mask.id = next_entity_id();
    for (auto& effect : later.effects)
        effect.id = next_entity_id();
    for (auto& modifier : later.modifiers)
        modifier.id = next_entity_id();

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
    if (std::ranges::find(comp->layers, selectedLayer_, &LayerState::id) == comp->layers.end())
        selectLayer(comp->layers.empty() ? kInvalidEntityId : comp->layers.front().id);
    seek(playhead_);
    emit sceneChanged();
}

# LunarEditor — Core Data Model Specification (`libs/lunar_core`)

## 1. Time Representation
- `using TimeTicks = int64_t;`
- `constexpr TimeTicks kTicksPerSecond = 254'016'000;`
  - Exact integer division for 24, 25, 30, 48, 50, 60, 120, 240 fps, 44.1kHz, 48kHz, and NTSC (`fps * 1000 / 1001`).
- Provide helper functions: `ticks_from_frame(int64_t frame, RationalFps fps)`, `frame_from_ticks(TimeTicks t, RationalFps fps)`, `seconds_from_ticks(TimeTicks t)`.

## 2. Entity & Property Schema
- Every `Project`, `Asset`, `CompState`, `LayerState`, `MaskPath`, `EffectInstance`, `Modifier3D`, and `AnimatedProperty` owns a globally unique `EntityId = uint64_t` (monotonic or random 64-bit non-zero ID).
- `PropValue = std::variant<double, glm::dvec2, glm::dvec3, glm::dvec4, bool, std::string, CurveLUT>;`
- `AnimatedProperty`:
  - `EntityId id`
  - `std::string match_name` (canonical Lunar ID, e.g., `lunar.transform.position`)
  - `PropValue base_value`
  - `std::vector<Keyframe> keyframes` (invariant: strictly sorted ascending by `time`, unique per tick)
  - `std::string expression_js` + `bool expression_enabled`

## 3. Keyframe & Bezier Evaluator (1:1 AE Graph Editor Math)
- `InterpMode`: `Linear`, `Bezier`, `Hold`.
- Each `Keyframe` stores:
  - `TimeTicks time`, `PropValue value`
  - `in_interp`, `out_interp`
  - `in_tangent = { influence (0.01..1.0), speed }` (AE Speed Graph representation)
  - `out_tangent = { influence (0.01..1.0), speed }`
  - `spatial_in`, `spatial_out` (`glm::dvec3` for 2D/3D motion paths)
- Implement an exact cubic Bezier time-to-progress solver (Newton-Raphson with bisection fallback, tolerance `1e-7`) supporting:
  - **Value Graph evaluation** (direct Y-value control handles)
  - **Speed Graph evaluation** (converting AE influence % + speed/sec into cubic control points so imported `.aep` speed ramps match AE motion curves to sub-pixel precision).
- Provide `evaluate_property(const AnimatedProperty& prop, TimeTicks t, const ExprEvalContext* expr_ctx)`.

## 4. Layer Hierarchy & Transform Math
- `LayerKind`: `Footage, Solid, Adjustment, Null, Text, Shape, Precomp, Camera3D, Light3D, Mesh3D, ParticleSystem3D`.
- `BlendMode`: `Normal, Add, Multiply, Screen, Overlay, SoftLight, HardLight, Difference, Exclusion, ColorDodge, LinearDodge, Darken, Lighten, SilhouetteAlpha, StencilAlpha`.
- Transform evaluation computes full `glm::dmat4` world matrices following AE's exact composition order:
  `WorldMatrix = ParentWorld * Translate(Position) * OrientationQuat * RotZ * RotY * RotX * Scale * Translate(-AnchorPoint)`.
- Support Track Mattes (`Alpha`, `AlphaInverted`, `Luma`, `LumaInverted`) referencing any arbitrary `track_matte_layer_id` (modern AE behavior).

## 5. Immutable Snapshots & Command Stack
- `CommandStack`: All mutations implement `struct ICommand { virtual void apply(ProjectState&) = 0; virtual void revert(ProjectState&) = 0; virtual bool try_merge(const ICommand& next) = 0; };`
  - `try_merge` coalesces continuous slider/keyframe drags within 300ms into a single undo entry.
- After every command commit, `ProjectDocument` atomically swaps a `std::shared_ptr<const CompState>` snapshot for lock-free reads by `lunar_gpu` and `lunar_media`.

## 6. Project Serialization (`.lunarproj`)
- Human-readable JSON (`.lunarproj`) with schema versioning (`"schema_version": 1`).
- Roundtrip invariant: `deserialize(serialize(project)) == project` (verified in Catch2 unit tests).

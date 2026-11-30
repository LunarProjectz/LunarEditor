# LunarEditor — M4.1 Fused Pixel Ops

M4.1 implements the eight fused, single-pass pixel operators and their
`.meta.json` descriptors. Multi-pass effects (glow, blur, displacement, etc.)
remain M4.2/M4.3.

## Shader

`shaders/fx/fused_pixel_ops.wgsl` implements:

| Kind | Value | Op |
|---|---:|---|
| `BrightnessContrast` | 1 | brightness/contrast |
| `Curves` | 2 | four 256-entry channel LUTs |
| `HueSaturation` | 3 | master hue/sat/light, colorize, six hue ranges |
| `ChangeColor` | 4 | HLS key with tolerance/softness |
| `Fill` | 5 | RGB replace preserving alpha |
| `Invert` | 6 | per-channel inversion + blend |
| `TriTone` | 7 | shadows/midtones/highlights ramp |
| `MotionTile` | 8 | UV tiling with clamp/wrap/mirror edges |

The pass uses the standardized effect contract:

- Group 0: `@binding(0)` input texture, `@binding(1)` sampler.
- Group 1: `@binding(0)` uniform `FusedUniforms`.

`FusedUniforms` contains up to eight op descriptors, a fixed 32-slot parameter
block per op, and eight 256-entry RGBA curve tables. The executor packs all
stages of one DAG `PixelOp` node into a single draw.

Layer transforms are applied as an inverse UV projection before sampling.
`MotionTile` stages are applied in authored order before sampling; color stages
run after sampling. This keeps the per-pixel color chain order-sensitive while
allowing tile/transform UV work to happen once.

## `.meta.json` descriptors

Each descriptor lives beside the shader:

```
shaders/fx/brightness_contrast.meta.json
shaders/fx/curves.meta.json
shaders/fx/hue_sat.meta.json
shaders/fx/change_color.meta.json
shaders/fx/fill.meta.json
shaders/fx/invert.meta.json
shaders/fx/tritone.meta.json
shaders/fx/motion_tile.meta.json
```

Schema:

```json
{
  "schema_version": 1,
  "id": "fx.fused.fill",
  "display_name": "Fill",
  "shader": "shaders/fx/fused_pixel_ops.wgsl",
  "parameters": [
    {"name": "color", "label": "Color", "type": "color", "default": [1.0, 0.0, 0.0]},
    {"name": "opacity", "label": "Opacity", "type": "float", "default": 100.0, "min": 0.0, "max": 100.0, "step": 0.1}
  ]
}
```

Types are `float`, `bool`, `color`, `curve`, and `enum` (with `options`). The
**parameter order is the runtime packing contract**: the executor reads the
evaluated `EffectInstance.parameters` in that order. M5.4 uses the same
descriptors to generate Effect Controls. `fx_metadata_test.cpp` pins the file
set, ids, parameter counts, and required fields.

### Parameter order

- Brightness/Contrast: brightness, contrast, use_legacy.
- Curves: red_curve, green_curve, blue_curve, alpha_curve (`CurveLUT` values).
- Hue/Saturation: master_hue, master_saturation, master_lightness, colorize,
  colorize_hue, colorize_saturation, colorize_lightness, then
  reds/yellows/greens/cyans/blues/magentas each as hue/saturation/lightness.
- Change Color: target_color, hue, lightness, saturation, tolerance, softness.
- Fill: color, opacity.
- Invert: invert_red, invert_green, invert_blue, blend.
- TriTone: shadows, midtones, highlights, blend.
- Motion Tile: tile_width, tile_height, center_x, center_y, phase, edge_mode
  (0=clamp, 1=wrap, 2=mirror).

## Clean-room boundaries

- The parameter order and UI labels are LunarEditor contracts. AE's exact
  parameter ordering/names remain unverified because the Hopper REA path is
  blocked by macOS Apple Events authorization.
- Brightness/contrast, HSL range weighting, Change Color tolerance, TriTone
  luma mapping, and Motion Tile edge math are documented clean-room policies,
  not verified AE bit-exact behavior.
- Curves use four `CurveLUT` values. Import mapping from AE curve data is future
  work; identity LUTs are used when no curve parameters are present.
- Motion Tile is treated as a UV stage even if an authored chain places it after
  a color op; this is a deliberate fusion policy.
- Multi-pass ComputeFX nodes are still rejected by `RenderExecutor`.

## Verification

- `unit/gpu/Fused pixel ops match their parameter contracts` covers the eight
  operators, all TriTone bands, curves, hue rotation, and Change Color.
- `unit/gpu/Multiple fused ops keep independent parameter blocks` protects the
  uniform packing between adjacent ops.
- `unit/gpu/Motion Tile wraps the sampled layer` covers tiled UV sampling.
- `lunar_cli --run-golden-tests` includes a fused-invert scene with a 45 dB
  golden fixture.

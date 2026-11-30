# LunarEditor — M3.3 Core Shader Pipeline

This document describes the WGSL passes and the headless executor introduced for
M3.3. It covers only the shaders required by that task: transform, mask, blend,
track matte, and display transform. Fused color-effect shaders are M4.1 work.

## Shader files

| File | Purpose | Bindings |
|---|---|---|
| `shaders/solid_color.wgsl` | premultiplied constant color | 0 uniform |
| `shaders/transform.wgsl` | 2D affine + 3D projective UV transform | 0 uniform, 1 sampler, 2 source |
| `shaders/mask_raster.wgsl` | cubic Bezier coverage, feather, expansion, inversion | 0 uniform, 1 masks, 2 segments, 3 sampler, 4 source |
| `shaders/blend.wgsl` | 15 blend modes + track matte | 0 uniform, 1 sampler, 2 backdrop, 3 layer, 4 matte |
| `shaders/ocio_display.wgsl` | ACEScg → linear Rec.709 → sRGB OETF | 0 uniform, 1 sampler, 2 source |

All files contain `vs_main` (fullscreen triangle, no vertex buffer) and
`fs_main`. Shader modules are loaded with `ShaderModule`, so Debug hot reload is
available through `RenderExecutor::reload_shaders()`.

## Color and alpha convention

- Internal targets are linear scene-referred `RGBA16Float` (Half) or
  `RGBA32Float` (Full).
- Compositing, masks, mattes, and blend math use **premultiplied alpha**.
- `SolidColor` premultiplies its authored color.
- `OCIODisplay` unpremultiplies, transforms, encodes, and returns straight
  alpha. Display output is SDR-clamped; an HDR display path is future work.

## Transform

The DAG stores a pixel-space 4×4 world matrix. The executor converts it to
normalized comp coordinates with `S * M * S⁻¹`, uploads the inverse, and the
fragment shader maps `vec4(uv, 0, 1)`. A projective divide (`xy / w`) supports
3D perspective. Samples outside `[0, 1]` return transparent black. Sampling is
nearest-neighbour until the `Float32Filterable` feature is requested.

## Mask rasterizer

Each `MaskRaster` node uploads:

- 64-byte `GpuMask` headers (segment range, flags, feather, expansion, opacity,
  inflated bounding box).
- 32-byte cubic segments (`P0`, `P1`, `P2`, `P3`) in comp pixel coordinates.
  Segment `i` is `(P_i, P_i + out_i, P_{i+1} + in_{i+1}, P_{i+1})`; the final
  segment closes the path.

The fragment shader evaluates each cubic at 16 steps, computes nonzero winding
and the minimum distance to the flattened edges, then applies:

```
signed = inside ? -distance : distance      // positive outside
adjusted = signed - expansion
width = 2 * max(feather, 0.5)
coverage = clamp(0.5 - adjusted / width, 0, 1)
if inverted: coverage = 1 - coverage
coverage *= opacity
```

Per-mask fold (core has only an `inverted` flag): the first mask sets coverage;
later non-inverted masks union with `A + (1-A)*m`; later inverted masks subtract
with `A*m`. Mask modes (Intersect/Lighten/Darken) are future work.

## Blend modes

The blend shader implements:

Normal, Add, Multiply, Screen, Overlay, SoftLight, HardLight, Difference,
Exclusion, ColorDodge, LinearDodge, Darken, Lighten, SilhouetteAlpha, and
StencilAlpha.

Separable modes use the W3C extended source-over form over straight color:

```
Cs' = (1 - Ab) * Cs + Ab * B(Cb, Cs)
Ao  = As + Ab * (1 - As)
Co  = As * Cs' + Ab * (1 - As) * Cb
```

Normal evaluates source-over directly in premultiplied form. For separable
modes, only the overlap term evaluates the straight-color blend function.
Multiply, Screen, Overlay, HardLight, Difference, Exclusion, LinearDodge,
Darken, and Lighten extend their formulas to signed, overrange scene values.
SoftLight and ColorDodge use unit-range inputs for their overlap formulas.
Uncovered contributions retain their scene values in every separable mode.

`Add` is a distinct premultiplied plus-lighter emission mode; `LinearDodge` is
the separable `Cb + Cs` blend. `SilhouetteAlpha` and `StencilAlpha` have
documented LunarEditor semantics, not verified AE fidelity:

- SilhouetteAlpha: hard-threshold the source alpha and source-over the source.
- StencilAlpha: the source contributes no color; it gates backdrop coverage.

## Track mattes

Alpha, inverted alpha, Rec.709 luma, and inverted luma are supported. Luma uses
premultiplied RGB, so transparent matte pixels do not create black halos. Matte
opacity is blended as `(1 - mo) + mo * q`, then multiplied by the layer opacity
in the blend pass.

## Display transform

A fixed, colorimetric transform is used for M3.3:

1. ACEScg (AP1) → XYZ.
2. Bradford chromatic adaptation from ACES white to D65.
3. XYZ → linear Rec.709.
4. sRGB OETF, final clamp to `[0,1]` for SDR.

The baked matrix is neutral-preserving (rows sum to one). This is **not** a full
OpenColorIO ACES output transform: it has no ODT tone mapping, look, or gamut
compression. `OCIODisplay` keeps its node identity and `color_pipeline_key` so
an OCIO-backed implementation can replace the fixed path without changing the
DAG.

## Executor scope

`RenderExecutor` executes `SolidColor`, `MaskRaster`, `PixelOp` (Transform
only), `CompositeBlend`, and `OCIODisplay` nodes. It rejects deferred nodes
(media, text, shape, precomp, 3D, ML, plugin) and M4.1 color-op stages instead
of fabricating pixels. It creates render targets from `TexturePool`, uses
fullscreen passes, copies the root texture to a readback buffer, and returns
float RGBA pixels. CPU readback is confined to tests/CLI per `AGENT.md`.

## Golden gate

`tests/golden` renders analytic scenes and compares RGBA8 output against
`LUNARGF1` fixtures with PSNR ≥ 45 dB. Current fixtures cover the ACEScg display
transform and a linear solid background. `generate_fixtures.py` documents the
format. M3.4 extends this harness with `lunar_cli --render-frame` and PNG/EXR
output.

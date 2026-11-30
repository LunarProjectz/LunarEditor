# LunarEditor — Render Graph Implementation Notes (M3.2)

This document describes the logical DAG emitted by
`lunar::gpu::compile_render_graph` in `libs/lunar_gpu`. It is the contract M3.3
uses to build WGSL passes. It does not describe GPU resource creation; no Dawn
textures, bind groups, or pipelines are created by the compiler.

## API

```cpp
RenderGraph compile_render_graph(
    const CompState& comp,
    TimeTicks time,
    RenderConfig config = {},
    RenderContext context = {});
```

- `RenderConfig::width/height` of zero select the comp dimensions.
- `Precision::Half` maps to `RGBA16Float`; `Precision::Full` maps to
  `RGBA32Float`.
- `RenderContext::project` resolves solid colors and precomp targets.
- `RenderContext::expressions` is the M6 QuickJS hook; null evaluates keyframes
  and base values only.

The returned graph is dense and topologically ordered. `root` is the terminal
node. Node inputs always point to earlier indices or are `kInvalidNode` for an
absent optional slot.

## Node kinds and input slots

| Kind | Inputs | Payload |
|---|---|---|
| `MediaDecode` | none | `source_id`, `source_time`; deferred to M5 |
| `SolidColor` | none | `color` |
| `TextRaster` | none | `layer_id`; deferred to text milestone |
| `ShapeVector` | none | `layer_id`; deferred to shape milestone |
| `Precomp` | none | `source_comp_index`, `source_time`; deferred boundary |
| `MaskRaster` | `[0]` source | evaluated mask paths |
| `PixelOp` | `[0]` source | ordered fused `PixelOp` stages |
| `ComputeFX` | `[0]` source | effect id + evaluated parameters |
| `TemporalML` | `[0]` source | deferred effect payload |
| `Scene3DPBR` | none | contiguous `layer_indices`; deferred to M7 |
| `PluginIPC` | `[0]` source | deferred plugin payload |
| `CompositeBlend` | `[0]` backdrop, `[1]` layer image, `[2]` matte or `kInvalidNode` | blend, opacity, matte mode, matte opacity |
| `OCIODisplay` | `[0]` linear image | `color_pipeline_key` |

The background is a `SolidColor` node using `CompState::background_color`.
Layers are composited bottom-to-top even though `CompState::layers` is top-first.

## Status semantics

- `Ready`: the node payload is structurally complete for a later executor.
- `Deferred`: a future milestone owns the missing content or shader (media
  decode, text/shape raster, precomps, 3D, ML, plugin IPC).
- `Invalid`: compilation found a recoverable error (for example, a missing
  precomp target). The issue is recorded in `RenderGraph::issues`.

`Deferred` and `Invalid` nodes are never silently replaced with fabricated
pixels. An executor must refuse to render a graph containing them.

## Cache keys

Every node key is a streaming xxHash64 of:

1. `"lunar.render_graph"` and the graph schema version.
2. Node kind and status.
3. Render extent, composition coordinate extent, precision, and color pipeline key.
4. Input cache keys in slot order (`kInvalidNode` contributes zero).
5. Kind-specific payload:
   - solid color, opacity/blend/matte, effect parameters, mask geometry,
     transform matrices, or 3D layer indices.

Scalars are quantized to a 1e-6 grid; NaN and infinities have distinct markers.
EntityIds are excluded except for `MediaDecode`, where the source id stands in
for a content hash until the M5 decoder provides one. Debug names and layer
names never affect keys.

The executor retains completed node outputs in a content-keyed LRU. A hit
prunes that node's dependencies from the next submission. Cached leases count
toward the texture pool budget, and the executor reserves at most one quarter
of that budget for retained outputs. It evicts older outputs under allocation
pressure. A successful WGSL reload invalidates both the output cache and all
graphics and compute pipelines.

## Culling

- Layers outside `[in_point, out_point)` and disabled layers are pruned.
- Normal layers with evaluated opacity zero are pruned.
- `Null`, `Camera3D`, `Light3D`, `Mesh3D`, and `ParticleSystem3D` produce no
  standalone 2D image; 3D participants are batched into `Scene3DPBR`.
- A top-first opaque full-frame solid with identity transform, no masks,
  effects, matte, motion blur/frame blend, or 3D flag prunes everything below.
  The check is conservative and requires a resolvable comp-sized opaque solid
  asset.
- Matte sources are built on demand even when disabled or below an occluder.
- Mask expansion is signed. A masked adjustment composites over the existing
  backdrop at full opacity, preserving pixels outside the mask.
- The layer FX switch bypasses source-time jitter along with pixel effects.

## Pixel-op fusion

Adjacent fusable effects collapse into one `PixelOp` node in authored order.
The fusable set is brightness/contrast, curves, hue/saturation, change color,
fill, invert, tritone, and motion tile. `ComputeFX`, `TemporalML`,
`Scene3DPBR`, `PluginIPC`, masks, composites, and display transforms break the
chain. At most eight stages are fused per node; longer chains split and update
`CompileStats::fusion_splits`. Layer transforms are appended as a final
`PixelOpKind::Transform` stage only when the world matrix is not identity.

## Current deferrals

- Media decode, text/shape rasterization, and precomp flattening are explicit
  deferred nodes rather than fabricated content.
- 3D layers are grouped structurally but no depth buffer, PBR shading, or
  modifier evaluation is performed.
- Temporal ML, plugin IPC, motion blur, frame blend, and
  auto-orient/collapse-transformations are recorded as deferrals or warnings.
- No GPU readback or golden-frame comparison happens here; M3.4 owns the PSNR
  harness.

## Native viewport presentation

Studio supplies a native view and immutable scene inputs. macOS attaches a
`CAMetalLayer` on the UI thread. Its logical size and device pixel ratio produce
the physical Dawn surface extent, and Dawn owns the layer's drawable size.
The Windows adapter supplies an `HWND` to Dawn's D3D12 surface backend.

The render thread acquires a BGRA8 or RGBA8 drawable and encodes the same
linear-float graph used by the CLI. The final display transform runs once.
The viewport shader samples that display texture directly into the drawable
and applies pan, zoom, channel visibility, and the checkerboard on the GPU.
This path does not allocate a readback buffer or map GPU memory. Resize and
transient surface loss are handled before acquiring the next frame. Reduced
preview resolutions retain the authored mask and transform coordinate space.

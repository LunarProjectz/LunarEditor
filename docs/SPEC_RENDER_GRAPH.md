# LunarEditor — GPU Render Graph & 3D Engine Specification (`libs/lunar_gpu`, `libs/lunar_3d`)

## 1. Graphics Backend (`dawn::webgpu_dawn`)
- Initialize Dawn with native backends: **Metal** (macOS), **DirectX 12** (Windows), **Vulkan** (Linux).
- Surface format: `BGRA8Unorm` (or `RGBA16Float` HDR swapchain where supported).
- Internal render target pool:
  - Interactive playback: `WGPUTextureFormat_RGBA16Float` (linear scene-referred).
  - Final / Studio EXR export: `WGPUTextureFormat_RGBA32Float` (linear scene-referred).
- Hot-reload WGSL shaders from `shaders/` on file change in Debug builds without restarting the app.

## 2. DAG Compiler Architecture
For a requested `(CompState snapshot, TimeTicks t, RenderConfig cfg)`:
1. **Evaluate Scene:** Resolve all animated properties, parent matrices, masks, active layers (`in_point <= t < out_point`), and QuickJS expressions.
2. **Build Logical DAG:** Convert the layer stack (bottom-to-top) into typed `RenderNode`s:
   - `MediaDecodeNode` (HW zero-copy texture import)
   - `SolidColorNode` / `TextRasterNode` / `ShapeVectorNode`
   - `MaskRasterNode` (GPU bezier polygon/SDF rasterizer with feather + expansion)
   - `PixelOpNode` (stateless per-pixel color/UV op — eligible for fusion)
   - `ComputeFXNode` (multi-pass bloom, blur, raymarch, displacement)
   - `TemporalMLNode` (reads precomputed ONNX optical flow or AI roto matte from L2 cache)
   - `Scene3DPBRNode` (unified 3D scene pass)
   - `PluginIPCNode` (dispatches shared GPU texture to `lunar_plugin_worker`)
   - `CompositeBlendNode` (blends layer + track matte + opacity over accumulator)
   - `OCIODisplayNode` (OpenColorIO LUT/shader transform to Display sRGB/Rec.709/P3)
3. **DAG Optimization Passes:**
   - **Dead-Node Culling:** Prune disabled layers, zero-opacity layers, or branches occluded by opaque full-frame Normal layers.
   - **Shader Fusion:** Merge adjacent `PixelOpNode` chains (e.g., `MotionTile` -> `Curves` -> `HueSat` -> `BrightnessContrast` -> `TriTone` -> `Fill` -> `Invert`) into a single compiled/uber WGSL pass to eliminate intermediate texture writes.
   - **Unified 3D Batching:** Group contiguous `is_3d == true` layers, `Mesh3D`, `ParticleSystem3D`, and `Light3D` into a single `Scene3DPBRNode` sharing one depth buffer, shadow atlas, and HDRI IBL environment.

## 3. Content-Addressed Caching (`xxHash64`)
- Every DAG node computes `uint64_t cache_key = xxhash64(node_kind, quantized_params, input_keys[], resolution, precision)`.
- **L1 VRAM `TexturePool`:** LRU cache capped at 60% of available VRAM (configurable). Cache hits bypass GPU dispatch completely.
- **L2 NVMe Disk Cache:** Stores heavy async artifacts (16-bit RG optical flow fields, SAM 2 alpha mattes, baked EXR precomp frames) in `<cache_dir>/<hash_prefix>/<cache_key>.lcache`.
- **Two-Queue Scheduling:**
  - **Queue 0 (Scrub/Playback):** Highest priority; immediately cancels obsolete frames on playhead jump.
  - **Queue 1 (Background/ML):** Pre-renders frames around playhead and runs ONNX workers asynchronously.

## 4. Unified 3D PBR & Blender-ish Modifier Pipeline (`libs/lunar_3d`)
- **Geometry Import:** `cgltf` (`.glb`/`.gltf`) in v1; OpenUSD (`.usd`/`.usdz`) when `LUNAR_ENABLE_USD=ON`.
- **PBR Shading:** Cook-Torrance metallic/roughness BRDF, normal maps, emissive maps, HDRI environment IBL (diffuse irradiance + specular prefiltered mipmap), cascaded/PCF soft shadows, SSAO, and physical camera Depth of Field (focal length, f-stop).
- **Non-Destructive GPU Compute Modifier Stack:** Applied to meshes, extruded text, and shape layers before rendering:
  - `Extrude & Bevel` (2D vector paths -> 3D beveled meshes)
  - `Deformers`: `Bend`, `Twist`, `Taper`, `3D Noise Displace` (matching Element 3D & Blender Simple Deform)
  - `Replicator / Array Instancer`: GPU instanced drawing across `Point`, `3D Grid`, `Plane`, `Sphere`, `Ring`, `Layer`, and `3D Object` distributions with `Scatter`, `Multi-Object` per-part offset, and `Aux Channel` per-node transforms.
  - `GPU Particle System`: Compute-shader emitter/integrator with curl noise, turbulence, gravity, and soft billboards/mesh instancing.

## 5. Golden Frame Regression Harness (`tests/golden`)
- `lunar_cli --render-frame <scene.lunarproj> --frame <N> --out <out.png>` runs Dawn headlessly.
- Golden test runner compares rendered pixels against stored golden PNG/EXRs and fails if `PSNR < 45.0 dB` or dimensions mismatch.

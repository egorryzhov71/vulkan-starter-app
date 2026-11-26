# Vulkan Starter App

Lab 3, variant 6, grade 3: texture mapping based on the previous laboratory's
square pyramid, movable camera, and directional Blinn-Phong lighting. The scene
contains three pyramids with independent transforms. They share one albedo
texture, one dynamic uniform buffer, and one descriptor set.

## Base assignment

| Requirement | Implementation |
| --- | --- |
| Load one texture from the filesystem | `std::ifstream` reads `assets/pyramid_albedo.png`; `stbi_load_from_memory` decodes it into RGBA pixels. |
| Add texture coordinates to vertices | Each side uses a triangular UV chart; the two base triangles share a continuous square chart. |
| Use the texture as albedo | The fragment shader samples the image for the base color used by Blinn-Phong lighting. |
| Store vertex and index data in GPU memory | Temporary staging buffers upload geometry into buffers requiring `VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT`. |
| Use one dynamic uniform buffer | Three model records share one allocation; each record's stride respects `minUniformBufferOffsetAlignment`. |
| Share one descriptor set | Binding 0 is a dynamic uniform buffer; binding 1 is a combined image sampler. Each draw binds the set with its model's dynamic offset. |
| Use uniform buffers instead of push constants | Model transforms, camera, lighting, and material properties are supplied through the uniform buffer. No push constants are used. |

The texture image uses `VK_FORMAT_R8G8B8A8_SRGB`, with a linear sampler and one
mip level. This implements the grade 3 scope: one texture shared by the models,
without animated sampling effects, specular maps, or emissive maps. The camera,
lighting, specular color, and shininess controls remain available.

On Apple Silicon, GPU and CPU memory share the same physical memory, so there
is no separate VRAM chip. The Vulkan resources still use device-local memory
and receive their contents through GPU copy commands from staging buffers.

## Requirements

- A C++20 compiler and CMake 3.20 or newer.
- Git; CMake downloads GLFW, vk-bootstrap, Vulkan Memory Allocator, and ImGui.
- The Vulkan SDK, including `glslc`, plus a working Vulkan driver. On macOS,
  configure the SDK environment and MoltenVK before building and running.
- GLM installed with its CMake package configuration (`glmConfig.cmake`). If CMake
  cannot find it, pass `-Dglm_DIR=/path/to/glm/cmake/config/directory` when configuring.
- Make for the `debug` and `release` presets, Visual Studio 2022 for the MSVC presets,
  or MinGW with `mingw32-make` for the MinGW presets.

## Build and run

Run these commands from the repository root on macOS or Linux:

```sh
cmake --preset debug
cmake --build build-debug --parallel
./build-debug/vulkan-starter-app
```

For a release build, use `--preset release`, build `build-release`, and run
`./build-release/vulkan-starter-app`.

On Windows with Visual Studio 2022:

```powershell
cmake --preset msvc-debug
cmake --build build-debug --config Debug --parallel
.\build-debug\Debug\vulkan-starter-app.exe
```

For release, use `msvc-release`, `build-release`, `--config Release`, and
`.\build-release\Release\vulkan-starter-app.exe`.

On Windows with MinGW (compiler, `mingw32-make`, and Vulkan SDK tools on `PATH`):

```powershell
cmake --preset mingw-debug
cmake --build build-debug --parallel
.\build-debug\vulkan-starter-app.exe
```

For release, use `mingw-release`, build `build-release`, and run
`.\build-release\vulkan-starter-app.exe`. Use a separate build directory when
switching between MinGW and Visual Studio generators.

The build compiles `shaders/pyramid.vert` and `shaders/pyramid.frag` into `.spv`
files. Keep the working directory at the repository root when launching: the
application loads the shaders and `assets/pyramid_albedo.png` through relative
paths. The texture is included in the repository.

The Unix presets use Makefiles. If a build directory was previously configured
with Ninja or another generator, move it aside before configuring with these presets.

## Controls

| Keys | Action |
| --- | --- |
| Arrow keys or right mouse drag | Turn the camera |
| W / A / S / D | Move the camera forward / left / back / right |
| Q / E | Move the camera down / up |
| P | Toggle perspective and orthographic projection |
| R | Reset the camera, lighting, material, and all model transforms |

Camera controls pause while ImGui captures the corresponding keyboard or mouse
input. Use the ImGui panel to edit camera position, orientation, field of view,
clipping planes, light direction/color/intensity, ambient color/intensity,
specular color, and shininess. Select a pyramid in the model controls to edit
its position, rotation, and scale. The base color comes directly from the
shared texture.

## Tests

The build includes two test executables:

- `lab3-scene-test` checks pyramid winding, procedural normals, UV range and
  nondegeneracy, continuity across the base's shared edge, the camera basis,
  and Vulkan projection depth.
- `lab3-resource-test` checks uniform-buffer alignment and loading the bundled
  texture.

Run both with:

```sh
ctest --test-dir build-debug --output-on-failure
```

## Smoke test

The smoke test opens the window, renders 120 frames, and exits:

```sh
./build-debug/vulkan-starter-app --smoke-test
```

The application requests Vulkan validation layers when available. With the SDK's
validation layer installed, enable synchronization validation for an additional check:

```sh
VK_LAYER_ENABLES=VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT ./build-debug/vulkan-starter-app --smoke-test
```

Inspect the validation output as well as the exit status; validation messages do
not automatically make the smoke test fail.

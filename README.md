# Vulkan Starter App

Lab 4, variant 6, grade 3: directional shadow mapping for three textured square
pyramids and a floor. The pyramids retain independent transforms, a shared
brick texture, and Blinn-Phong lighting from Lab 3.

## Base assignment

| Requirement | Implementation |
| --- | --- |
| Generate a shadow map each frame | A vertex-only pipeline draws the scene into a 2048 × 2048 depth image using `vkCmdBeginRendering` and `vkCmdEndRendering`. |
| Project from the light | A look-at matrix aligns the view with the light rays, and an orthographic projection defines the coverage. |
| Compare depth in the main pass | Descriptor binding 2 pairs the depth image with a `VK_COMPARE_OP_LESS` sampler. The fragment shader samples it as `sampler2DShadow` to attenuate directional light. |
| Display shadows on a floor | The floor and three pyramids share the vertex and index buffers. Each draw selects its transform and material through a dynamic uniform offset. |
| Adjust the shadow map in real time | ImGui exposes light projection width, constant depth bias, and slope depth bias. |

## Requirements

- A C++20 compiler and CMake 3.20 or newer.
- Git; CMake downloads GLFW, vk-bootstrap, Vulkan Memory Allocator, and ImGui.
- The Vulkan SDK, including `glslc`, and a Vulkan 1.3 driver with
  `dynamicRendering` support. On macOS, configure the SDK environment and
  MoltenVK before building and running.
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

The build compiles `shaders/pyramid.vert`, `shaders/pyramid.frag`, and
`shaders/shadow.vert` into `.spv` files. Launch from the repository root so the
application can load the shaders and `assets/pyramid_albedo.png` using relative
paths.

The Unix presets use Makefiles. If a build directory was previously configured
with Ninja or another generator, move it aside before configuring with these presets.

## Controls

| Keys | Action |
| --- | --- |
| Arrow keys or right mouse drag | Turn the camera |
| W / A / S / D | Move the camera forward / left / back / right |
| Q / E | Move the camera down / up |
| P | Toggle perspective and orthographic projection |
| R | Reset the camera, lighting, material, model transforms, and shadow settings |

Camera controls pause while ImGui captures the corresponding keyboard or mouse
input. Use the ImGui panel to edit camera position, orientation, field of view,
clipping planes, light direction/color/intensity, ambient color/intensity,
specular color, and shininess. Select a pyramid in the model controls to edit
its position, rotation, and scale. The **Shadow mapping** panel controls the
square orthographic projection's width in world units and the two raster depth
bias factors.

## Tests

CTest registers the previous lab's test executables when their sources are
present:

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

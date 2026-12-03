# WaveWorks SDK

Version 2.2.0

![The wind waves of the WaveWorks sample at their default settings](Doc/waveworks_sample.jpg)

WaveWorks is the NVIDIA ocean simulation library. It simulates two kinds of waves:

* wind waves, an FFT simulation in 4 cascades that runs on the GPU or on the CPU;
* local waves, a finite simulation domain where disturbances, such as boat wakes, create waves.

Both simulations read the water surface back at given positions, for buoyancy or gameplay. Like
[NRD](https://github.com/NVIDIA-RTX/NRD), WaveWorks calls no graphics API: it describes the resources, pipelines and
compute dispatches it needs, and the application records them with its own renderer.

This repository is the WaveWorks SDK: the library, its documentation, and a sample that renders the water with
[NVRHI](https://github.com/NVIDIA-RTX/NVRHI) on D3D12 or Vulkan. The sample shows the wind waves on the GPU or on the
CPU, the local waves with a moving "boat" and disturbances added from the UI, and readbacks of the water surface as
markers that float on the waves.

## Package contents

* [`Libraries/WaveWorks`](https://github.com/NVIDIA-RTX/WaveWorks-Library) is a submodule with the library, which the
  application builds with its own code: `Include` has the headers of the API, `Source` the implementation and the
  compute shaders, which the build compiles into the library, and `Tests` the checks of the API and of the CPU backend.
* [`Doc`](Doc) has the [Integration Guide](Doc/Integration.md): the API of the library, its requirements and build
  options, and the steps of an integration.
* [`Source`](Source) has the sample, with its shaders in [`Source/Shaders`](Source/Shaders), and
  [`Framework`](Framework) creates its window and its D3D12 or Vulkan device.
* [`media`](media) has the textures of the sample.
* `nvrhi`, `External/glfw` and `External/imgui` are submodules with [NVRHI](https://github.com/NVIDIA-RTX/NVRHI),
  [GLFW](https://github.com/glfw/glfw) and [Dear ImGui](https://github.com/ocornut/imgui), which the sample uses.

## Requirements

* Windows 10 or 11 x64, or Windows 11 ARM64, with D3D12 and Vulkan, or Linux, with Vulkan. The Windows ARM64 build is
  native, and checked on NVIDIA N1X
* Git, for the submodules
* CMake 3.16 or newer, 4.2 or newer for the Visual Studio 2026 generator
* A C++17 compiler, such as Visual Studio 2026, which NVRHI and the sample need. For Windows ARM64, Visual Studio needs
  its ARM64 build tools, the `Microsoft.VisualStudio.Component.VC.Tools.ARM64` component
* On Windows, the Windows SDK 10.0.26100 or newer, whose DXC compiles the D3D12 shaders: CMake picks its ARM64 build
  on Windows ARM64, and its x64 build otherwise
* The Vulkan SDK 1.4.318 or newer, which NVRHI needs and whose DXC compiles the SPIR-V shaders. Its installer sets
  the `VULKAN_SDK` environment variable that CMake looks for: open a new terminal after installing it. On Windows
  ARM64, install its Windows ARM64 version: the validation layers of the x64 one don't load into ARM64 executables
* A GPU with D3D12 or Vulkan 1.3 support and double precision in shaders, which the GPU backend of the wind waves
  uses for the wave phases
* On Windows, an internet connection the first time CMake configures the project: NVRHI downloads the
  DirectX-Headers from GitHub

## Getting the source

Clone the repository with its submodules, the WaveWorks library, NVRHI, GLFW and Dear ImGui:

```bash
git clone --recurse-submodules https://github.com/NVIDIA-RTX/WaveWorks.git
```

In an existing clone, run `git submodule update --init --recursive`.

## Media

The textures the sample loads are in the `media` folder, about 50 MB: `foam_intensity.dds`,
`foam_bubbles.dds`, `wind_gusts.dds` and `sky_dome_1.dds`. At run time, the executables look for a `media` folder in their working
directory and in up to 4 folders above it, and otherwise use the one in the source tree.

## Building on Windows

1. Configure the project in a build folder outside the source tree, here `_build`, with the Visual Studio 2026
   generator and the x64 platform:

   ```bash
   cmake -S . -B _build -G "Visual Studio 18 2026" -A x64
   ```

   On Windows ARM64, such as NVIDIA N1X devices, use `-A ARM64` for a native ARM64 build. The CMake GUI works too,
   with the same generator and platform. 32-bit builds are not supported.

2. Build `_build/WaveWorks.slnx` in Visual Studio, or from the command line:

   ```bash
   cmake --build _build --config Release -- /m
   ```

WaveWorks is built as a shared library, `WaveWorks.dll`, next to the executables. Configure with
`-DWAVEWORKS_STATIC_LIBRARY=ON` to link it statically instead.

## Building on Linux

1. Make the DXC of the Vulkan SDK available: `source <Vulkan SDK folder>/setup-env.sh` sets `VULKAN_SDK` and
   `PATH`. Alternatively, pass its location with `-DWAVEWORKS_DXC_CUSTOM_PATH=<path to dxc>` in step 3.
2. Install the development packages that GLFW needs, listed in
   [Compiling GLFW](https://www.glfw.org/docs/latest/compile.html).
3. Configure and build:

   ```bash
   cmake -S . -B _build -DCMAKE_BUILD_TYPE=Release
   cmake --build _build -j
   ```

Only the Vulkan executable is built on Linux.

## Running

The executables are in `<build folder>/bin/<configuration>` with Visual Studio, and in `<build folder>/bin` with
single-configuration generators such as Ninja or Unix Makefiles:

* `example_d3d12` renders with D3D12, on Windows only;
* `example_vk` renders with Vulkan.

In Visual Studio, set one of them as the startup project. The sample starts with the wind waves at their default
settings, and the panels of its WaveWorks window turn on the other features.

### Command-line options

| Option | Effect |
| --- | --- |
| `-debug` | Enables the D3D12 debug layer or the Vulkan validation layers, and the NVRHI validation layer |
| `-cpuWindWaves` | Starts with the wind waves simulated on the CPU, like the "Simulate on CPU" checkbox |
| `-fixedTimeStep <seconds>` | Advances the animation by this time step every frame, instead of the measured frame time |
| `-stopAtFrame <frame>` | Stops the animation at this frame and keeps it on screen; with a fixed time step, every run shows the same frames |

The D3D12 debug layer needs the Graphics Tools optional feature of Windows, and the Vulkan validation layers come
with the Vulkan SDK.

### Camera

| Input | Action |
| --- | --- |
| Drag with the left mouse button | Look around |
| W, S | Move forward, backward |
| A, D | Move left, right |
| E, Q | Move up, down |
| Z, C | Roll left, right |
| Shift, Ctrl, held | Move 10 times faster, slower |

While the "boat" is simulated, the camera follows it.

### The WaveWorks window

* **General settings** turns the simulation and the water rendering on and off, and sets the wireframe view, the
  shading options, the cascades view, the sun and the sky.
* **Wind waves** sets the simulation period and quality, the local wind and the swell, the choppiness and the foam.
  "Simulate on CPU" switches to the CPU backend and shows the duration of its steps.
* **Local waves** starts with "Simulate local waves", which turns them on. Below it are the domain size, the grid
  size, "Reset simulation", "Add disturbance", "Simulate "boat"" and the simulation parameters.
* **Readbacks** shows markers on the water surface, read back from the GPU either asynchronously, a few frames
  late, or synchronously, waiting for the GPU every frame. With the CPU backend, the markers read the wind waves on
  the CPU in the same frame. "Lateral displacements" makes them follow the water sideways.
* **Quadtree / geometry parameters** sets the level of detail and the tessellation of the water mesh.

Below the panels, the window shows the GPU, the frame time, the camera position and the statistics of the quadtree.

## Integrating WaveWorks

The [Integration Guide](Doc/Integration.md) describes how to build WaveWorks into an application and drive it. In the
sample, [`Source/waveworks_integration.cpp`](Source/waveworks_integration.cpp) creates and records the resources and the
dispatches of WaveWorks with NVRHI, and is the place to start. [`Source/ocean_renderer.cpp`](Source/ocean_renderer.cpp)
creates the simulations, runs them every frame, generates the boat wake and renders the water, and
[`Source/thread_pool.cpp`](Source/thread_pool.cpp) runs the CPU tasks of the CPU backend.

## License

The sample and WaveWorks are released under the MIT license, see [LICENSE.txt](LICENSE.txt). NVRHI, GLFW and
Dear ImGui have their own licenses, in their folders.

## Security

To report a security issue, see [SECURITY.md](SECURITY.md).

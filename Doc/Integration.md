# WaveWorks Integration Guide

WaveWorks is a GPU ocean simulation library with an API-agnostic interface: the library describes the resources,
pipelines and compute dispatches it needs, and the application records them with the graphics API of its choice. The
compute shaders are compiled into the library, as DXIL for D3D12 and SPIR-V for Vulkan.

The library is in the [WaveWorks-Library](https://github.com/NVIDIA-RTX/WaveWorks-Library) repository, the
`Libraries/WaveWorks` submodule of the SDK. The sample of the SDK integrates it with NVRHI: its [readme](../readme.md)
describes how to build and run it.

## Simulations

Two simulations are available: wind waves, a tileable FFT simulation in 4 cascades, and local waves,
a finite simulation domain where waves are created by disturbances such as rain drops or boat wakes,
added with `AddLocalWavesDisturbances`.

Both simulations can read the water surface back at given positions, for buoyancy or gameplay: fill
`IN_*_READBACK_POSITIONS` with world space positions, set `readbackNum` in the simulation settings, and the
last dispatch of the simulation step writes one result per position to `OUT_*_READBACK_RESULTS`. A result is
the displacement of the surface point found above the position, so its height is the water level there.
Copying the results to CPU memory is up to the application, typically through staging buffers read a few
frames later. With both simulations, the heights add up.

The wind waves simulation can also run its FFT simulation on the CPU, to spare GPU time or on devices without
double precision support: create it with `SimulationBackend::CPU` in its `SimulationDesc`. In each simulation step,
after `SetSimulationSettings`, `GetCPUSimulationStages` returns stages of independent tasks. The application runs all
the tasks of a stage with `RunCPUSimulationTask`, on its job system or its own threads, before it starts the next
stage. `GetSimulationUploads` then returns the results to copy into the pool textures before recording the
dispatches, which compute the gradients, the foam, the mips and the readbacks as with the GPU backend. The library
never creates threads, and the CPU backend needs no Gauss buffers.

With the CPU backend, `QueryDisplacements` reads the water surface at given positions on the CPU, with the results of
a readback but no latency. An application that only needs the waves for physics, such as a dedicated server, can run
the CPU tasks and the queries without any GPU.

## Requirements

* Windows x64 or ARM64, or Linux. Windows ARM64 is checked on NVIDIA N1X
* CMake 3.16 or newer
* A C++14 compiler
* On Windows, the Windows SDK, which provides DXC for the DXIL shaders, its ARM64 build on Windows ARM64
* The Vulkan SDK, which provides DXC with SPIR-V support

The SPIR-V shaders declare storage images without a format, so Vulkan integrations must enable the
`shaderStorageImageWriteWithoutFormat` device feature. The shaders only write storage images, so
`shaderStorageImageReadWithoutFormat` isn't needed.

With the GPU backend, the wind waves simulation computes the wave phases in double precision: Vulkan integrations
must enable the `shaderFloat64` device feature, and D3D12 devices must report `DoublePrecisionFloatShaderOps` in
`D3D12_FEATURE_DATA_D3D12_OPTIONS`. The CPU backend doesn't need double precision on the GPU.

## Building the library

An application builds the library with its own code: it adds the library folder to its CMake project with
`add_subdirectory`, as the sample does with `add_subdirectory(Libraries/WaveWorks)`, and links the `WaveWorks` target.
The library also builds on its own, here on Windows:

```bash
git clone https://github.com/NVIDIA-RTX/WaveWorks-Library.git
cmake -S WaveWorks-Library -B _build -G "Visual Studio 18 2026" -A x64
cmake --build _build --config Release
```

On Windows ARM64, use `-A ARM64`; 32-bit builds are not supported. On Linux, DXC from the Vulkan SDK must be in
`PATH`, or its location can be passed with `-DWAVEWORKS_DXC_CUSTOM_PATH=<path to dxc>`, and only the SPIR-V shaders
are built.

| Option | Effect |
| --- | --- |
| `-DWAVEWORKS_STATIC_LIBRARY=ON` | Builds a static library instead of the shared library, `WaveWorks.dll` or `libWaveWorks.so` |
| `-DWAVEWORKS_BUILD_TESTS=ON` | Adds the checks of the API and of the CPU backend, which need no GPU: `ctest -C <configuration>` in the build folder runs them |

## Integration steps

WaveWorks calls no graphics API. Like [NRD](https://github.com/NVIDIA-RTX/NRD), it describes the compute pipelines,
the resources and the dispatches of each simulation step, and the application creates and records them with its
renderer. In the sample, [`Source/waveworks_integration.cpp`](../Source/waveworks_integration.cpp) does it with NVRHI,
and is the place to start.

1. **Build and link.** Build the library with the application, as described above, link the `WaveWorks` target and
   include `WaveWorks.h`. The shaders are compiled into the library, so there are no shader files to ship, only
   `WaveWorks.dll` or `libWaveWorks.so` when it's a shared library.
2. **Enable the device features.** Vulkan needs `shaderStorageImageWriteWithoutFormat`. The GPU backend of the wind
   waves needs double precision: `shaderFloat64` on Vulkan, and `DoublePrecisionFloatShaderOps` in
   `D3D12_FEATURE_DATA_D3D12_OPTIONS` on D3D12.
3. **Create the library.** `CreateSimulationLibrary` takes the simulations to create, with their type, quality and
   backend, optional memory allocation callbacks, and `enableValidation`, which checks the settings during
   development.
4. **Create the resources once.** `GetImplementationDesc` lists the compute pipelines, with their DXIL and SPIR-V
   bytecode and their descriptor ranges, the static samplers, the size of the constant buffer, and the textures and
   buffers of the permanent and transient pools. On Vulkan, the descriptor set layouts shift the
   bindings by `GetLibraryDesc().spirvBindingOffsets`, the offsets the SPIR-V was compiled with. The application
   also creates the output textures, with the sizes from `GetOutputDetails`, and the readback buffers if it reads
   the surface back. For the wind waves on the GPU, it uploads `GetGaussData` once into the 4 Gauss buffers.
5. **Run a simulation step every frame.** `SetSimulationSettings` takes the settings, which include the time step.
   When it returns `NEED_REALLOCATION`, the quality changed, and the library and its resources must be created
   again. With the CPU backend, the application runs the tasks of each stage from `GetCPUSimulationStages` with
   `RunCPUSimulationTask` on its own threads, then copies the data from `GetSimulationUploads` into the pool
   textures. Then it records the dispatches from `GetSimulationDispatches` in order: for each one, it copies
   `constantBufferData` into the constant buffer, binds `resources` in the order of the pipeline's descriptor
   ranges, pool resources by `indexInPool` and the others by `type`, and dispatches the groups.
6. **Render the water.** The water shaders sample the displacements, the gradients and, for the wind waves, the
   moments; `GetOutputDetails` gives the UV scale of each wind waves cascade.
   [`Source/Shaders/OceanSurface*.hlsl`](../Source/Shaders) show one way to do it.
7. **Disturb and read the water.** `AddLocalWavesDisturbances` pushes the local waves at world space positions, by
   a vertical displacement and a velocity potential, for wakes or splashes, and `ResetSimulation` brings them back to
   rest. To read the surface back, the application fills the readback position buffer, sets `readbackNum` in the
   settings, and copies the results buffer to CPU memory a few frames later. With the CPU backend,
   `QueryDisplacements` reads the wind waves on the CPU without that latency.

In the sample, [`Source/ocean_renderer.cpp`](../Source/ocean_renderer.cpp) creates the simulations, runs them every
frame, generates the boat wake, and renders the water. [`Source/thread_pool.cpp`](../Source/thread_pool.cpp) runs the
CPU tasks of the CPU backend.

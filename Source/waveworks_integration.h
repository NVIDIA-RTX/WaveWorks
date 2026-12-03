/*
Copyright (c) 2026, NVIDIA CORPORATION. All rights reserved.

Permission is hereby granted, free of charge, to any person obtaining a
copy of this software and associated documentation files (the "Software"),
to deal in the Software without restriction, including without limitation
the rights to use, copy, modify, merge, publish, distribute, sublicense,
and/or sell copies of the Software, and to permit persons to whom the
Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
DEALINGS IN THE SOFTWARE.
*/

#pragma once

#include <WaveWorks.h>
#include <nvrhi/nvrhi.h>
#include <unordered_map>
#include <vector>
#include "BindingCache.h"

class ThreadPool;

struct SimulationInputsOutputs
{
    nvrhi::BufferHandle inGaussBuffers[4]; // High quality random values with Gauss distribution, generated on CPU inside WaveWorks, used for wind waves simulation only
    nvrhi::BufferHandle inReadbackPositions; // World space positions to read the water surface at, uploaded by RunSimulation
    nvrhi::BufferHandle outReadbackResults;  // One result per readback position, copied to staging buffers by RunSimulation
    nvrhi::TextureHandle outDisplacements; // Texture arrays for wind waves, textures for local waves
    nvrhi::TextureHandle outGradients;
    nvrhi::TextureHandle outMoments;       // Wind waves only
};

class WaveWorksIntegration
{
private:
    nvrhi::DeviceHandle m_Device;
    WaveWorks::SimulationLibrary* m_SimulationLibrary;
    WaveWorks::SimulationType m_SimulationType;
    uint32_t m_SimulationQuality;
    WaveWorks::SimulationBackend m_SimulationBackend = WaveWorks::SimulationBackend::GPU;
    ThreadPool* m_ThreadPool;
    float m_CPUSimulationTime = 0.0f;
    bool m_Initialized = false;

    struct SimulationPipeline
    {
        nvrhi::ShaderHandle Shader;
        nvrhi::BindingLayoutHandle BindingLayout;
        nvrhi::ComputePipelineHandle Pipeline;
    };

    nvrhi::BufferHandle m_ConstantBuffer;
    std::vector<SimulationPipeline> m_Pipelines;
    std::vector<nvrhi::SamplerHandle> m_Samplers;
    std::vector<nvrhi::ResourceHandle> m_PermanentResources;
    std::vector<nvrhi::ResourceHandle> m_TransientResources;
    uint8_t m_constantBufferLocalCopy[65536];

    BindingCache m_BindingCache;

    // Every RunSimulation with readbackNum > 0 in its settings uploads the readback positions and copies the results
    // to the next of the staging buffers, together with the positions they were read at
    static constexpr uint32_t kReadbackSlotNum = 3;
    struct ReadbackSlot
    {
        nvrhi::BufferHandle staging;
        std::vector<WaveWorks::float2> positions;
        uint64_t runIndex = 0;
    };
    ReadbackSlot m_ReadbackSlots[kReadbackSlotNum];
    std::vector<WaveWorks::float2> m_ReadbackPositions;
    uint32_t m_ReadbackCapacity = 0;
    uint32_t m_ReadbackNum = 0;     // from the last settings passed to RunSimulation, which the library keeps using without new settings
    uint64_t m_ReadbackWriteNum = 0;
    uint64_t m_RunNum = 0;

    void DeleteResources();
    void CreateReadbackBuffers(uint32_t capacity);
    void RunCPUSimulation(nvrhi::ICommandList* commandList);

public:
    // The CPU backend runs its tasks on the thread pool, or on the calling thread without one
    WaveWorksIntegration(nvrhi::IDevice* device, WaveWorks::SimulationType method, ThreadPool* threadPool = nullptr);

    bool Initialize(WaveWorks::SimulationDesc simulationDesc, const void* settings);
    bool IsAvailable() const;
    void Shutdown();
    
    WaveWorks::OutputDetails GetRenderingDetails() {
        return WaveWorks::GetOutputDetails(*m_SimulationLibrary, { m_SimulationType, m_SimulationQuality });
    }

    void RunSimulation(
        nvrhi::ICommandList* commandList,
        const void* simulationSettings);

    // Local waves simulation only
    void AddDisturbances(const WaveWorks::LocalWavesDisturbance* disturbances, uint32_t disturbanceNum);
    void ResetSimulation();

    // Positions for the next RunSimulation to read the water surface at; it reads back as many as readbackNum in its settings
    void SetReadbackPositions(const WaveWorks::float2* positions, uint32_t positionNum);

    // Copies the results of a previous readback and the positions they were read at. The newest readback waits for the GPU
    // and needs the command list that recorded it to be executed already. Otherwise the oldest staging buffer is read,
    // recorded kReadbackSlotNum - 1 runs ago, which normally doesn't wait. Returns false while there is nothing to read
    bool GetReadbackResults(bool newest, std::vector<WaveWorks::float2>& positions, std::vector<WaveWorks::float4>& results, uint32_t& ageInRuns);

    // CPU backend only: reads the water surface on the CPU from the last RunSimulation, with the results of a readback.
    // The positions are split between the threads of the pool
    bool QueryDisplacements(const std::vector<WaveWorks::float2>& positions, std::vector<WaveWorks::float4>& results, uint32_t iterations);

    const WaveWorks::SimulationType GetSimulationType() const { return m_SimulationType; }
    WaveWorks::SimulationBackend GetSimulationBackend() const { return m_SimulationBackend; }

    // Time spent in the CPU tasks of the last RunSimulation, in milliseconds
    float GetCPUSimulationTime() const { return m_CPUSimulationTime; }

    SimulationInputsOutputs inputsOutputs;
};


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

#include <WaveWorks.h>
#include "waveworks_integration.h"
#include "thread_pool.h"
#include <nvrhi/utils.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <string>
#ifdef _WIN32
#include <malloc.h>
#endif

// WaveWorks never calls Reallocate
static void* WaveWorksAllocate(void* userArg, size_t size, size_t alignment)
{
#ifdef _WIN32
    return _aligned_malloc(size, alignment);
#else
    void* memory = nullptr;
    return posix_memalign(&memory, std::max(alignment, sizeof(void*)), size) == 0 ? memory : nullptr;
#endif
}

static void WaveWorksFree(void* userArg, void* memory)
{
#ifdef _WIN32
    _aligned_free(memory);
#else
    free(memory);
#endif
}

static nvrhi::Format GetNvrhiFormat(WaveWorks::Format format)
{
    switch (format)
    {
    case WaveWorks::Format::R8_UNORM:             return nvrhi::Format::R8_UNORM;
    case WaveWorks::Format::R8_SNORM:             return nvrhi::Format::R8_SNORM;
    case WaveWorks::Format::R8_UINT:              return nvrhi::Format::R8_UINT;
    case WaveWorks::Format::R8_SINT:              return nvrhi::Format::R8_SINT;
    case WaveWorks::Format::RG8_UNORM:            return nvrhi::Format::RG8_UNORM;
    case WaveWorks::Format::RG8_SNORM:            return nvrhi::Format::RG8_SNORM;
    case WaveWorks::Format::RG8_UINT:             return nvrhi::Format::RG8_UINT;
    case WaveWorks::Format::RG8_SINT:             return nvrhi::Format::RG8_SINT;
    case WaveWorks::Format::RGBA8_UNORM:          return nvrhi::Format::RGBA8_UNORM;
    case WaveWorks::Format::RGBA8_SNORM:          return nvrhi::Format::RGBA8_SNORM;
    case WaveWorks::Format::RGBA8_UINT:           return nvrhi::Format::RGBA8_UINT;
    case WaveWorks::Format::RGBA8_SINT:           return nvrhi::Format::RGBA8_SINT;
    case WaveWorks::Format::RGBA8_SRGB:           return nvrhi::Format::SRGBA8_UNORM;
    case WaveWorks::Format::R16_UNORM:            return nvrhi::Format::R16_UNORM;
    case WaveWorks::Format::R16_SNORM:            return nvrhi::Format::R16_SNORM;
    case WaveWorks::Format::R16_UINT:             return nvrhi::Format::R16_UINT;
    case WaveWorks::Format::R16_SINT:             return nvrhi::Format::R16_SINT;
    case WaveWorks::Format::R16_SFLOAT:           return nvrhi::Format::R16_FLOAT;
    case WaveWorks::Format::RG16_UNORM:           return nvrhi::Format::RG16_UNORM;
    case WaveWorks::Format::RG16_SNORM:           return nvrhi::Format::RG16_SNORM;
    case WaveWorks::Format::RG16_UINT:            return nvrhi::Format::RG16_UINT;
    case WaveWorks::Format::RG16_SINT:            return nvrhi::Format::RG16_SINT;
    case WaveWorks::Format::RG16_SFLOAT:          return nvrhi::Format::RG16_FLOAT;
    case WaveWorks::Format::RGBA16_UNORM:         return nvrhi::Format::RGBA16_UNORM;
    case WaveWorks::Format::RGBA16_SNORM:         return nvrhi::Format::RGBA16_SNORM;
    case WaveWorks::Format::RGBA16_UINT:          return nvrhi::Format::RGBA16_UINT;
    case WaveWorks::Format::RGBA16_SINT:          return nvrhi::Format::RGBA16_SINT;
    case WaveWorks::Format::RGBA16_SFLOAT:        return nvrhi::Format::RGBA16_FLOAT;
    case WaveWorks::Format::R32_UINT:             return nvrhi::Format::R32_UINT;
    case WaveWorks::Format::R32_SINT:             return nvrhi::Format::R32_SINT;
    case WaveWorks::Format::R32_SFLOAT:           return nvrhi::Format::R32_FLOAT;
    case WaveWorks::Format::RG32_UINT:            return nvrhi::Format::RG32_UINT;
    case WaveWorks::Format::RG32_SINT:            return nvrhi::Format::RG32_SINT;
    case WaveWorks::Format::RG32_SFLOAT:          return nvrhi::Format::RG32_FLOAT;
    case WaveWorks::Format::RGB32_UINT:           return nvrhi::Format::RGB32_UINT;
    case WaveWorks::Format::RGB32_SINT:           return nvrhi::Format::RGB32_SINT;
    case WaveWorks::Format::RGB32_SFLOAT:         return nvrhi::Format::RGB32_FLOAT;
    case WaveWorks::Format::RGBA32_UINT:          return nvrhi::Format::RGBA32_UINT;
    case WaveWorks::Format::RGBA32_SINT:          return nvrhi::Format::RGBA32_SINT;
    case WaveWorks::Format::RGBA32_SFLOAT:        return nvrhi::Format::RGBA32_FLOAT;
    case WaveWorks::Format::R10_G10_B10_A2_UNORM: return nvrhi::Format::R10G10B10A2_UNORM;
    case WaveWorks::Format::R10_G10_B10_A2_UINT:  return nvrhi::Format::UNKNOWN; // not representable and not used
    case WaveWorks::Format::R11_G11_B10_UFLOAT:   return nvrhi::Format::R11G11B10_FLOAT;
    case WaveWorks::Format::R9_G9_B9_E5_UFLOAT:   return nvrhi::Format::UNKNOWN; // not representable and not used
    default:                                      return nvrhi::Format::UNKNOWN;
    }
}

WaveWorksIntegration::WaveWorksIntegration(nvrhi::IDevice* device, WaveWorks::SimulationType method, ThreadPool* threadPool)
    : m_Device(device)
    , m_Initialized(false)
    , m_SimulationLibrary(nullptr)
    , m_SimulationType(method)
    , m_ThreadPool(threadPool)
    , m_BindingCache(device)
{
}

void WaveWorksIntegration::DeleteResources()
{
    m_ConstantBuffer = nullptr;
    m_Pipelines.clear();
    m_Samplers.clear();
    m_PermanentResources.clear();
    m_TransientResources.clear();
    m_BindingCache.Clear();

    inputsOutputs.inGaussBuffers[0] = nullptr;
    inputsOutputs.inGaussBuffers[1] = nullptr;
    inputsOutputs.inGaussBuffers[2] = nullptr;
    inputsOutputs.inGaussBuffers[3] = nullptr;
    inputsOutputs.outDisplacements = nullptr;
    inputsOutputs.outGradients = nullptr;
    inputsOutputs.outMoments = nullptr;

    inputsOutputs.inReadbackPositions = nullptr;
    inputsOutputs.outReadbackResults = nullptr;
    for (ReadbackSlot& slot : m_ReadbackSlots)
        slot = ReadbackSlot();
    m_ReadbackCapacity = 0;
    m_ReadbackWriteNum = 0;
}

void WaveWorksIntegration::CreateReadbackBuffers(uint32_t capacity)
{
    nvrhi::BufferDesc desc;
    desc.byteSize = capacity * sizeof(WaveWorks::float2);
    desc.structStride = sizeof(WaveWorks::float2);
    desc.debugName = "WaveWorks readback positions";
    desc.initialState = nvrhi::ResourceStates::ShaderResource;
    desc.keepInitialState = true;
    inputsOutputs.inReadbackPositions = m_Device->createBuffer(desc);

    desc.byteSize = capacity * sizeof(WaveWorks::float4);
    desc.structStride = sizeof(WaveWorks::float4);
    desc.canHaveUAVs = true;
    desc.debugName = "WaveWorks readback results";
    desc.initialState = nvrhi::ResourceStates::UnorderedAccess;
    inputsOutputs.outReadbackResults = m_Device->createBuffer(desc);

    nvrhi::BufferDesc stagingDesc;
    stagingDesc.byteSize = desc.byteSize;
    stagingDesc.cpuAccess = nvrhi::CpuAccessMode::Read;
    stagingDesc.debugName = "WaveWorks readback staging";
    stagingDesc.initialState = nvrhi::ResourceStates::CopyDest;
    stagingDesc.keepInitialState = true;
    for (ReadbackSlot& slot : m_ReadbackSlots)
    {
        slot = ReadbackSlot();
        slot.staging = m_Device->createBuffer(stagingDesc);
    }

    m_ReadbackCapacity = capacity;
    m_ReadbackWriteNum = 0;
}

void WaveWorksIntegration::SetReadbackPositions(const WaveWorks::float2* positions, uint32_t positionNum)
{
    m_ReadbackPositions.assign(positions, positions + positionNum);
}

bool WaveWorksIntegration::GetReadbackResults(bool newest, std::vector<WaveWorks::float2>& positions, std::vector<WaveWorks::float4>& results, uint32_t& ageInRuns)
{
    // The oldest readback needs at least one other readback after it, as the newest one may not be executed yet
    if (m_ReadbackWriteNum == 0 || (!newest && m_ReadbackWriteNum < 2))
        return false;

    const uint64_t writeIndex = newest ? m_ReadbackWriteNum - 1 : m_ReadbackWriteNum - std::min<uint64_t>(m_ReadbackWriteNum, kReadbackSlotNum);
    const ReadbackSlot& slot = m_ReadbackSlots[writeIndex % kReadbackSlotNum];

    // Mapping waits until the GPU is done with the staging buffer
    const WaveWorks::float4* data = (const WaveWorks::float4*)m_Device->mapBuffer(slot.staging, nvrhi::CpuAccessMode::Read);
    if (!data)
        return false;

    results.assign(data, data + slot.positions.size());
    m_Device->unmapBuffer(slot.staging);

    positions = slot.positions;
    ageInRuns = uint32_t(m_RunNum - 1 - slot.runIndex);
    return true;
}

bool WaveWorksIntegration::QueryDisplacements(const std::vector<WaveWorks::float2>& positions, std::vector<WaveWorks::float4>& results, uint32_t iterations)
{
    if (!m_SimulationLibrary)
        return false;

    results.resize(positions.size());
    const uint32_t positionNum = (uint32_t)positions.size();

    // Queries can run concurrently with each other
    constexpr uint32_t kBatchSize = 256;
    const uint32_t batchNum = (positionNum + kBatchSize - 1) / kBatchSize;
    std::atomic<bool> succeeded{ true };
    auto queryBatch = [&](uint32_t batch)
    {
        const uint32_t first = batch * kBatchSize;
        const uint32_t num = std::min(kBatchSize, positionNum - first);
        if (WaveWorks::QueryDisplacements(*m_SimulationLibrary, m_SimulationType, positions.data() + first, results.data() + first, num, iterations) != WaveWorks::Result::SUCCESS)
            succeeded = false;
    };

    if (m_ThreadPool)
        m_ThreadPool->ParallelFor(batchNum, queryBatch);
    else
    {
        for (uint32_t batch = 0; batch < batchNum; batch++)
            queryBatch(batch);
    }

    return succeeded;
}

bool WaveWorksIntegration::Initialize(WaveWorks::SimulationDesc simulationDesc, const void* settings)
{
    // A failure leaves the integration without a library: RunSimulation then does nothing
    auto fail = [this](const char* what)
    {
        fprintf(stderr, "WaveWorks: %s\n", what);
        Shutdown();
        return false;
    };

    const WaveWorks::LibraryDesc& libraryDesc = WaveWorks::GetLibraryDesc();

    const WaveWorks::SimulationDesc simulations[] = { simulationDesc };

    WaveWorks::LibraryCreationDesc libraryCreationDesc = {};
#ifndef NDEBUG
    libraryCreationDesc.enableValidation = true;
#endif
    libraryCreationDesc.memoryAllocatorInterface.Allocate = WaveWorksAllocate;
    libraryCreationDesc.memoryAllocatorInterface.Free = WaveWorksFree;
    libraryCreationDesc.requestedSimulationsNum = 1;
    libraryCreationDesc.requestedSimulations = simulations;

    if (WaveWorks::CreateSimulationLibrary(libraryCreationDesc, m_SimulationLibrary) != WaveWorks::Result::SUCCESS)
        return fail("cannot create the simulation library");

    const WaveWorks::ImplementationDesc& implementationDesc = WaveWorks::GetImplementationDesc(*m_SimulationLibrary);
    const bool isVulkan = m_Device->getGraphicsAPI() == nvrhi::GraphicsAPI::VULKAN;

    // Passing settings to the library
    if (WaveWorks::SetSimulationSettings(*m_SimulationLibrary, simulationDesc.type, settings) != WaveWorks::Result::SUCCESS)
        return fail("the simulation settings are invalid");

    // Initializing inputs and outputs
    nvrhi::TextureDesc textureDesc;
    WaveWorks::SimulationDesc desc = {};
    WaveWorks::OutputDetails outputDetails = {};

    switch (m_SimulationType)
    {
    case WaveWorks::SimulationType::WIND_WAVES:

        desc = { WaveWorks::SimulationType::WIND_WAVES , simulationDesc.quality };

        outputDetails = WaveWorks::GetOutputDetails(*m_SimulationLibrary, desc);


        textureDesc.width = outputDetails.width;
        textureDesc.height = outputDetails.height;
        textureDesc.format = nvrhi::Format::RGBA16_FLOAT;
        textureDesc.mipLevels = outputDetails.numMipLevels;
        textureDesc.arraySize = outputDetails.numArraySlices;
        textureDesc.dimension = nvrhi::TextureDimension::Texture2DArray;
        textureDesc.initialState = nvrhi::ResourceStates::ShaderResource;
        textureDesc.keepInitialState = true;
        textureDesc.isUAV = true;
        textureDesc.debugName = "WaveWorks wind waves simulation output displacements";
        inputsOutputs.outDisplacements = m_Device->createTexture(textureDesc);

        textureDesc.debugName = "WaveWorks wind waves simulation output gradients";
        inputsOutputs.outGradients = m_Device->createTexture(textureDesc);

        textureDesc.debugName = "WaveWorks wind waves simulation output moments";
        inputsOutputs.outMoments = m_Device->createTexture(textureDesc);

        break;
    case WaveWorks::SimulationType::LOCAL_WAVES:

        desc = { WaveWorks::SimulationType::LOCAL_WAVES , simulationDesc.quality };

        outputDetails = WaveWorks::GetOutputDetails(*m_SimulationLibrary, desc);

        textureDesc.width = outputDetails.width;
        textureDesc.height = outputDetails.height;
        textureDesc.format = nvrhi::Format::RGBA16_FLOAT;
        textureDesc.mipLevels = outputDetails.numMipLevels;
        textureDesc.arraySize = 1;
        textureDesc.dimension = nvrhi::TextureDimension::Texture2D;
        textureDesc.initialState = nvrhi::ResourceStates::ShaderResource;
        textureDesc.keepInitialState = true;
        textureDesc.isUAV = true;
        textureDesc.debugName = "WaveWorks local waves simulation output displacements";
        inputsOutputs.outDisplacements = m_Device->createTexture(textureDesc);

        textureDesc.debugName = "WaveWorks local waves simulation output gradients";
        inputsOutputs.outGradients = m_Device->createTexture(textureDesc);

        break;
    default:
        assert(!"Unknown WaveWorks simulation type");
        break;
    }

    // Initializing the rest of objects
    // Local waves issue a variable number of disturbance dispatches per frame, hence the extra constant buffer versions
    const nvrhi::BufferDesc constantBufferDesc = nvrhi::utils::CreateVolatileConstantBufferDesc(
        implementationDesc.constantBufferDesc.maxDataSize, 
        "WaveWorksConstantBuffer", 
        (implementationDesc.descriptorSetDesc.constantBufferNum + 256) * 4);

    m_ConstantBuffer = m_Device->createBuffer(constantBufferDesc);


    for (uint32_t samplerIndex = 0; samplerIndex < implementationDesc.staticSamplerNum; samplerIndex++)
    {
        const WaveWorks::Sampler& samplerMode = implementationDesc.staticSamplers[samplerIndex].sampler;

        nvrhi::SamplerAddressMode addressMode = nvrhi::SamplerAddressMode::Wrap;
        bool filter = false;

        switch (samplerMode)
        {
        case WaveWorks::Sampler::LINEAR_WRAP:
            addressMode = nvrhi::SamplerAddressMode::Wrap;
            filter = true;
            break;
        case WaveWorks::Sampler::LINEAR_CLAMP:
            addressMode = nvrhi::SamplerAddressMode::Clamp;
            filter = true;
            break;
        default:
            assert(!"Unknown WaveWorks sampler mode");
            break;
        }

        auto samplerDesc = nvrhi::SamplerDesc()
            .setAllAddressModes(addressMode)
            .setAllFilters(filter);

        const nvrhi::SamplerHandle sampler = m_Device->createSampler(samplerDesc);

        if (!sampler)
        {
            return fail("cannot create a sampler");
        }

        m_Samplers.push_back(sampler);
    }

    nvrhi::VulkanBindingOffsets bindingOffsets;
    bindingOffsets.shaderResource = libraryDesc.spirvBindingOffsets.textureOffset;
    bindingOffsets.sampler = libraryDesc.spirvBindingOffsets.samplerOffset;
    bindingOffsets.constantBuffer = libraryDesc.spirvBindingOffsets.constantBufferOffset;
    bindingOffsets.unorderedAccess = libraryDesc.spirvBindingOffsets.storageTextureAndBufferOffset;

    for (uint32_t pipelineIndex = 0; pipelineIndex < implementationDesc.pipelineNum; pipelineIndex++)
    {
        const WaveWorks::PipelineDesc& waveWorksPipelineDesc = implementationDesc.pipelines[pipelineIndex];
        const WaveWorks::ComputeShader& waveWorksComputeShader = isVulkan ? waveWorksPipelineDesc.computeShaderSPIRV : waveWorksPipelineDesc.computeShaderDXIL;

        SimulationPipeline pipeline;
        pipeline.Shader = m_Device->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Compute), waveWorksComputeShader.bytecode, waveWorksComputeShader.size);

        if (!pipeline.Shader)
        {
            return fail("cannot create a shader");
        }

        nvrhi::BindingLayoutDesc layoutDesc;
        layoutDesc.visibility = nvrhi::ShaderType::Compute;
        layoutDesc.bindingOffsets = bindingOffsets;

        layoutDesc.bindings.push_back(nvrhi::BindingLayoutItem::VolatileConstantBuffer(implementationDesc.constantBufferDesc.registerIndex));

        for (uint32_t samplerIndex = 0; samplerIndex < implementationDesc.staticSamplerNum; samplerIndex++)
        {
            const WaveWorks::StaticSamplerDesc& WaveWorksStaticSampler = implementationDesc.staticSamplers[samplerIndex];

            layoutDesc.bindings.push_back(nvrhi::BindingLayoutItem::Sampler(WaveWorksStaticSampler.registerIndex));
        }

        for (uint32_t descriptorRangeIndex = 0; descriptorRangeIndex < waveWorksPipelineDesc.descriptorRangeNum; descriptorRangeIndex++)
        {
            const WaveWorks::DescriptorRangeDesc& WaveWorksDescriptorRange = waveWorksPipelineDesc.descriptorRanges[descriptorRangeIndex];

            nvrhi::BindingLayoutItem resourceItem = nvrhi::BindingLayoutItem().setSize(1);
            switch (WaveWorksDescriptorRange.descriptorType)
            {
            case WaveWorks::DescriptorType::TEXTURE:
                resourceItem.type = nvrhi::ResourceType::Texture_SRV;
                break;
            case WaveWorks::DescriptorType::STORAGE_TEXTURE:
                resourceItem.type = nvrhi::ResourceType::Texture_UAV;
                break;
            case WaveWorks::DescriptorType::STRUCTURED_BUFFER:
                resourceItem.type = nvrhi::ResourceType::StructuredBuffer_SRV;
                break;
            case WaveWorks::DescriptorType::STORAGE_STRUCTURED_BUFFER:
                resourceItem.type = nvrhi::ResourceType::StructuredBuffer_UAV;
                break;
            default:
                assert(!"Unknown WaveWorks descriptor type");
                break;
            }

            for (uint32_t descriptorOffset = 0; descriptorOffset < WaveWorksDescriptorRange.descriptorNum; descriptorOffset++)
            {
                resourceItem.slot = WaveWorksDescriptorRange.baseRegisterIndex + descriptorOffset;
                layoutDesc.bindings.push_back(resourceItem);
            }
        }

        pipeline.BindingLayout = m_Device->createBindingLayout(layoutDesc);

        if (!pipeline.BindingLayout)
        {
            return fail("cannot create a binding layout");
        }

        nvrhi::ComputePipelineDesc pipelineDesc;
        pipelineDesc.bindingLayouts = { pipeline.BindingLayout };
        pipelineDesc.CS = pipeline.Shader;
        pipeline.Pipeline = m_Device->createComputePipeline(pipelineDesc);

        if (!pipeline.Pipeline)
        {
            return fail("cannot create a pipeline");
        }

        m_Pipelines.push_back(pipeline);
    }


    const uint32_t poolSize = implementationDesc.permanentPoolSize + implementationDesc.transientPoolSize;

    for (uint32_t i = 0; i < poolSize; i++)
    {
        const bool isPermanent = (i < implementationDesc.permanentPoolSize);

        const WaveWorks::ResourceDesc& waveWorksResourceDesc = isPermanent 
            ? implementationDesc.permanentPool[i] 
            : implementationDesc.transientPool[i - implementationDesc.permanentPoolSize];

        if (waveWorksResourceDesc.isStructuredBuffer) // it's a structured buffer
        {
            nvrhi::BufferDesc bufferDesc;
            bufferDesc.canHaveRawViews = false;
            bufferDesc.canHaveTypedViews = false;
            bufferDesc.isAccelStructBuildInput = false;
            bufferDesc.isAccelStructStorage = false;
            bufferDesc.isConstantBuffer = false;
            bufferDesc.isDrawIndirectArgs = false;
            bufferDesc.isIndexBuffer = false;
            bufferDesc.isVertexBuffer = false;
            bufferDesc.isVirtual = false;
            bufferDesc.isConstantBuffer = false;
            bufferDesc.isVolatile = false;
            bufferDesc.canHaveUAVs = true;
            bufferDesc.cpuAccess = nvrhi::CpuAccessMode::None;
            bufferDesc.structStride = waveWorksResourceDesc.structStride;
            bufferDesc.byteSize = waveWorksResourceDesc.byteSize;
            bufferDesc.initialState = nvrhi::ResourceStates::ShaderResource;
            bufferDesc.keepInitialState = true;
            bufferDesc.debugName = waveWorksResourceDesc.name;

            const nvrhi::BufferHandle buffer = m_Device->createBuffer(bufferDesc);

            if (!buffer)
            {
                return fail("cannot create a buffer");
            }

            if (isPermanent)
                m_PermanentResources.push_back(buffer);
            else
                m_TransientResources.push_back(buffer);

        }
        else // it's a texture
        {
            const nvrhi::Format format = GetNvrhiFormat(waveWorksResourceDesc.format);

            if (format == nvrhi::Format::UNKNOWN)
            {
                return fail("a texture format is unknown or unsupported");
            }

            nvrhi::TextureDesc textureDesc;
            textureDesc.width = waveWorksResourceDesc.width;
            textureDesc.height = waveWorksResourceDesc.height;
            textureDesc.format = format;
            textureDesc.mipLevels = waveWorksResourceDesc.numMipLevels;
            textureDesc.dimension = nvrhi::TextureDimension::Texture2D;
            textureDesc.initialState = nvrhi::ResourceStates::ShaderResource;
            textureDesc.keepInitialState = true;
            textureDesc.isUAV = true;
            textureDesc.debugName = waveWorksResourceDesc.name;

            const nvrhi::TextureHandle texture = m_Device->createTexture(textureDesc);

            if (!texture)
            {
                return fail("cannot create a texture");
            }

            if (isPermanent)
                m_PermanentResources.push_back(texture);
            else
                m_TransientResources.push_back(texture);
        }
    }

    // The wind waves on the GPU compute their spectrum from Gauss noise, uploaded once; the CPU backend uses the library's copy
    if (m_SimulationType == WaveWorks::SimulationType::WIND_WAVES && simulationDesc.backend == WaveWorks::SimulationBackend::GPU)
    {
        WaveWorks::PrecalculatedGaussData gaussData = {};
        if (WaveWorks::GetGaussData(*m_SimulationLibrary, m_SimulationType, gaussData) != WaveWorks::Result::SUCCESS)
            return fail("cannot get the Gauss data");

        nvrhi::CommandListHandle commandList = m_Device->createCommandList();
        commandList->open();
        for (uint32_t i = 0; i < 4; i++)
        {
            const std::string name = "WaveWorks Gauss buffer for cascade #" + std::to_string(i);

            nvrhi::BufferDesc bufferDesc;
            bufferDesc.structStride = sizeof(WaveWorks::float2);
            bufferDesc.byteSize = gaussData.pGaussDataSize[i];
            bufferDesc.debugName = name;
            bufferDesc.initialState = nvrhi::ResourceStates::ShaderResource;
            bufferDesc.keepInitialState = true;

            inputsOutputs.inGaussBuffers[i] = m_Device->createBuffer(bufferDesc);
            if (!inputsOutputs.inGaussBuffers[i])
                return fail("cannot create a Gauss buffer");

            commandList->writeBuffer(inputsOutputs.inGaussBuffers[i], gaussData.pGaussData[i], gaussData.pGaussDataSize[i]);
        }
        commandList->close();
        m_Device->executeCommandList(commandList);
    }

    m_SimulationQuality = simulationDesc.quality;
    m_SimulationBackend = simulationDesc.backend;
    m_Initialized = true;
    return true;
}


void WaveWorksIntegration::Shutdown()
{
    DeleteResources();
    if (m_SimulationLibrary)
    {
        WaveWorks::DestroySimulationLibrary(*m_SimulationLibrary);
        m_SimulationLibrary = nullptr;
    }
    m_Initialized = false;
}

bool WaveWorksIntegration::IsAvailable() const
{
    return m_Initialized;
}

void WaveWorksIntegration::AddDisturbances(const WaveWorks::LocalWavesDisturbance* disturbances, uint32_t disturbanceNum)
{
    if (m_SimulationLibrary)
        WaveWorks::AddLocalWavesDisturbances(*m_SimulationLibrary, disturbances, disturbanceNum);
}

void WaveWorksIntegration::ResetSimulation()
{
    if (m_SimulationLibrary)
        WaveWorks::ResetSimulation(*m_SimulationLibrary, m_SimulationType);
}

void WaveWorksIntegration::RunCPUSimulation(nvrhi::ICommandList* commandList)
{
    const auto start = std::chrono::high_resolution_clock::now();

    const WaveWorks::CPUStageDesc* stageDescs = nullptr;
    uint32_t stageDescNum = 0;
    WaveWorks::GetCPUSimulationStages(*m_SimulationLibrary, stageDescs, stageDescNum);

    // The tasks of a stage run in parallel, a stage starts when the previous one is done
    for (uint32_t stageIndex = 0; stageIndex < stageDescNum; stageIndex++)
    {
        auto runTask = [this, stageIndex](uint32_t taskIndex) { WaveWorks::RunCPUSimulationTask(*m_SimulationLibrary, stageIndex, taskIndex); };

        if (m_ThreadPool)
            m_ThreadPool->ParallelFor(stageDescs[stageIndex].taskNum, runTask);
        else
        {
            for (uint32_t taskIndex = 0; taskIndex < stageDescs[stageIndex].taskNum; taskIndex++)
                runTask(taskIndex);
        }
    }

    m_CPUSimulationTime = std::chrono::duration<float, std::milli>(std::chrono::high_resolution_clock::now() - start).count();

    const WaveWorks::UploadDesc* uploadDescs = nullptr;
    uint32_t uploadDescNum = 0;
    if (WaveWorks::GetSimulationUploads(*m_SimulationLibrary, uploadDescs, uploadDescNum) != WaveWorks::Result::SUCCESS)
    {
        assert(!"WaveWorks::GetSimulationUploads failed");
        return;
    }

    // writeTexture copies the data into the command list, the library can overwrite it in the next step
    for (uint32_t uploadIndex = 0; uploadIndex < uploadDescNum; uploadIndex++)
    {
        const WaveWorks::UploadDesc& uploadDesc = uploadDescs[uploadIndex];
        const nvrhi::ResourceHandle& resource = (uploadDesc.type == WaveWorks::ResourceType::PERMANENT_POOL)
            ? m_PermanentResources[uploadDesc.indexInPool]
            : m_TransientResources[uploadDesc.indexInPool];

        commandList->beginMarker(uploadDesc.name);
        commandList->writeTexture(static_cast<nvrhi::ITexture*>(resource.Get()), uploadDesc.arraySlice, uploadDesc.mipLevel, uploadDesc.data, uploadDesc.rowPitch);
        commandList->endMarker();
    }
}

void WaveWorksIntegration::RunSimulation(
    nvrhi::ICommandList* commandList,
    const void* simulationSettings)
{
    if (!m_Initialized)
        return;

    if (simulationSettings)
    {
        WaveWorks::Result result = WaveWorks::SetSimulationSettings(*m_SimulationLibrary, m_SimulationType, simulationSettings);

        if (result == WaveWorks::Result::NEED_REALLOCATION)
        {
            const uint32_t quality = (m_SimulationType == WaveWorks::SimulationType::WIND_WAVES)
                ? (uint32_t)((const WaveWorks::WindWavesSimulationSettings*)simulationSettings)->simulationQuality
                : (uint32_t)((const WaveWorks::LocalWavesSimulationSettings*)simulationSettings)->simulationQuality;

            Shutdown();
            if (!Initialize({ m_SimulationType, quality, m_SimulationBackend }, simulationSettings))
                return;
        }
    }

    if (simulationSettings)
    {
        m_ReadbackNum = (m_SimulationType == WaveWorks::SimulationType::WIND_WAVES)
            ? ((const WaveWorks::WindWavesSimulationSettings*)simulationSettings)->readbackNum
            : ((const WaveWorks::LocalWavesSimulationSettings*)simulationSettings)->readbackNum;
    }

    if (m_ReadbackNum > 0)
    {
        if (m_ReadbackNum > m_ReadbackCapacity)
            CreateReadbackBuffers(m_ReadbackNum);

        // Positions that weren't set are read back at the origin
        if (m_ReadbackPositions.size() < m_ReadbackNum)
            m_ReadbackPositions.resize(m_ReadbackNum, WaveWorks::float2{ 0.0f, 0.0f });
        commandList->writeBuffer(inputsOutputs.inReadbackPositions, m_ReadbackPositions.data(), m_ReadbackNum * sizeof(WaveWorks::float2));
    }

    if (m_SimulationBackend == WaveWorks::SimulationBackend::CPU)
        RunCPUSimulation(commandList);

    const WaveWorks::DispatchDesc* dispatchDescs = nullptr;
    uint32_t dispatchDescNum = 0;
    WaveWorks::Result result = WaveWorks::GetSimulationDispatches(*m_SimulationLibrary, dispatchDescs, dispatchDescNum);

    if (result != WaveWorks::Result::SUCCESS)
    {
        assert(!"WaveWorks::GetComputeDispatches failed");
        return;
    }

    const WaveWorks::ImplementationDesc& implementationDesc = WaveWorks::GetImplementationDesc(*m_SimulationLibrary);

    for (uint32_t dispatchIndex = 0; dispatchIndex < dispatchDescNum; dispatchIndex++)
    {
        const WaveWorks::DispatchDesc& dispatchDesc = dispatchDescs[dispatchIndex];
        if (dispatchDesc.name)
        {
            commandList->beginMarker(dispatchDesc.name);
        }


        assert(m_ConstantBuffer);

        memcpy(m_constantBufferLocalCopy, dispatchDesc.constantBufferData, dispatchDesc.constantBufferDataSize);
        memset(m_constantBufferLocalCopy + dispatchDesc.constantBufferDataSize, 0, implementationDesc.constantBufferDesc.maxDataSize - dispatchDesc.constantBufferDataSize);

        commandList->writeBuffer(m_ConstantBuffer, m_constantBufferLocalCopy, implementationDesc.constantBufferDesc.maxDataSize);

        nvrhi::BindingSetDesc setDesc;
        setDesc.bindings.push_back(nvrhi::BindingSetItem::ConstantBuffer(implementationDesc.constantBufferDesc.registerIndex, m_ConstantBuffer));

        for (uint32_t samplerIndex = 0; samplerIndex < implementationDesc.staticSamplerNum; samplerIndex++)
        {
            const WaveWorks::StaticSamplerDesc& waveWorksStaticSampler = implementationDesc.staticSamplers[samplerIndex];

            assert(m_Samplers[samplerIndex]);
            setDesc.bindings.push_back(nvrhi::BindingSetItem::Sampler(waveWorksStaticSampler.registerIndex, m_Samplers[samplerIndex]));
        }

        const WaveWorks::PipelineDesc& waveWorksPipelineDesc = implementationDesc.pipelines[dispatchDesc.pipelineIndex];
        
        // The resources follow the descriptor ranges of the pipeline, one range after the other
        uint32_t resourceIndex = 0;
        for (uint32_t descriptorRangeIndex = 0; descriptorRangeIndex < waveWorksPipelineDesc.descriptorRangeNum; descriptorRangeIndex++)
        {
            const WaveWorks::DescriptorRangeDesc& waveWorksDescriptorRange = waveWorksPipelineDesc.descriptorRanges[descriptorRangeIndex];

            for (uint32_t descriptorOffset = 0; descriptorOffset < waveWorksDescriptorRange.descriptorNum; descriptorOffset++, resourceIndex++)
            {
                const WaveWorks::Resource& resource = dispatchDesc.resources[resourceIndex];
                assert(resource.stateNeeded == waveWorksDescriptorRange.descriptorType);

                nvrhi::ResourceHandle resourceHandle;
                switch (resource.type)
                {
                case WaveWorks::ResourceType::IN_GAUSS_BUFFER_CASCADE0:
                    resourceHandle = inputsOutputs.inGaussBuffers[0];
                    break;
                case WaveWorks::ResourceType::IN_GAUSS_BUFFER_CASCADE1:
                    resourceHandle = inputsOutputs.inGaussBuffers[1];
                    break;
                case WaveWorks::ResourceType::IN_GAUSS_BUFFER_CASCADE2:
                    resourceHandle = inputsOutputs.inGaussBuffers[2];
                    break;
                case WaveWorks::ResourceType::IN_GAUSS_BUFFER_CASCADE3:
                    resourceHandle = inputsOutputs.inGaussBuffers[3];
                    break;
                case WaveWorks::ResourceType::OUT_WIND_DISPLACEMENTS:
                case WaveWorks::ResourceType::OUT_LOCAL_DISPLACEMENTS:
                    resourceHandle = inputsOutputs.outDisplacements;
                    break;
                case WaveWorks::ResourceType::OUT_WIND_GRADIENTS:
                case WaveWorks::ResourceType::OUT_LOCAL_GRADIENTS:
                    resourceHandle = inputsOutputs.outGradients;
                    break;
                case WaveWorks::ResourceType::OUT_WIND_MOMENTS:
                    resourceHandle = inputsOutputs.outMoments;
                    break;
                case WaveWorks::ResourceType::IN_WIND_READBACK_POSITIONS:
                case WaveWorks::ResourceType::IN_LOCAL_READBACK_POSITIONS:
                    resourceHandle = inputsOutputs.inReadbackPositions;
                    break;
                case WaveWorks::ResourceType::OUT_WIND_READBACK_RESULTS:
                case WaveWorks::ResourceType::OUT_LOCAL_READBACK_RESULTS:
                    resourceHandle = inputsOutputs.outReadbackResults;
                    break;
                case WaveWorks::ResourceType::TRANSIENT_POOL:
                    resourceHandle = m_TransientResources[resource.indexInPool];
                    break;
                case WaveWorks::ResourceType::PERMANENT_POOL:
                    resourceHandle = m_PermanentResources[resource.indexInPool];
                    break;
                default:
                    assert(!"Unavailable resource type");
                    break;
                }

                nvrhi::BindingSetItem setItem = nvrhi::BindingSetItem::None();
                setItem.resourceHandle = resourceHandle;
                setItem.slot = waveWorksDescriptorRange.baseRegisterIndex + descriptorOffset;

                nvrhi::TextureSubresourceSet subresources = nvrhi::AllSubresources;

                switch (waveWorksDescriptorRange.descriptorType)
                {
                case WaveWorks::DescriptorType::TEXTURE:
                    setItem.type = nvrhi::ResourceType::Texture_SRV;
                    subresources.baseMipLevel = resource.baseMipLevel;
                    subresources.numMipLevels = resource.numMipLevels;
                    subresources.baseArraySlice = resource.baseArraySlice;
                    subresources.numArraySlices = resource.numArraySlices;
                    setItem.subresources = subresources;
                    break;
                case WaveWorks::DescriptorType::STORAGE_TEXTURE:
                    setItem.type = nvrhi::ResourceType::Texture_UAV;
                    subresources.baseMipLevel = resource.baseMipLevel;
                    subresources.numMipLevels = resource.numMipLevels;
                    subresources.baseArraySlice = resource.baseArraySlice;
                    subresources.numArraySlices = resource.numArraySlices;
                    setItem.subresources = subresources;
                    break;
                case WaveWorks::DescriptorType::STRUCTURED_BUFFER:
                    setItem.type = nvrhi::ResourceType::StructuredBuffer_SRV;
                    setItem.range = nvrhi::EntireBuffer;
                    break;
                case WaveWorks::DescriptorType::STORAGE_STRUCTURED_BUFFER:
                    setItem.type = nvrhi::ResourceType::StructuredBuffer_UAV;
                    setItem.range = nvrhi::EntireBuffer;
                    break;
                default:
                    assert(!"Unavailable descriptor type");
                }
                setDesc.bindings.push_back(setItem);
            }
        }

        const SimulationPipeline& pipeline = m_Pipelines[dispatchDesc.pipelineIndex];

        nvrhi::BindingSetHandle bindingSet = m_BindingCache.GetOrCreateBindingSet(setDesc, pipeline.BindingLayout);

        nvrhi::ComputeState state;
        state.bindings = { bindingSet };
        state.pipeline = pipeline.Pipeline;
        commandList->setComputeState(state);

        commandList->dispatch(dispatchDesc.numGroupsX, dispatchDesc.numGroupsY, dispatchDesc.numGroupsZ);

        if (dispatchDesc.name)
        {
            commandList->endMarker();
        }
    }

    if (m_ReadbackNum > 0)
    {
        ReadbackSlot& slot = m_ReadbackSlots[m_ReadbackWriteNum % kReadbackSlotNum];
        commandList->copyBuffer(slot.staging, 0, inputsOutputs.outReadbackResults, 0, m_ReadbackNum * sizeof(WaveWorks::float4));
        slot.positions.assign(m_ReadbackPositions.begin(), m_ReadbackPositions.begin() + m_ReadbackNum);
        slot.runIndex = m_RunNum;
        m_ReadbackWriteNum++;
    }
    m_RunNum++;
}


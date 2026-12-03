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


#include "ocean_renderer.h"
#include "test_util.h"

#include <algorithm>
#include <cmath>

#if USE_VK
	#include <Shaders/bytecode/OceanSurfaceVS_vk.h>
	#include <Shaders/bytecode/OceanSurfaceHS_vk.h>
	#include <Shaders/bytecode/OceanSurfaceDS_vk.h>
	#include <Shaders/bytecode/OceanSurfacePS_vk.h>
	#include <Shaders/bytecode/MarkerVS_vk.h>
	#include <Shaders/bytecode/MarkerPS_vk.h>
#else
	#include <Shaders/bytecode/OceanSurfaceVS_dx.h>
	#include <Shaders/bytecode/OceanSurfaceHS_dx.h>
	#include <Shaders/bytecode/OceanSurfaceDS_dx.h>
	#include <Shaders/bytecode/OceanSurfacePS_dx.h>
	#include <Shaders/bytecode/MarkerVS_dx.h>
	#include <Shaders/bytecode/MarkerPS_dx.h>
#endif // USE_VK


struct OCEAN_VS_HS_DS_CBUFFER
{
	float4x4 g_matViewProj;

	WaveWorks::float3   g_eyePos;
	float               g_meanOceanLevel;

	float               g_useDiamondPattern;
	float               g_dynamicTesselationAmount;
	float               g_staticTesselationOffset;
	float               g_cascade0UVScale;
	
	float               g_cascade1UVScale;
	float               g_cascade2UVScale;
	float               g_cascade3UVScale;
	float               g_cascade0UVOffset;
	
	float               g_cascade1UVOffset;
	float               g_cascade2UVOffset;
	float               g_cascade3UVOffset;
	float               g_UVWarpingAmplitude;
	
	float               g_UVWarpingFrequency;
	float               g_localWavesSimulationDomainWorldspaceSize;
	WaveWorks::float2   g_localWavesSimulationDomainWorldspaceCenter;
};

struct OCEAN_PS_CBUFFER
{
	float g_cascadeToCascadeScale;
	float g_windWavesTextureSizeInTexels;
	float g_UVWarpingAmplitude;
	float g_UVWarpingFrequency;

	float g_windWavesFoamWhitecapsThreshold;
	float g_beckmannRoughness;
	float g_showCascades;
	float g_sunIntensity;

	WaveWorks::float3 g_sunDirection;
	float g_useMicrofacetFresnel;

	WaveWorks::float3 g_eyePos;
	float g_useMicrofacetSpecular;
	
	float g_useMicrofacetReflection;
    float g_sunSize; 
	float g_localWavesTextureSizeInTexels;
	float g_localWavesFoamWhitecapsThreshold;

	float g_waveAmplitudeInverse; // 1 / typical crest height above the mean level, in 1/m
	float g_skyLightScale;
	WaveWorks::float2 pad2;

	WaveWorks::float3 g_waterBodyReflectance;
	float pad3;
	WaveWorks::float3 g_waterCrestTransmittance;
	float pad4;
	WaveWorks::float3 g_waterBubbleTransmittance;
	float pad5;
};

// The water body used to be lit by the sky color around the sun only. This scale makes the sky light
// as bright in the default scene (sun at 20 degrees, atmosphere model), so that its look stays the same
constexpr float kSkyLightScale = 15.0f;

struct WaterOptics
{
	WaveWorks::float3 bodyReflectance;     // pi * remote sensing reflectance: diffuse light leaving the water body under a uniform sky
	WaveWorks::float3 crestTransmittance;  // along the light path through a backlit wave
	WaveWorks::float3 bubbleTransmittance; // down to the foam bubbles under the surface and back up
	float visibility;                      // Secchi depth, in meters
};

// Water colors from the optical properties of the water at 3 wavelengths standing for red, green and blue. Pure water is
// clear arctic water at turbidity 0; suspended particles, which scatter light, and dissolved organic matter and detritus,
// which absorb it, grow with turbidity up to a turbid river at 1, where the particles are mostly sediments
static WaterOptics CalculateWaterOptics(float turbidity)
{
	constexpr float kWavelengths[3] = { 610.0f, 550.0f, 465.0f };          // in nm, near the dominant wavelengths of the sRGB primaries
	constexpr float kPureWaterAbsorption[3] = { 0.2644f, 0.0565f, 0.0102f }; // Pope and Fry 1997, in 1/m
	constexpr float kParticleBackscatterRatio = 0.018f;                     // Petzold's average
	constexpr float kOrganicAbsorptionSlope = 0.0145f;                      // of the exponential falloff from 440 nm, in 1/nm
	constexpr float kMineralAbsorptionShape[3] = { 0.05f, 0.7f, 1.0f };     // iron oxides absorb blue and green, hardly red
	constexpr float kMineralAbsorptionRatio = 0.03f;                        // at 465 nm, to the particle scattering at 550 nm
	constexpr float kCrestLightPath = 8.0f;                                 // in meters
	constexpr float kBubbleDepth = 0.5f;                                    // bubbles spread evenly down to it, in meters

	// Particles and organic matter grow 2000 times over the turbidity range, on a log scale, and the sediment share of the
	// particles with them
	const float growth = powf(2000.0f, std::clamp(turbidity, 0.0f, 1.0f));
	const float particleScattering550 = 0.01f * growth; // in 1/m
	const float organicAbsorption440 = 0.002f * growth; // in 1/m
	const float mineralAbsorption465 = kMineralAbsorptionRatio * (growth / 2000.0f) * particleScattering550; // in 1/m

	float body[3], crest[3], bubbles[3];
	float visibility = 0.0f;
	for (int i = 0; i < 3; i++)
	{
		const float wavelength = kWavelengths[i];
		const float waterScattering = 0.00288f * powf(wavelength / 500.0f, -4.32f); // Morel 1974, half of it backwards
		const float particleScattering = particleScattering550 * 550.0f / wavelength;
		const float absorption = kPureWaterAbsorption[i] + organicAbsorption440 * expf(-kOrganicAbsorptionSlope * (wavelength - 440.0f)) +
			mineralAbsorption465 * kMineralAbsorptionShape[i];
		const float backscattering = 0.5f * waterScattering + kParticleBackscatterRatio * particleScattering;

		// Remote sensing reflectance under the surface (Gordon et al. 1988), then above it (Lee et al. 2002)
		const float u = backscattering / (absorption + backscattering);
		const float rrsBelow = 0.0949f * u + 0.0794f * u * u;
		body[i] = 3.14159265f * 0.52f * rrsBelow / (1.0f - 1.7f * rrsBelow);

		// Diffuse attenuation of the light under the surface, for a mean cosine of 0.8
		const float attenuation = (absorption + backscattering) / 0.8f;
		crest[i] = expf(-attenuation * kCrestLightPath);
		// Light going down to the bubbles and back up, averaged over their depths
		const float bubbleAttenuation = 2.0f * attenuation * kBubbleDepth;
		bubbles[i] = (1.0f - expf(-bubbleAttenuation)) / bubbleAttenuation;

		// Secchi depth (Tyler 1968), in the clearest band
		visibility = std::max(visibility, 8.7f / (absorption + waterScattering + particleScattering + attenuation));
	}

	WaterOptics optics;
	optics.bodyReflectance = { body[0], body[1], body[2] };
	optics.crestTransmittance = { crest[0], crest[1], crest[2] };
	optics.bubbleTransmittance = { bubbles[0], bubbles[1], bubbles[2] };
	optics.visibility = visibility;
	return optics;
}

struct OCEAN_VS_CBUFFER_PERINSTANCE_ENTRY
{
	WaveWorks::float2 g_patchWorldspaceOrigin;
	float g_patchWorldspaceScale;
	float g_patchMorphConstantAndSign;
};

struct MARKER_VS_CBUFFER
{
	float4x4 g_matViewProj;
};

uint32_t getNumMipLevels(uint32_t const squareTextureSize)
{
	uint32_t mipLevels = 1;
	uint32_t texSize = squareTextureSize;
	while (texSize > 1)
	{
		mipLevels++;
		texSize /= 2;
	}
	return mipLevels;
}

bool OceanRenderer::Init()
{

	// Creating wind waves simulation
	threadPool = std::make_unique<ThreadPool>();
	m_pState->iCPUThreadNum = (int)threadPool->GetThreadNum();
	windWavesIntegration = std::make_unique<WaveWorksIntegration>(m_pDevice, WaveWorks::SimulationType::WIND_WAVES, threadPool.get());
	if (!windWavesIntegration->Initialize(getWindWavesSimulationDesc(), (void*)(&m_pState->windWavesSettings)))
		return false;

	// Creating local waves simulation
	localWavesIntegration = std::make_unique<WaveWorksIntegration>(m_pDevice, WaveWorks::SimulationType::LOCAL_WAVES);
	if (!localWavesIntegration->Initialize({ WaveWorks::SimulationType::LOCAL_WAVES, (uint32_t)m_pState->localWavesSettings.simulationQuality },
		&m_pState->localWavesSettings))
		return false;

	nvrhi::CommandListParameters cmdListParams;
	m_hCommandList = m_pDevice->createCommandList(cmdListParams);
	m_hCommandList->open();

	// Creating depth buffer 
	// it is created already if BackBufferResized was called, so destroying it first then
	if (m_pState->hDepthBufferTexture != nullptr)
	{
		m_pState->hDepthBufferTexture = nullptr;
	}
	nvrhi::TextureDesc td;
	td.keepInitialState = true;
	td.width = m_backBufferWidth;
	td.height = m_backBufferHeight;
	td.sampleCount = m_sampleCount;
	td.debugName = "Depth buffer created in OceanRenderer::Init()";
	td.format = nvrhi::Format::D24S8;
	td.isRenderTarget = true;
	td.clearValue = nvrhi::Color(1.0f, 0, 0, 0);
	td.useClearValue = true;
	td.isTypeless = true; // Depth resources must be declared typeless in NVRHI
	td.initialState = nvrhi::ResourceStates::DepthWrite;
	m_pState->hDepthBufferTexture = m_pDevice->createTexture(td);

	// Initializing frame buffer #0
	td.debugName = "proxy color target";
	td.initialState = nvrhi::ResourceStates::RenderTarget;
#if USE_VK
	td.format = nvrhi::Format::BGRA8_UNORM;
#else
	td.format = nvrhi::Format::RGBA8_UNORM;
#endif
	m_hInitTimeRenderTargetTexture = m_pDevice->createTexture(td);
	nvrhi::FramebufferDesc fbDesc;
	fbDesc.addColorAttachment(m_hInitTimeRenderTargetTexture);
	fbDesc.setDepthAttachment(m_pState->hDepthBufferTexture);
	m_hInitTimeFB = m_pDevice->createFramebuffer(fbDesc);


	// Loading shaders
#if USE_VK
	auto VSOceanBinary = OceanSurfaceVS_bytecode_vk;
	auto VSOceanBinarySize = sizeof(OceanSurfaceVS_bytecode_vk);
	auto HSOceanBinary = OceanSurfaceHS_bytecode_vk;
	auto HSOceanBinarySize = sizeof(OceanSurfaceHS_bytecode_vk);
	auto DSOceanBinary = OceanSurfaceDS_bytecode_vk;
	auto DSOceanBinarySize = sizeof(OceanSurfaceDS_bytecode_vk);
	auto PSOceanBinary = OceanSurfacePS_bytecode_vk;
	auto PSOceanBinarySize = sizeof(OceanSurfacePS_bytecode_vk);

	auto VSOceanMarkerBinary = MarkerVS_bytecode_vk;
	auto VSOceanMarkerBinarySize = sizeof(MarkerVS_bytecode_vk);
	auto PSOceanMarkerBinary = MarkerPS_bytecode_vk;
	auto PSOceanMarkerBinarySize = sizeof(MarkerPS_bytecode_vk);
#else 
	auto VSOceanBinary = OceanSurfaceVS_bytecode_dx;
	auto VSOceanBinarySize = sizeof(OceanSurfaceVS_bytecode_dx);
	auto HSOceanBinary = OceanSurfaceHS_bytecode_dx;
	auto HSOceanBinarySize = sizeof(OceanSurfaceHS_bytecode_dx);
	auto DSOceanBinary = OceanSurfaceDS_bytecode_dx;
	auto DSOceanBinarySize = sizeof(OceanSurfaceDS_bytecode_dx);
	auto PSOceanBinary = OceanSurfacePS_bytecode_dx;
	auto PSOceanBinarySize = sizeof(OceanSurfacePS_bytecode_dx);

	auto VSOceanMarkerBinary = MarkerVS_bytecode_dx;
	auto VSOceanMarkerBinarySize = sizeof(MarkerVS_bytecode_dx);
	auto PSOceanMarkerBinary = MarkerPS_bytecode_dx;
	auto PSOceanMarkerBinarySize = sizeof(MarkerPS_bytecode_dx);
#endif 


	// Creating shaders
	m_hOceanSurfaceVS = m_pDevice->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Vertex), VSOceanBinary, VSOceanBinarySize);
	if (m_hOceanSurfaceVS == nullptr) return false;

	m_hOceanSurfaceHS = m_pDevice->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Hull), HSOceanBinary, HSOceanBinarySize);
	if (m_hOceanSurfaceHS == nullptr) return false;

	m_hOceanSurfaceDS = m_pDevice->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Domain), DSOceanBinary, DSOceanBinarySize);
	if (m_hOceanSurfaceDS == nullptr) return false;

	m_hOceanSurfacePS = m_pDevice->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Pixel), PSOceanBinary, PSOceanBinarySize);
	if (m_hOceanSurfacePS == nullptr) return false;

	m_hMarkerVS = m_pDevice->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Vertex), VSOceanMarkerBinary, VSOceanMarkerBinarySize);
	if (m_hMarkerVS == nullptr) return false;

	m_hMarkerPS = m_pDevice->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Pixel), PSOceanMarkerBinary, PSOceanMarkerBinarySize);
	if (m_hMarkerPS == nullptr) return false;


	// Creating input layout for ocean surface rendering 
	nvrhi::VertexAttributeDesc oceanSurceaceLayoutDesc[] = {
		{ "POSITION", nvrhi::Format::RG32_FLOAT, 1, 0, 0, 8, false },
	};

	m_hOceanSurfaceLayout = m_pDevice->createInputLayout(oceanSurceaceLayoutDesc, 1, m_hOceanSurfaceVS);
	
	
	// Creating ocean surface vertex and index buffers
	uint32_t numVertices = 0;
	uint32_t numIndices = 0;
	WaveWorks::float2* pVertexData = nullptr;
	uint32_t* pIndexData = nullptr;
	std::vector<WaveWorks::float2> oceanVertices;
	std::vector<uint32_t> oceanIndices;

	m_pState->pOceanQuadtree->getGeometryData(&numVertices, &pVertexData, &numIndices, &pIndexData);

	oceanVertices.assign(pVertexData, pVertexData + numVertices);
	oceanIndices.assign(pIndexData, pIndexData + numIndices);

	nvrhi::BufferDesc bd;
	bd.byteSize = numVertices * sizeof(WaveWorks::float2);
	bd.isVertexBuffer = true;
	bd.isIndexBuffer = false;
	bd.initialState = nvrhi::ResourceStates::VertexBuffer;
	bd.keepInitialState = true;
	m_hOceanSurfaceVB = m_pDevice->createBuffer(bd);
	m_hCommandList->writeBuffer(m_hOceanSurfaceVB, oceanVertices.data(), bd.byteSize);

	bd.byteSize = numIndices * sizeof(uint32_t);
	bd.isVertexBuffer = false;
	bd.isIndexBuffer = true;
	bd.initialState = nvrhi::ResourceStates::IndexBuffer;
	bd.keepInitialState = true;
	m_hOceanSurfaceIB = m_pDevice->createBuffer(bd);
	m_hCommandList->writeBuffer(m_hOceanSurfaceIB, oceanIndices.data(), bd.byteSize);

	// Creating textures
	std::filesystem::path mediaFolder = GetMediaFolder();
	m_hFoamIntensityTexture = CreateTextureFromFile(m_pDevice, m_hCommandList, (mediaFolder / "foam_intensity.dds").generic_string().c_str());
	m_hFoamBubblesTexture = CreateTextureFromFile(m_pDevice, m_hCommandList, (mediaFolder / "foam_bubbles.dds").generic_string().c_str());
	m_hWindGustsTexture = CreateTextureFromFile(m_pDevice, m_hCommandList, (mediaFolder / "wind_gusts.dds").generic_string().c_str());

	if (m_hFoamIntensityTexture == nullptr) return false;
	if (m_hFoamBubblesTexture == nullptr) return false;
	if (m_hWindGustsTexture == nullptr) return false;

	// Creating samplers
	nvrhi::SamplerDesc samplerDesc;
	samplerDesc.magFilter = true;
	samplerDesc.minFilter = true;
	samplerDesc.mipFilter = true;
	samplerDesc.addressU = nvrhi::SamplerAddressMode::Wrap;
	samplerDesc.addressV = nvrhi::SamplerAddressMode::Wrap;
	samplerDesc.addressW = nvrhi::SamplerAddressMode::Wrap;
	m_hBilinearSampler = m_pDevice->createSampler(samplerDesc);

	samplerDesc.maxAnisotropy = 4.0f;
	m_hAnisotropicSampler = m_pDevice->createSampler(samplerDesc);

	samplerDesc.maxAnisotropy = 1.0f;
	samplerDesc.addressU = nvrhi::SamplerAddressMode::Clamp;
	samplerDesc.addressV = nvrhi::SamplerAddressMode::Clamp;
	samplerDesc.addressW = nvrhi::SamplerAddressMode::Clamp;
	m_hBilinearClampToEdgeSampler = m_pDevice->createSampler(samplerDesc);
	
	// Creating constant buffer for vertex/domain shader
	nvrhi::BufferDesc cbDesc;
	cbDesc.byteSize = sizeof(OCEAN_VS_HS_DS_CBUFFER);
	cbDesc.debugName = "Ocean VS/HS/DS CB";
	cbDesc.isConstantBuffer = true;
	cbDesc.isVolatile = false;
	cbDesc.initialState = nvrhi::ResourceStates::ConstantBuffer;
	cbDesc.keepInitialState = true;
	m_hOceanSurfaceVSHSDSCB = m_pDevice->createBuffer(cbDesc);

	// Creating constant buffer for pixel shader
	cbDesc.byteSize = sizeof(OCEAN_PS_CBUFFER);
	cbDesc.debugName = "Ocean PS CB";
	cbDesc.isConstantBuffer = true;
	cbDesc.isVolatile = false;
	cbDesc.initialState = nvrhi::ResourceStates::ConstantBuffer;
	cbDesc.keepInitialState = true;
	m_hOceanSurfacePSCB = m_pDevice->createBuffer(cbDesc);

	// Creating perinstance constant buffer for vertex shader
	cbDesc.byteSize = 4096 * sizeof(OCEAN_VS_CBUFFER_PERINSTANCE_ENTRY); // 64KB or 4096*4 floats is maximum amout of data allowed for constant buffers
	cbDesc.debugName = "Ocean VS per instance CB";
	cbDesc.isConstantBuffer = true;
	cbDesc.isVolatile = true;
	cbDesc.maxVersions = 32;
	m_hOceanSurfacePerInstanceCB = m_pDevice->createBuffer(cbDesc);

	// Creating ocean draw call state members
	
	nvrhi::BlendState blendState;
	blendState.targets[0].blendEnable = false;

	nvrhi::RasterState rasterState;
	rasterState.fillMode = nvrhi::RasterFillMode::Solid;
	rasterState.cullMode = nvrhi::RasterCullMode::Front;
	rasterState.scissorEnable = false;
	rasterState.depthClipEnable = true;

	nvrhi::DepthStencilState depthStencilState;
	depthStencilState.depthTestEnable = true;
	depthStencilState.depthWriteEnable = true;
	depthStencilState.depthFunc = nvrhi::ComparisonFunc::LessOrEqual;
	depthStencilState.stencilEnable = false;


	nvrhi::RenderState renderState;
	renderState.blendState = blendState;
	renderState.depthStencilState = depthStencilState;
	renderState.rasterState = rasterState;

	nvrhi::BindingLayoutDesc blDesc;

	// Vertex stage layout and bindings
	blDesc.visibility = nvrhi::ShaderType::All;
	blDesc.bindings = { nvrhi::BindingLayoutItem::VolatileConstantBuffer(0),
						nvrhi::BindingLayoutItem::ConstantBuffer(1),
						nvrhi::BindingLayoutItem::ConstantBuffer(2),
						nvrhi::BindingLayoutItem::Sampler(0),
						nvrhi::BindingLayoutItem::Sampler(1),
						nvrhi::BindingLayoutItem::Sampler(2),
						nvrhi::BindingLayoutItem::Texture_SRV(0),
						nvrhi::BindingLayoutItem::Texture_SRV(1),
						nvrhi::BindingLayoutItem::Texture_SRV(2),
						nvrhi::BindingLayoutItem::Texture_SRV(3),
						nvrhi::BindingLayoutItem::Texture_SRV(4),
						nvrhi::BindingLayoutItem::Texture_SRV(5),
						nvrhi::BindingLayoutItem::Texture_SRV(6),
						nvrhi::BindingLayoutItem::Texture_SRV(7),
						nvrhi::BindingLayoutItem::Texture_SRV(8) };
						
	m_hOceanSurfaceBindingLayout = m_pDevice->createBindingLayout(blDesc);

	createOceanSurfaceBindingSet();

	nvrhi::GraphicsPipelineDesc psoDesc;
	psoDesc.VS = m_hOceanSurfaceVS;
	psoDesc.HS = m_hOceanSurfaceHS;
	psoDesc.DS = m_hOceanSurfaceDS;
	psoDesc.PS = m_hOceanSurfacePS;
	psoDesc.primType = nvrhi::PrimitiveType::PatchList;
	psoDesc.patchControlPoints = 3;
	psoDesc.bindingLayouts = { m_hOceanSurfaceBindingLayout };
								
	psoDesc.inputLayout = m_hOceanSurfaceLayout;
	psoDesc.renderState = renderState;
	psoDesc.renderState.rasterState.fillMode = nvrhi::RasterFillMode::Solid;
	m_hOceanSurfaceSolidPSO = m_pDevice->createGraphicsPipeline(psoDesc, m_hInitTimeFB->getFramebufferInfo());

	psoDesc.renderState.rasterState.fillMode = nvrhi::RasterFillMode::Line;
	m_hOceanSurfaceWireframePSO = m_pDevice->createGraphicsPipeline(psoDesc, m_hInitTimeFB->getFramebufferInfo());

	// Creating marker resources: a marker is an upside down pyramid with its tip at the water surface point read back
	const float markerVertices[20] = {  0.0f, 0.0f, 0.0f, 1.0f,
										0.5f,-0.5f, 1.0f, 1.0f,
										0.5f, 0.5f, 1.0f, 1.0f,
									   -0.5f, 0.5f, 1.0f, 1.0f,
									   -0.5f,-0.5f, 1.0f, 1.0f };
	const uint32_t markerIndices[12] = { 0, 1, 2,
										 0, 2, 3,
										 0, 3, 4,
										 0, 4, 1 };

	nvrhi::VertexAttributeDesc markerLayoutDesc[] = {
		{ "POSITION", nvrhi::Format::RGBA32_FLOAT, 1, 0, 0, 16, false },
		{ "PERINSTANCEDATA", nvrhi::Format::RGBA32_FLOAT, 1, 1, 0, 16, true },
	};
	m_hMarkerLayout = m_pDevice->createInputLayout(markerLayoutDesc, 2, m_hMarkerVS);

	nvrhi::BufferDesc markerBufferDesc;
	markerBufferDesc.byteSize = sizeof(markerVertices);
	markerBufferDesc.isVertexBuffer = true;
	markerBufferDesc.initialState = nvrhi::ResourceStates::VertexBuffer;
	markerBufferDesc.keepInitialState = true;
	markerBufferDesc.debugName = "Marker VB";
	m_hMarkerVB = m_pDevice->createBuffer(markerBufferDesc);
	m_hCommandList->writeBuffer(m_hMarkerVB, markerVertices, sizeof(markerVertices));

	markerBufferDesc.byteSize = NumMarkers * sizeof(WaveWorks::float4);
	markerBufferDesc.debugName = "Marker instances";
	m_hMarkerInstanceBuffer = m_pDevice->createBuffer(markerBufferDesc);

	markerBufferDesc.byteSize = sizeof(markerIndices);
	markerBufferDesc.isVertexBuffer = false;
	markerBufferDesc.isIndexBuffer = true;
	markerBufferDesc.initialState = nvrhi::ResourceStates::IndexBuffer;
	markerBufferDesc.debugName = "Marker IB";
	m_hMarkerIB = m_pDevice->createBuffer(markerBufferDesc);
	m_hCommandList->writeBuffer(m_hMarkerIB, markerIndices, sizeof(markerIndices));

	cbDesc.byteSize = sizeof(MARKER_VS_CBUFFER);
	cbDesc.debugName = "Marker VS CB";
	cbDesc.isConstantBuffer = true;
	cbDesc.isVolatile = true;
	cbDesc.maxVersions = 16;
	m_hMarkerVSCB = m_pDevice->createBuffer(cbDesc);

	nvrhi::BindingLayoutDesc markerBindingLayoutDesc;
	markerBindingLayoutDesc.visibility = nvrhi::ShaderType::Vertex;
	markerBindingLayoutDesc.bindings = { nvrhi::BindingLayoutItem::VolatileConstantBuffer(0) };
	m_hMarkerBindingLayout = m_pDevice->createBindingLayout(markerBindingLayoutDesc);

	nvrhi::BindingSetDesc markerBindingSetDesc;
	markerBindingSetDesc.bindings = { nvrhi::BindingSetItem::ConstantBuffer(0, m_hMarkerVSCB) };
	m_hMarkerBindings = m_pDevice->createBindingSet(markerBindingSetDesc, m_hMarkerBindingLayout);

	nvrhi::GraphicsPipelineDesc markerPSODesc;
	markerPSODesc.VS = m_hMarkerVS;
	markerPSODesc.PS = m_hMarkerPS;
	markerPSODesc.primType = nvrhi::PrimitiveType::TriangleList;
	markerPSODesc.bindingLayouts = { m_hMarkerBindingLayout };
	markerPSODesc.inputLayout = m_hMarkerLayout;
	markerPSODesc.renderState = renderState;
	markerPSODesc.renderState.rasterState.cullMode = nvrhi::RasterCullMode::None;
	m_hMarkerPSO = m_pDevice->createGraphicsPipeline(markerPSODesc, m_hInitTimeFB->getFramebufferInfo());
	
	m_hCommandList->commitBarriers();
	m_hCommandList->close();
	m_pDevice->executeCommandList(m_hCommandList);
	

	return true;
}

void OceanRenderer::BackBufferResizing() 
{
	m_hFBs.clear();
	m_pState->hDepthBufferTexture = nullptr;
}
void OceanRenderer::BackBufferResized(const uint32_t width, const uint32_t height, const uint32_t sampleCount)
{
	m_backBufferWidth = width;
	m_backBufferHeight = height;
	m_sampleCount = sampleCount;
	
	if (m_pDevice == nullptr) return;
	if (m_pState == nullptr) return;

	m_pDevice->waitForIdle();

	updateCameraProjection();
	m_needToRecreatePSOs = true;
}

WaveWorks::SimulationDesc OceanRenderer::getWindWavesSimulationDesc() const
{
	return { WaveWorks::SimulationType::WIND_WAVES, (uint32_t)m_pState->windWavesSettings.simulationQuality,
		m_pState->bSimulateWindWavesOnCPU ? WaveWorks::SimulationBackend::CPU : WaveWorks::SimulationBackend::GPU };
}

void OceanRenderer::updateCameraProjection()
{
	float aspectRatio = (float)m_backBufferWidth / (float)m_backBufferHeight;
	m_pState->Camera.SetProjection(3.14f/3.0f, aspectRatio, m_pState->fCameraClipNear, m_pState->fCameraClipFar);
}

void OceanRenderer::Render(nvrhi::ITexture* renderTarget, uint32_t swapChainIndex)
{
	m_hCommandList->open();
	nvrhi::FramebufferHandle FB = getFramebuffer(renderTarget, swapChainIndex);

	// Clearing depth/color RTs
	m_hCommandList->clearTextureFloat(renderTarget, nvrhi::TextureSubresourceSet(0, 1, 0, 1), nvrhi::Color(0.8f, 0.9f, 1.0f, 1.0f));
	m_hCommandList->clearDepthStencilTexture(m_pState->hDepthBufferTexture, nvrhi::TextureSubresourceSet(0, 1, 0, 1), true, 1.0f, true, 0);

	// Reading the water surface back on the marker grid
	const bool readbacks = m_pState->iReadbackMode > 0;
	if (readbacks)
		setReadbackPositions();
	// Without iterations, a readback returns the displacement of the water particle that starts at the position;
	// with them, of the particle that ends up above the position
	const uint32_t readbackIterations = m_pState->bReadbackLateralDisplacements ? 0 : 4;
	// With the CPU backend, the markers read the wind waves on the CPU instead, see updateMarkers
	m_pState->windWavesSettings.readbackNum = (readbacks && !m_pState->bSimulateWindWavesOnCPU) ? NumMarkers : 0;
	m_pState->windWavesSettings.readbackIterations = readbackIterations;
	m_pState->localWavesSettings.readbackNum = readbacks ? NumMarkers : 0;
	m_pState->localWavesSettings.readbackIterations = readbackIterations;

	// Running WaveWorks simulation
	if (m_pState->bSimulateWater)
	{
		// The backend is chosen when the simulation is created
		const WaveWorks::SimulationDesc windWavesDesc = getWindWavesSimulationDesc();
		if (windWavesIntegration->GetSimulationBackend() != windWavesDesc.backend)
		{
			windWavesIntegration->Shutdown();
			windWavesIntegration->Initialize(windWavesDesc, (void*)(&m_pState->windWavesSettings));
			m_pState->fWindWavesCPUTime = 0.0f;
		}

		m_pState->windWavesSettings.globalTime = m_pState->dTotalTime;
		m_pState->windWavesSettings.elapsedTime = m_pState->fElapsedTime;
		windWavesIntegration->RunSimulation(m_hCommandList, (void*)(&m_pState->windWavesSettings));

		// Smoothed, the time of a single step varies a lot
		if (windWavesDesc.backend == WaveWorks::SimulationBackend::CPU)
		{
			const float stepTime = windWavesIntegration->GetCPUSimulationTime();
			m_pState->fWindWavesCPUTime = (m_pState->fWindWavesCPUTime > 0.0f) ? 0.95f * m_pState->fWindWavesCPUTime + 0.05f * stepTime : stepTime;
		}
	}

	// The local waves run at least once, which clears their outputs to water at rest when they start disabled
	if ((m_pState->bSimulateWater && m_pState->bSimulateLocalWaves) || !m_localWavesSimulated)
	{
		m_pState->localWavesSettings.deltaTime = m_pState->fElapsedTime;
		localWavesIntegration->RunSimulation(m_hCommandList, &m_pState->localWavesSettings);
		m_localWavesSimulated = true;
	}

	if (readbacks)
	{
		// Synchronous readbacks submit the simulation and wait for its results, so that the markers show this frame's surface
		if (m_pState->iReadbackMode == 2 && m_pState->bSimulateWater)
		{
			m_hCommandList->close();
			m_pDevice->executeCommandList(m_hCommandList);
			m_hCommandList->open();
		}
		updateMarkers();
	}

	// Rebinding resources if needed
	if (m_pState->bNeedToUpdateQuadtreeProperties)
	{
		m_pState->pOceanQuadtree->reinit(m_pState->oceanQuadtreeParameters);
		RebindOceanResources();
		m_pState->bNeedToUpdateQuadtreeProperties = false;
	}
	
	// WaveWorks outputs are reallocated in RunSimulation when the simulation quality changes,
	// which is deferred until the simulation runs again if it is paused. After a failed reallocation the water isn't drawn
	const bool simulationsAvailable = windWavesIntegration->IsAvailable() && localWavesIntegration->IsAvailable();
	if (simulationsAvailable && (m_pBoundWindWavesDisplacements != windWavesIntegration->inputsOutputs.outDisplacements ||
		m_pBoundLocalWavesDisplacements != localWavesIntegration->inputsOutputs.outDisplacements))
	{
		RebindOceanResources();
	}

	if (m_pState->bRenderWater && simulationsAvailable)
	{

		m_hCommandList->beginTrackingBufferState(m_hOceanSurfacePSCB, nvrhi::ResourceStates::ConstantBuffer);
		m_hCommandList->beginTrackingBufferState(m_hOceanSurfaceVSHSDSCB, nvrhi::ResourceStates::ConstantBuffer);

		
		// Initializing ocean surface draw state
		nvrhi::Viewport vp;
		vp.maxX = float(m_backBufferWidth);
		vp.maxY = float(m_backBufferHeight);

		nvrhi::Rect scissor;
		scissor.maxX = m_backBufferWidth;
		scissor.maxY = m_backBufferHeight;
		
		if (m_pState->bRenderWireframe)
		{
			m_drawState.pipeline = m_hOceanSurfaceWireframePSO;
		}
		else
		{
			m_drawState.pipeline = m_hOceanSurfaceSolidPSO;
		}
		m_drawState.framebuffer = FB;
		m_drawState.bindings = { m_hOceanSurfaceBindingSet };
		
		m_drawState.viewport.viewports.resize(1);
		m_drawState.viewport.viewports[0] = vp;
		m_drawState.viewport.scissorRects = { scissor };
		WaveWorks::float2 viewportSize;
		viewportSize.x = float(m_backBufferWidth);
		viewportSize.y = float(m_backBufferHeight);

		// Getting view and projection matrices
		float4x4 vm = getWorldToView();
		float4x4 projMatrix = m_pState->Camera.GetProjection();
		WaveWorks::float3 eyePoint = m_pState->Camera.GetCameraPosition();

		// Updating constant buffers
		WaveWorks::OutputDetails details = windWavesIntegration->GetRenderingDetails();
		WaveWorks::OutputDetails localWavesDetails = localWavesIntegration->GetRenderingDetails();

		OCEAN_VS_HS_DS_CBUFFER VSHSDSCB;
		VSHSDSCB.g_matViewProj = projMatrix * vm;
		VSHSDSCB.g_eyePos = { eyePoint.x, eyePoint.z, eyePoint.y };
		VSHSDSCB.g_meanOceanLevel = m_pState->oceanQuadtreeParameters.meanSeaLevel;
		VSHSDSCB.g_dynamicTesselationAmount = m_pState->fTessellationAmount;
		VSHSDSCB.g_staticTesselationOffset = m_pState->fTessellationOffset;
		VSHSDSCB.g_cascade0UVScale = details.cascade0UVScale;
		VSHSDSCB.g_cascade1UVScale = details.cascade1UVScale;
		VSHSDSCB.g_cascade2UVScale = details.cascade2UVScale;
		VSHSDSCB.g_cascade3UVScale = details.cascade3UVScale;
		VSHSDSCB.g_cascade0UVOffset = details.cascade0UVOffset;
		VSHSDSCB.g_cascade1UVOffset = details.cascade1UVOffset;
		VSHSDSCB.g_cascade2UVOffset = details.cascade2UVOffset;
		VSHSDSCB.g_cascade3UVOffset = details.cascade3UVOffset;
		VSHSDSCB.g_useDiamondPattern = m_pState->oceanQuadtreeParameters.generateDiamondPattern ? 1.0f : 0.0f;
		VSHSDSCB.g_UVWarpingAmplitude = m_pState->windWavesSettings.uvWarpingAmplitude;
		VSHSDSCB.g_UVWarpingFrequency = m_pState->windWavesSettings.uvWarpingFrequency;
		VSHSDSCB.g_localWavesSimulationDomainWorldspaceSize = m_pState->localWavesSettings.simulationDomainWorldspaceSize;
		VSHSDSCB.g_localWavesSimulationDomainWorldspaceCenter = m_pState->localWavesSettings.simulationDomainCenter;

		m_hCommandList->writeBuffer(m_hOceanSurfaceVSHSDSCB, &VSHSDSCB, sizeof(VSHSDSCB));
		
		OCEAN_PS_CBUFFER PSCB;
		PSCB.g_cascadeToCascadeScale = details.cascadeToCascadeScale;
		PSCB.g_windWavesTextureSizeInTexels = (float)details.width;
		PSCB.g_UVWarpingAmplitude = m_pState->windWavesSettings.uvWarpingAmplitude;
		PSCB.g_UVWarpingFrequency = m_pState->windWavesSettings.uvWarpingFrequency;
		PSCB.g_windWavesFoamWhitecapsThreshold = details.foamWhitecapsThreshold;
		PSCB.g_beckmannRoughness = m_pState->fBeckmannRoughness;
		PSCB.g_sunIntensity = m_pState->fSunIntensity;
		PSCB.g_sunDirection = { cosf(m_pState->GetSunAngle() * 0.0174533f), 0, sinf(m_pState->GetSunAngle() * 0.0174533f) };
        PSCB.g_sunSize = m_pState->fSunSize * 0.0174533f; // degrees to radians;
		PSCB.g_useMicrofacetFresnel = m_pState->bUseMicrofacetFresnel ? 1.0f : 0.0f;
		PSCB.g_useMicrofacetSpecular = m_pState->bUseMicrofacetSpecular ? 1.0f : 0.0f;
		PSCB.g_useMicrofacetReflection = m_pState->bUseMicrofacetReflection ? 1.0f : 0.0f;
		PSCB.g_showCascades = m_pState->bShowCascades ? 1.0f : 0.0f;
		PSCB.g_eyePos = { eyePoint.x, eyePoint.z, eyePoint.y };
		PSCB.g_localWavesTextureSizeInTexels = (float)localWavesDetails.width;
		PSCB.g_localWavesFoamWhitecapsThreshold = localWavesDetails.foamWhitecapsThreshold;
		PSCB.g_waveAmplitudeInverse = 6.0f / std::max(details.maxDisplacementEstimate, 0.01f); // the estimate is 3x the significant wave height, crests reach about half of it
		PSCB.g_skyLightScale = kSkyLightScale;
		const WaterOptics waterOptics = CalculateWaterOptics(m_pState->fWaterTurbidity);
		PSCB.g_waterBodyReflectance = waterOptics.bodyReflectance;
		PSCB.g_waterCrestTransmittance = waterOptics.crestTransmittance;
		PSCB.g_waterBubbleTransmittance = waterOptics.bubbleTransmittance;
		m_pState->fWaterVisibility = waterOptics.visibility;

		m_hCommandList->writeBuffer(m_hOceanSurfacePSCB, &PSCB, sizeof(PSCB));
		
		// Getting data for rendering the nodes from quadtree
		uint32_t numNodes;
		QuadtreeNodeRenderingProperties* pNodes;
		std::vector<QuadtreeNodeRenderingProperties> nodes;
		float cullMargin = details.maxDisplacementEstimate;
		

		m_pState->pOceanQuadtree->getNodes(vm, projMatrix, viewportSize, cullMargin, &numNodes, &pNodes);
		nodes.assign(pNodes, pNodes + numNodes);
		
		// Getting the quadtree stats
		m_pState->pOceanQuadtree->getStats(m_pState->oceanQuadtreeStats);
		
		// We could render patches one by one, but it's much more draw calls and less efficient compared to instancing.
		// We can use instancing here, since there is just 16 possible patch topology types.
		// Up to 16 types of patch types (instance types) can be exposed by quadtree generator.
		
		// Start indices and index counts for patch types generated by quadtree
		std::vector<uint32_t> startIndices(16);
		std::vector<uint32_t> indexCounts(16);

		// Per-instance data for patch types
		std::vector <std::vector< OCEAN_VS_CBUFFER_PERINSTANCE_ENTRY > > perInstanceBuffers(16);

		// Reserving space for the entire constant buffer size (64kb or 4096 entries) in perInstanceBuffers
		// as current NVRHI implementation updates the entire contents of the constant buffers.
		for (uint32_t i = 0; i < 16; i++)
		{
			perInstanceBuffers[i].reserve(4096);
		}

		// Assembling the arrays
		for (uint32_t i = 0; i < nodes.size(); i++)
		{
			uint32_t patchType = nodes[i].patchType;

			startIndices[patchType] = nodes[i].startIndex;
			indexCounts[patchType] = nodes[i].numIndices;

			OCEAN_VS_CBUFFER_PERINSTANCE_ENTRY cbEntry;
			cbEntry.g_patchWorldspaceOrigin = nodes[i].patchWorldspaceOrigin;
			cbEntry.g_patchWorldspaceScale = nodes[i].patchWorldspaceScale;
			cbEntry.g_patchMorphConstantAndSign = nodes[i].geomorphingDistanceConstant * nodes[i].geomorphingSign;
			perInstanceBuffers[patchType].push_back(cbEntry);
		}

		// Rendering the quadtree patches using instancing
		for (uint32_t i = 0; i < 16; i++)
		{

			if (perInstanceBuffers[i].size() > 0)
			{
				// Writing the entire constant buffer
				m_hCommandList->writeBuffer(m_hOceanSurfacePerInstanceCB, (void*)perInstanceBuffers[i].data(), 4096 * sizeof(OCEAN_VS_CBUFFER_PERINSTANCE_ENTRY));

				// Setting up draw arguments to render up to 4096 instances.
				// Ocean quadtree usually generates <100 instances of patches of each type, 
				// but if there is a need to render more than 4096 instances, then structured / vertex buffer can be used instead of constant buffer,
				// or multiple draw calls with the constant buffer updates between them.
				nvrhi::DrawArguments da;
				da.vertexCount = indexCounts[i];
				da.startIndexLocation = startIndices[i];
				da.startVertexLocation = 0;
				da.startInstanceLocation = 0;
				da.instanceCount = std::min(4096, (int32_t)(perInstanceBuffers[i].size()));

				m_drawState.indexBuffer.buffer = m_hOceanSurfaceIB;
				m_drawState.indexBuffer.format = nvrhi::Format::R32_UINT;
				m_drawState.indexBuffer.offset = 0;
				m_drawState.vertexBuffers.resize(1);
				m_drawState.vertexBuffers[0].buffer = m_hOceanSurfaceVB;
				m_drawState.vertexBuffers[0].slot = 0;
				m_drawState.vertexBuffers[0].offset = 0;

				m_hCommandList->setGraphicsState(m_drawState);
				m_hCommandList->drawIndexed(da);
			}
		}

	}

	if (readbacks && !m_markerInstances.empty())
		renderMarkers(FB);
	
	m_hCommandList->close();
	m_pDevice->executeCommandList(m_hCommandList);
}

float4x4 OceanRenderer::getWorldToView() const
{
	// Internal quadtree math is left handed, z up, so flipping rows 2 and 3 of the y up camera here
	const float4x4 viewMatrix = m_pState->Camera.GetWorldToView();
	return { viewMatrix._11, viewMatrix._12, viewMatrix._13, viewMatrix._14,
			 viewMatrix._31, viewMatrix._32, viewMatrix._33, viewMatrix._34,
			 viewMatrix._21, viewMatrix._22, viewMatrix._23, viewMatrix._24,
			 viewMatrix._41, viewMatrix._42, viewMatrix._43, viewMatrix._44 };
}

void OceanRenderer::setReadbackPositions()
{
	// The grid follows the camera in steps of the marker spacing, so that the markers don't slide over the water
	const WaveWorks::float3 eye = m_pState->Camera.GetCameraPosition();
	const float originX = (floorf(eye.x / kMarkerSpacing) - NumMarkersXY / 2) * kMarkerSpacing;
	const float originY = (floorf(eye.z / kMarkerSpacing) - NumMarkersXY / 2) * kMarkerSpacing;

	m_readbackPositions.resize(NumMarkers);
	for (int j = 0; j < NumMarkersXY; j++)
		for (int i = 0; i < NumMarkersXY; i++)
			m_readbackPositions[i + j * NumMarkersXY] = { originX + kMarkerSpacing * i, originY + kMarkerSpacing * j };

	windWavesIntegration->SetReadbackPositions(m_readbackPositions.data(), NumMarkers);
	localWavesIntegration->SetReadbackPositions(m_readbackPositions.data(), NumMarkers);
}

void OceanRenderer::updateMarkers()
{
	// Synchronous readbacks read this frame's results, asynchronous ones the oldest staging buffer
	const bool newest = m_pState->iReadbackMode == 2;
	std::vector<WaveWorks::float2> positions, localPositions;
	std::vector<WaveWorks::float4> results, localResults;
	uint32_t age = 0, localAge = 0;
	if (windWavesIntegration->GetSimulationBackend() == WaveWorks::SimulationBackend::CPU)
	{
		// From this frame's simulation step, without waiting for the GPU
		positions = m_readbackPositions;
		if (!windWavesIntegration->QueryDisplacements(positions, results, m_pState->windWavesSettings.readbackIterations))
		{
			m_markerInstances.clear();
			return;
		}
	}
	else if (!windWavesIntegration->GetReadbackResults(newest, positions, results, age) || positions.empty())
	{
		m_markerInstances.clear();
		return;
	}

	// The heights of both simulations add up, if local waves were read back at the same positions
	const bool addLocalWaves = m_pState->bSimulateLocalWaves &&
		localWavesIntegration->GetReadbackResults(newest, localPositions, localResults, localAge) &&
		localPositions.size() == positions.size() &&
		localPositions.front().x == positions.front().x && localPositions.front().y == positions.front().y;

	const float meanSeaLevel = m_pState->oceanQuadtreeParameters.meanSeaLevel;

	m_markerInstances.resize(results.size());
	float maxOffset = 0.0f;
	for (size_t i = 0; i < results.size(); i++)
	{
		WaveWorks::float4 displacement = results[i];
		if (addLocalWaves)
		{
			displacement.x += localResults[i].x;
			displacement.y += localResults[i].y;
			displacement.z += localResults[i].z;
			displacement.w = std::max(displacement.w, localResults[i].w);
		}

		// Markers following the water particles are displaced sideways too, the others stay at their grid points
		if (m_pState->bReadbackLateralDisplacements)
		{
			m_markerInstances[i] = { positions[i].x + displacement.x, positions[i].y + displacement.y, meanSeaLevel + displacement.z, 0.0f };
			maxOffset = std::max(maxOffset, sqrtf(displacement.x * displacement.x + displacement.y * displacement.y));
		}
		else
		{
			m_markerInstances[i] = { positions[i].x, positions[i].y, meanSeaLevel + displacement.z, 0.0f };
			maxOffset = std::max(maxOffset, displacement.w);
		}
	}

	m_pState->iReadbackLatency = int(age);
	m_pState->fReadbackMaxOffset = maxOffset;
}

void OceanRenderer::renderMarkers(nvrhi::IFramebuffer* framebuffer)
{
	MARKER_VS_CBUFFER VSCB;
	VSCB.g_matViewProj = m_pState->Camera.GetProjection() * getWorldToView();
	m_hCommandList->writeBuffer(m_hMarkerVSCB, &VSCB, sizeof(VSCB));
	m_hCommandList->writeBuffer(m_hMarkerInstanceBuffer, m_markerInstances.data(), m_markerInstances.size() * sizeof(WaveWorks::float4));

	nvrhi::GraphicsState state;
	state.pipeline = m_hMarkerPSO;
	state.framebuffer = framebuffer;
	state.bindings = { m_hMarkerBindings };
	state.viewport.addViewportAndScissorRect(nvrhi::Viewport(float(m_backBufferWidth), float(m_backBufferHeight)));
	state.indexBuffer = { m_hMarkerIB, nvrhi::Format::R32_UINT, 0 };
	state.vertexBuffers = { { m_hMarkerVB, 0, 0 }, { m_hMarkerInstanceBuffer, 1, 0 } };
	m_hCommandList->setGraphicsState(state);

	nvrhi::DrawArguments args;
	args.vertexCount = 12;
	args.instanceCount = uint32_t(m_markerInstances.size());
	m_hCommandList->drawIndexed(args);
}

nvrhi::FramebufferHandle OceanRenderer::getFramebuffer(nvrhi::TextureHandle renderTarget, uint32_t swapChainIndex)
{
	nvrhi::TextureDesc td = renderTarget->getDesc();

	// Reallocate the depth buffer if needed
	if (m_pState->hDepthBufferTexture == nullptr)
	{
		nvrhi::TextureDesc desc;
		desc.width = td.width;
		desc.height = td.height;
		desc.sampleCount = td.sampleCount;
		desc.debugName = "Depth target created in OceanRenderer::getFramebuffer";
		desc.format = nvrhi::Format::D24S8;
		desc.isRenderTarget = true;
		desc.clearValue = nvrhi::Color(1.0f, 0, 0, 0); // depth 1, stencil 0, as cleared in Render
		desc.useClearValue = true;
		desc.isTypeless = true; // Depth targets must be declared typeless in NVRHI
		desc.keepInitialState = true;
		desc.initialState = nvrhi::ResourceStates::DepthWrite;
		m_pState->hDepthBufferTexture = m_pDevice->createTexture(desc);
		assert(m_pState->hDepthBufferTexture);
	}

	// Create framebuffers if needed
	if (swapChainIndex >= m_hFBs.size()) m_hFBs.resize(swapChainIndex + 1);

	if (m_hFBs[swapChainIndex] == nullptr)
	{
		nvrhi::FramebufferDesc desc = nvrhi::FramebufferDesc()
			.addColorAttachment(renderTarget)
			.setDepthAttachment(m_pState->hDepthBufferTexture);

		m_hFBs[swapChainIndex] = m_pDevice->createFramebuffer(desc);
	}

	
	if (m_needToRecreatePSOs)
	{
		// Recreating PSOs
		nvrhi::GraphicsPipelineDesc solidPSOdesc = m_hOceanSurfaceSolidPSO->getDesc();
		m_hOceanSurfaceSolidPSO = nullptr;
		m_hOceanSurfaceSolidPSO = m_pDevice->createGraphicsPipeline(solidPSOdesc, m_hFBs[swapChainIndex]->getFramebufferInfo());

		nvrhi::GraphicsPipelineDesc wireframePSOdesc = m_hOceanSurfaceWireframePSO->getDesc();
		m_hOceanSurfaceWireframePSO = nullptr;
		m_hOceanSurfaceWireframePSO = m_pDevice->createGraphicsPipeline(wireframePSOdesc, m_hFBs[swapChainIndex]->getFramebufferInfo());

		nvrhi::GraphicsPipelineDesc markerPSODesc = m_hMarkerPSO->getDesc();
		m_hMarkerPSO = nullptr;
		m_hMarkerPSO = m_pDevice->createGraphicsPipeline(markerPSODesc, m_hFBs[swapChainIndex]->getFramebufferInfo());
		m_needToRecreatePSOs = false;
	}
	
	assert(m_hFBs.at(swapChainIndex));
	return m_hFBs[swapChainIndex];
}

void OceanRenderer::RebindOceanResources()
{
	m_pDevice->waitForIdle();

	
	// Re-creating quadtree vertex and index buffers if needed
	if (m_pState->bNeedToUpdateQuadtreeProperties)
	{
		m_hOceanSurfaceVB = nullptr;
		m_hOceanSurfaceIB = nullptr;

		// Creating ocean surface vertex and index buffers
		uint32_t numVertices = 0;
		uint32_t numIndices = 0;
		WaveWorks::float2 *pVertexData = nullptr;
		uint32_t *pIndexData = nullptr;
		std::vector<WaveWorks::float2> oceanVertices;
		std::vector<uint32_t> oceanIndices;

		m_pState->pOceanQuadtree->getGeometryData(&numVertices, &pVertexData, &numIndices, &pIndexData);

		oceanVertices.assign(pVertexData, pVertexData + numVertices);
		oceanIndices.assign(pIndexData, pIndexData + numIndices);

		nvrhi::BufferDesc bd;
		bd.byteSize = numVertices * sizeof(WaveWorks::float2);
		bd.isVertexBuffer = true;
		bd.isIndexBuffer = false;
		bd.initialState = nvrhi::ResourceStates::VertexBuffer;
		bd.keepInitialState = true;
		m_hOceanSurfaceVB = m_pDevice->createBuffer(bd);
		m_hCommandList->writeBuffer(m_hOceanSurfaceVB, oceanVertices.data(), bd.byteSize);

		bd.byteSize = numIndices * sizeof(uint32_t);
		bd.isVertexBuffer = false;
		bd.isIndexBuffer = true;
		bd.initialState = nvrhi::ResourceStates::IndexBuffer;
		bd.keepInitialState = true;
		m_hOceanSurfaceIB = m_pDevice->createBuffer(bd);
		m_hCommandList->writeBuffer(m_hOceanSurfaceIB, oceanIndices.data(), bd.byteSize);
	}
	
	createOceanSurfaceBindingSet();
}

void OceanRenderer::createOceanSurfaceBindingSet()
{
	const SimulationInputsOutputs& windWaves = windWavesIntegration->inputsOutputs;
	const SimulationInputsOutputs& localWaves = localWavesIntegration->inputsOutputs;

	auto allSubresources = [](const nvrhi::TextureHandle& texture)
	{
		const nvrhi::TextureDesc& desc = texture->getDesc();
		return nvrhi::TextureSubresourceSet(0, desc.mipLevels, 0, desc.arraySize);
	};

	nvrhi::BindingSetDesc bsDesc;
	bsDesc.bindings = { nvrhi::BindingSetItem::ConstantBuffer(0, m_hOceanSurfacePerInstanceCB),
						nvrhi::BindingSetItem::ConstantBuffer(1, m_hOceanSurfaceVSHSDSCB),
						nvrhi::BindingSetItem::ConstantBuffer(2, m_hOceanSurfacePSCB),
						nvrhi::BindingSetItem::Sampler(0, m_hBilinearSampler),
						nvrhi::BindingSetItem::Sampler(1, m_hAnisotropicSampler),
						nvrhi::BindingSetItem::Sampler(2, m_hBilinearClampToEdgeSampler),
						nvrhi::BindingSetItem::Texture_SRV(0, windWaves.outDisplacements, nvrhi::Format::RGBA16_FLOAT, allSubresources(windWaves.outDisplacements)),
						nvrhi::BindingSetItem::Texture_SRV(1, windWaves.outGradients, nvrhi::Format::RGBA16_FLOAT, allSubresources(windWaves.outGradients)),
						nvrhi::BindingSetItem::Texture_SRV(2, windWaves.outMoments, nvrhi::Format::RGBA16_FLOAT, allSubresources(windWaves.outMoments)),
						nvrhi::BindingSetItem::Texture_SRV(3, m_hFoamIntensityTexture, nvrhi::Format::RGBA8_UNORM),
						nvrhi::BindingSetItem::Texture_SRV(4, m_hFoamBubblesTexture,  nvrhi::Format::RGBA8_UNORM),
						nvrhi::BindingSetItem::Texture_SRV(5, m_hWindGustsTexture,  nvrhi::Format::RGBA8_UNORM),
						nvrhi::BindingSetItem::Texture_SRV(6, m_pState->hDynamicSkyDomeTexture,  nvrhi::Format::RGBA16_FLOAT),
						nvrhi::BindingSetItem::Texture_SRV(7, localWaves.outDisplacements, nvrhi::Format::RGBA16_FLOAT, allSubresources(localWaves.outDisplacements)),
						nvrhi::BindingSetItem::Texture_SRV(8, localWaves.outGradients, nvrhi::Format::RGBA16_FLOAT, allSubresources(localWaves.outGradients)) };

	m_hOceanSurfaceBindingSet = m_pDevice->createBindingSet(bsDesc, m_hOceanSurfaceBindingLayout);
	m_pBoundWindWavesDisplacements = windWaves.outDisplacements;
	m_pBoundLocalWavesDisplacements = localWaves.outDisplacements;
}

void OceanRenderer::Shutdown()
{
	m_pState->hDepthBufferTexture = nullptr;
	if (windWavesIntegration)
		windWavesIntegration->Shutdown();
	if (localWavesIntegration)
		localWavesIntegration->Shutdown();
}

bool OceanRenderer::KeyboardUpdate(int key, int scancode, int action, int mods)
{
	m_pState->Camera.KeyboardUpdate(key, scancode, action, mods);
	return false;
}

bool OceanRenderer::MousePosUpdate(double xpos, double ypos)
{
	m_pState->Camera.MousePosUpdate(xpos, ypos);
	return false;
}

bool OceanRenderer::MouseButtonUpdate(int button, int action, int mods)
{
	m_pState->Camera.MouseButtonUpdate(button, action, mods);
	return false;
}

void OceanRenderer::Animate(float elapsedTimeSeconds)
{
	m_pState->Camera.Animate(elapsedTimeSeconds);

	if (m_pState->bNeedToResetLocalWaves)
	{
		localWavesIntegration->ResetSimulation();
		m_pState->bNeedToResetLocalWaves = false;
	}

	if (m_pState->bSimulateWater)
	{
		m_pState->dTotalTime += (double)elapsedTimeSeconds;
		m_pState->fElapsedTime = elapsedTimeSeconds;

		if (m_pState->bSimulateLocalWaves)
			addLocalWavesDisturbances(elapsedTimeSeconds);
	}
}

void OceanRenderer::addLocalWavesDisturbances(float elapsedTimeSeconds)
{
	const WaveWorks::LocalWavesSimulationSettings& settings = m_pState->localWavesSettings;
	const float domainSize = settings.simulationDomainWorldspaceSize;
	const float cellSize = domainSize / (float)localWavesIntegration->GetRenderingDetails().width;
	std::vector<WaveWorks::LocalWavesDisturbance> disturbances;

	// "Boat": a 10x10 cells footprint moving along a Lissajous curve, injecting more displacement the faster it moves
	if (m_pState->bBoat)
	{
		const float time = (float)m_pState->dTotalTime;
		const float radius = 100.0f * cellSize;
		m_pState->fBoatX = settings.simulationDomainCenter.x + radius * sinf(time * 0.1f);
		m_pState->fBoatY = settings.simulationDomainCenter.y + radius * cosf(time * 0.13f);

		const float velocityX = 0.1f * radius * cosf(time * 0.1f);
		const float velocityY = -0.13f * radius * sinf(time * 0.13f);
		const float speedInCellsPerSecond = sqrtf(velocityX * velocityX + velocityY * velocityY) / cellSize;

		for (int i = 0; i < 10; i++)
		{
			for (int j = 0; j < 10; j++)
			{
				const float x = m_pState->fBoatX + (float)(i - 5) * cellSize;
				const float y = m_pState->fBoatY + (float)(j - 5) * cellSize;
				disturbances.push_back({ { x, y }, 0.13f * speedInCellsPerSecond * elapsedTimeSeconds, 0.0f });
			}
		}

		// The camera is y-up, the simulation domain is the xz plane of the camera space
		const WaveWorks::float3 cameraPos = { m_pState->fBoatX - 30.0f, 10.0f, m_pState->fBoatY - 3.0f };
		const WaveWorks::float3 lookAtPos = { m_pState->fBoatX, 5.0f, m_pState->fBoatY };
		m_pState->Camera.LookAt(cameraPos, lookAtPos);
	}

	// A 25x25 cells square of water lifted by 1 meter near the center of the simulation domain
	if (m_pState->bNeedToAddLocalWavesDisturbance)
	{
		for (int i = -15; i < 10; i++)
		{
			for (int j = -15; j < 10; j++)
			{
				const float x = settings.simulationDomainCenter.x + ((float)i + 0.5f) * cellSize;
				const float y = settings.simulationDomainCenter.y + ((float)j + 0.5f) * cellSize;
				disturbances.push_back({ { x, y }, 1.0f, 0.0f });
			}
		}
		m_pState->bNeedToAddLocalWavesDisturbance = false;
	}

	if (!disturbances.empty())
		localWavesIntegration->AddDisturbances(disturbances.data(), (uint32_t)disturbances.size());
}

void OceanRenderer::ResetCameraView()
{
	WaveWorks::float3 eyePt = { -50.0f, 20.0f, 30.0f };
	WaveWorks::float3 lookAtPt = { 0.0f, 20.0f, 0.0f };
	m_pState->Camera.LookAt(eyePt, lookAtPt);

	m_pState->Camera.SetSpeeds(5.0f, 0.005f);
	updateCameraProjection();
}

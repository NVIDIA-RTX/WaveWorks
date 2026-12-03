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

#include "./ui_renderer.h"
#include "./test_util.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>

#if USE_VK
	#include <Shaders/bytecode/ImGUIVS_vk.h>
	#include <Shaders/bytecode/ImGUIPS_vk.h>
#else
	#include <Shaders/bytecode/ImGUIVS_dx.h>
	#include <Shaders/bytecode/ImGUIPS_dx.h>
#endif // USE_VK


struct IMGUI_VS_CBUFFER
{
	float        mvp[4][4];
};

uint32_t IndexToGridSize(uint32_t DetailLevelIndex)
{
	switch (DetailLevelIndex)
	{
		case 0: return 128;
		case 1: return 256;
		case 2: return 512;
		case 3: return 1024;
		case 4: return 2048;
		default: return 128;
	}
}

uint32_t GridSizeToIndex(uint32_t GridSize)
{
	switch (GridSize)
	{
		case 128: return 0;
		case 256: return 1;
		case 512: return 2;
		case 1024: return 3;
		case 2048: return 4;
		default: return 0;
	}
}

void UIRenderer::BuildUI(void)
{
    const auto& io = ImGui::GetIO();
	float ColumnOffset = 250.0f;
	ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);
	ImGui::SetNextWindowSizeConstraints(ImVec2(0,0), ImVec2(500, io.DisplaySize.y - 20));

	ImGui::Begin("WaveWorks ", 0, ImGuiWindowFlags_AlwaysAutoResize);

	if (ImGui::TreeNode("General settings"))
	{

		ImGui::Checkbox("Simulate water", &(m_pState->bSimulateWater));
		ImGui::Checkbox("Render water", &(m_pState->bRenderWater));
		ImGui::Checkbox("Use wireframe", &(m_pState->bRenderWireframe));
		ImGui::Checkbox("Use microfacet Fresnel", &(m_pState->bUseMicrofacetFresnel));
		ImGui::Checkbox("Use microfacet Specular", &(m_pState->bUseMicrofacetSpecular));
		ImGui::Checkbox("Use microfacet Reflection", &(m_pState->bUseMicrofacetReflection));
		ImGui::NewLine();
		ImGui::Checkbox("Show cascades", &(m_pState->bShowCascades));
		ImGui::NewLine();
		if (ImGui::Checkbox("Use atmosphere model", &(m_pState->bUseDynamicSky)))
		{
			m_pState->bNeedToUpdateSky = true;
		}
		
		if (m_pState->bUseDynamicSky)
		{
			if (ImGui::SliderFloat("Sun position", &(m_pState->fSunAngle), 0.0f, 90.0f, "%.1f"))
			{
				m_pState->bNeedToUpdateSky = true;
			}
            
            if (ImGui::SliderFloat("Sun angular size /2", &(m_pState->fSunSize), 0.0f, 20.0f, "%.1f"))
            {
                m_pState->bNeedToUpdateSky = true;
            }
		}

		ImGui::SliderFloat("Sun intensity", &(m_pState->fSunIntensity), 0.0f, 2.0f, "%.2f");
		ImGui::SliderFloat("Beckmann roughness", &(m_pState->fBeckmannRoughness), 0.00001f, 0.1f, "%.5f", ImGuiSliderFlags_Logarithmic);
		char turbidityFormat[64];
		snprintf(turbidityFormat, sizeof(turbidityFormat), "%%.2f, visibility %.1f m", m_pState->fWaterVisibility);
		ImGui::SliderFloat("Water turbidity", &(m_pState->fWaterTurbidity), 0.0f, 1.0f, turbidityFormat);
		ImGui::NewLine();
		ImGui::TreePop();
	}
	
	if(m_pState->bSimulateWater)
		if (ImGui::TreeNode("Wind waves"))
		{
			ImGui::SliderFloat("Simulation period (m)", &(m_pState->windWavesSettings.simulationPeriod), 100.0f, 10000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);

			const char* DetailLevelStrings[3] = { "Normal", "High", "Extreme" };
			int DetailLevelIndex = (int)(m_pState->windWavesSettings.simulationQuality);
			if (ImGui::Combo("Simulation Quality", &DetailLevelIndex, DetailLevelStrings, 3))
				m_pState->windWavesSettings.simulationQuality = (WaveWorks::WindWavesSimulationQuality)DetailLevelIndex;

			ImGui::Checkbox("Simulate on CPU", &(m_pState->bSimulateWindWavesOnCPU));
			if (m_pState->bSimulateWindWavesOnCPU)
				ImGui::Text("CPU simulation step: %.2f ms on %d threads", m_pState->fWindWavesCPUTime, m_pState->iCPUThreadNum);

			ImGui::Checkbox("Use Beaufort scale", &(m_pState->windWavesSettings.useBeaufortScale));


			if (ImGui::TreeNode("Local wind"))
			{

				if (ImGui::SliderFloat("Wind direction (degrees)", &(m_pState->fBaseWindDirection), -180.0f, 180.0f, "%.0f"))
				{
					m_pState->windWavesSettings.baseSpectrumSettings.windDirection.x = cosf(m_pState->fBaseWindDirection * 0.0174532925f); // degrees to radians
					m_pState->windWavesSettings.baseSpectrumSettings.windDirection.y = sinf(m_pState->fBaseWindDirection * 0.0174532925f); // degrees to radians
				}

				if (m_pState->windWavesSettings.useBeaufortScale)
				{
					if (m_pState->windWavesSettings.baseSpectrumSettings.windSpeed > 12.0f) m_pState->windWavesSettings.baseSpectrumSettings.windSpeed = 12.0f;
					ImGui::SliderFloat("Wind speed (Beaufort)", &(m_pState->windWavesSettings.baseSpectrumSettings.windSpeed), 0, 12.0f, "%.1f");
				}
				else
				{
					ImGui::SliderFloat("Wind speed (m/sec)", &(m_pState->windWavesSettings.baseSpectrumSettings.windSpeed), 0, 50.0f, "%.1f");

					ImGui::SliderFloat("Wind distance (km)", &(m_pState->windWavesSettings.baseSpectrumSettings.windDistance), 1.0f, 1000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
					ImGui::SliderFloat("Spectrum peaking", &(m_pState->windWavesSettings.baseSpectrumSettings.spectrumPeaking), 0.1f, 10.0f, "%.1f");
					ImGui::SliderFloat("Amplitude", &(m_pState->windWavesSettings.baseSpectrumSettings.amplitudeMultiplier), 0, 2.0f, "%.1f");
				}
				ImGui::SliderFloat("Wind dependency", &(m_pState->windWavesSettings.baseSpectrumSettings.windDependency), 0, 1.0f, "%.1f");
				ImGui::SliderFloat("Small waves lengths (m)", &(m_pState->windWavesSettings.baseSpectrumSettings.smallWavesCutoffLength), 0, 100.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
				ImGui::SliderFloat("Small waves cutoff", &(m_pState->windWavesSettings.baseSpectrumSettings.smallWavesCutoffPower), 0, 1.0f, "%.1f");
				ImGui::TreePop();
			}

			if (ImGui::TreeNode("Swell"))
			{
				if (ImGui::SliderFloat("Wind direction (degrees)", &(m_pState->fSwellWindDirection), -180.0f, 180.0f, "%.0f"))
				{
					m_pState->windWavesSettings.swellSpectrumSettings.windDirection.x = cosf(m_pState->fSwellWindDirection * 0.0174532925f); // degrees to radians
					m_pState->windWavesSettings.swellSpectrumSettings.windDirection.y = sinf(m_pState->fSwellWindDirection * 0.0174532925f); // degrees to radians
				}
				ImGui::SliderFloat("Wind speed (m/sec)", &(m_pState->windWavesSettings.swellSpectrumSettings.windSpeed), 0, 50.0f, "%.1f");
				ImGui::SliderFloat("Wind distance (km)", &(m_pState->windWavesSettings.swellSpectrumSettings.windDistance), 1.0f, 1000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
				ImGui::SliderFloat("Spectrum peaking", &(m_pState->windWavesSettings.swellSpectrumSettings.spectrumPeaking), 0.1f, 10.0f, "%.1f");
				ImGui::SliderFloat("Amplitude", &(m_pState->windWavesSettings.swellSpectrumSettings.amplitudeMultiplier), 0, 2.0f, "%.1f");
				ImGui::SliderFloat("Wind dependency", &(m_pState->windWavesSettings.swellSpectrumSettings.windDependency), 0, 1.0f, "%.1f");
				ImGui::SliderFloat("Small waves lengths (m)", &(m_pState->windWavesSettings.swellSpectrumSettings.smallWavesCutoffLength), 0, 100.0f, "%.1f", ImGuiSliderFlags_Logarithmic);
				ImGui::SliderFloat("Small waves cutoff", &(m_pState->windWavesSettings.swellSpectrumSettings.smallWavesCutoffPower), 0, 1.0f, "%.1f");
				ImGui::TreePop();
			}


			if (!m_pState->windWavesSettings.useBeaufortScale)
			{
				ImGui::Text("Common parameters:");
				ImGui::SliderFloat("Choppiness", &(m_pState->windWavesSettings.lateralMultiplier), 0, 4.0f, "%.1f");

				ImGui::Text("Foam generation parameters:");
				ImGui::SliderFloat("Whitecaps threshold", &(m_pState->windWavesSettings.foamSettings.foamWhitecapsThreshold), 0.f, 1.0f, "%.2f");
				ImGui::SliderFloat("Generation threshold", &(m_pState->windWavesSettings.foamSettings.foamGenerationThreshold), 0.f, 1.0f, "%.2f");
				ImGui::SliderFloat("Generation rate (1/s)", &(m_pState->windWavesSettings.foamSettings.foamGenerationRate), 0.f, 10.0f, "%.1f");
				ImGui::SliderFloat("Spread speed (m/s)", &(m_pState->windWavesSettings.foamSettings.foamSpreadSpeed), 0.f, 4.0f, "%.2f");
				ImGui::SliderFloat("Retention per second", &(m_pState->windWavesSettings.foamSettings.foamRetentionPerSecond), 0.f, 1.0f, "%.3f");
			}
			ImGui::NewLine();
			ImGui::TreePop();
		}

	if (m_pState->bSimulateWater)
		if (ImGui::TreeNode("Local waves"))
		{
			ImGui::Checkbox("Simulate local waves", &(m_pState->bSimulateLocalWaves));
			ImGui::SliderFloat("Simulation domain size (m)", &(m_pState->localWavesSettings.simulationDomainWorldspaceSize), 10.0f, 1000.0f, "%.0f", ImGuiSliderFlags_Logarithmic);

			const char* GridSizeStrings[4] = { "256", "512", "1024", "2048" };
			int gridSizeIndex = (int)(m_pState->localWavesSettings.simulationQuality);
			if (ImGui::Combo("Simulation grid size", &gridSizeIndex, GridSizeStrings, 4))
				m_pState->localWavesSettings.simulationQuality = (WaveWorks::LocalWavesSimulationQuality)gridSizeIndex;

			if (ImGui::Button("Reset simulation")) m_pState->bNeedToResetLocalWaves = true;
			ImGui::SameLine();
			if (ImGui::Button("Add disturbance")) m_pState->bNeedToAddLocalWavesDisturbance = true;
			ImGui::Checkbox("Simulate \"boat\"", &(m_pState->bBoat));

			if (ImGui::TreeNode("Simulation parameters"))
			{
				ImGui::SliderFloat("Amplitude", &(m_pState->localWavesSettings.amplitudeMultiplier), 0, 2.0f, "%.1f");
				ImGui::SliderFloat("Choppiness", &(m_pState->localWavesSettings.lateralMultiplier), 0, 2.0f, "%.1f");

				ImGui::Text("Foam generation parameters:");
				ImGui::SliderFloat("Whitecaps threshold", &(m_pState->localWavesSettings.foamSettings.foamWhitecapsThreshold), 0.f, 1.0f, "%.2f");
				ImGui::SliderFloat("Generation threshold", &(m_pState->localWavesSettings.foamSettings.foamGenerationThreshold), 0.f, 1.0f, "%.2f");
				ImGui::SliderFloat("Generation rate (1/s)", &(m_pState->localWavesSettings.foamSettings.foamGenerationRate), 0.f, 20.0f, "%.1f");
				ImGui::SliderFloat("Spread speed (m/s)", &(m_pState->localWavesSettings.foamSettings.foamSpreadSpeed), 0.f, 4.0f, "%.2f");
				ImGui::SliderFloat("Retention per second", &(m_pState->localWavesSettings.foamSettings.foamRetentionPerSecond), 0.f, 1.0f, "%.3f");
				ImGui::TreePop();
			}

			ImGui::NewLine();
			ImGui::TreePop();
		}

	if (ImGui::TreeNode("Readbacks"))
	{
		const char* ReadbackModeStrings[3] = { "Off", "Asynchronous", "Synchronous" };
		ImGui::Combo("Surface markers", &(m_pState->iReadbackMode), ReadbackModeStrings, 3);
		ImGui::Checkbox("Lateral displacements", &(m_pState->bReadbackLateralDisplacements));
		ImGui::SetItemTooltip("Markers ride the water like buoys, following its particles sideways.\nUnchecked, they stay at their grid points and read the water level there.");
		if (m_pState->iReadbackMode > 0)
		{
			if (m_pState->bSimulateWindWavesOnCPU)
				ImGui::Text("%d markers, wind waves read on the CPU this frame", (int)NumMarkers);
			else
				ImGui::Text("%d markers, %d frames old", (int)NumMarkers, m_pState->iReadbackLatency);
			if (m_pState->bReadbackLateralDisplacements)
				ImGui::Text("Lateral displacement up to %.1f cm", m_pState->fReadbackMaxOffset * 100.0f);
			else
				ImGui::Text("Water level search error up to %.1f cm", m_pState->fReadbackMaxOffset * 100.0f);
		}
		ImGui::NewLine();
		ImGui::TreePop();
	}

	if (ImGui::TreeNode("Quadtree / geometry parameters"))
	{
		int cellCount = (int)m_pState->oceanQuadtreeParameters.cellCount;
		if (ImGui::SliderInt("Cells in single patch", &cellCount, 8, 256, "%d"))
		{
			m_pState->oceanQuadtreeParameters.cellCount = (uint32_t)cellCount;
			m_pState->bNeedToUpdateQuadtreeProperties = true;
		}

		if (ImGui::SliderFloat("Minimum patch size (m)", &(m_pState->oceanQuadtreeParameters.minPatchLength), 1.0f, 100.0f, "%.0f"))
		{
			m_pState->bNeedToUpdateQuadtreeProperties = true;
		}

		if (ImGui::SliderFloat("Maximum edge length (pixels)", &(m_pState->oceanQuadtreeParameters.maxEdgeLength), 5.0f, 50.0f, "%.0f"))
		{
			m_pState->bNeedToUpdateQuadtreeProperties = true;
		}

		if (ImGui::SliderFloat("Mean sea level (m)", &(m_pState->oceanQuadtreeParameters.meanSeaLevel), -50.0f, 50.0f, "%.1f"))
		{
			m_pState->bNeedToUpdateQuadtreeProperties = true;
		}

		if (ImGui::SliderFloat("Geomorphing degree", &(m_pState->oceanQuadtreeParameters.geomorphingDegree), 0.0f, 1.0f, "%.2f"))
		{
			m_pState->bNeedToUpdateQuadtreeProperties = true;
		}

		if (ImGui::Checkbox("Generate diamond pattern", &(m_pState->oceanQuadtreeParameters.generateDiamondPattern)))
		{
			m_pState->bNeedToUpdateQuadtreeProperties = true;
		}
		
		ImGui::NewLine();
		ImGui::SliderFloat("Static tessellation offset", &(m_pState->fTessellationOffset), 0.0f, 16.0f, "%.0f");
		ImGui::SliderFloat("Dynamic tessellation amount", &(m_pState->fTessellationAmount), 0.1f, 100.0f, "%.2f");

		ImGui::NewLine();
		ImGui::TreePop();
	}
	
	ImGui::NewLine();
	ImGui::Text("Renderer: %s", m_pDeviceManager->GetRendererString());
	ImGui::Text("%.3f msec/frame (%.1f FPS)", 1000.f / io.Framerate, io.Framerate);
	ImGui::Text("Camera pos"); ImGui::SameLine(ColumnOffset); ImGui::Text("%3.1f    %3.1f    %3.1f", m_pState->Camera.GetCameraPosition().x, m_pState->Camera.GetCameraPosition().y, m_pState->Camera.GetCameraPosition().z);
	ImGui::Text("Quadtree stats:"); 
	ImGui::Text("Nodes: %i total, %i rendered, time : %3.3f msec", m_pState->oceanQuadtreeStats.numQuadtreeNodesCreated, m_pState->oceanQuadtreeStats.numQuadtreeNodesForRendering, m_pState->oceanQuadtreeStats.quadtreeCPUUpdateTime);
	ImGui::Text("Refinement iterations: %i, nodes added: %i", m_pState->oceanQuadtreeStats.numRefinementIterations, m_pState->oceanQuadtreeStats.numRefinementNodesAdded);

	ImGui::End();
}

UIRenderer::~UIRenderer()
{
	if (ImGui::GetCurrentContext())
		ImGui::DestroyContext();
}

bool UIRenderer::Init()
{
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();

	// The UI is laid out in coordinates divided by the DPI scale, rasterizing the font at the DPI scale keeps the text sharp
	float dpiScaleX, dpiScaleY;
	m_pDeviceManager->GetDPIScaleInfo(dpiScaleX, dpiScaleY);
	ImFontConfig fontConfig;
	fontConfig.RasterizerDensity = std::max(dpiScaleX, dpiScaleY);

	const std::filesystem::path fontPath = GetMediaFolder() / "DroidSans.ttf";
	if (!std::filesystem::exists(fontPath) || !io.Fonts->AddFontFromFileTTF(fontPath.generic_string().c_str(), 15.f, &fontConfig))
		io.Fonts->AddFontDefault(&fontConfig);

	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 0.0f;
	style.ItemSpacing = ImVec2(2.0f, 2.0f);


	nvrhi::CommandListParameters cmdListParams;
	m_hCommandList = m_pDevice->createCommandList(cmdListParams);
	m_hCommandList->open();

	// Loading shaders
#if USE_VK
	auto VSBinary = ImGUIVS_bytecode_vk;
	auto VSBinarySize = sizeof(ImGUIVS_bytecode_vk);
	auto PSBinary = ImGUIPS_bytecode_vk;
	auto PSBinarySize = sizeof(ImGUIPS_bytecode_vk);
#else 
	auto VSBinary = ImGUIVS_bytecode_dx;
	auto VSBinarySize = sizeof(ImGUIVS_bytecode_dx);
	auto PSBinary = ImGUIPS_bytecode_dx;
	auto PSBinarySize = sizeof(ImGUIPS_bytecode_dx);
#endif 


	// Creating shaders
	m_hVS = m_pDevice->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Vertex), VSBinary, VSBinarySize);
	if (m_hVS == nullptr) return false;

	m_hPS = m_pDevice->createShader(nvrhi::ShaderDesc().setShaderType(nvrhi::ShaderType::Pixel), PSBinary, PSBinarySize);
	if (m_hPS == nullptr) return false;


	// create attribute layout object
	nvrhi::VertexAttributeDesc vertexAttribLayout[] = {
		nvrhi::VertexAttributeDesc().setName("POSITION").setFormat(nvrhi::Format::RG32_FLOAT).setOffset(offsetof(ImDrawVert, pos)).setElementStride(sizeof(ImDrawVert)),
		nvrhi::VertexAttributeDesc().setName("TEXCOORD").setFormat(nvrhi::Format::RG32_FLOAT).setOffset(offsetof(ImDrawVert, uv)).setElementStride(sizeof(ImDrawVert)),
		nvrhi::VertexAttributeDesc().setName("COLOR").setFormat(nvrhi::Format::RGBA8_UNORM).setOffset(offsetof(ImDrawVert, col)).setElementStride(sizeof(ImDrawVert)),
	};

	m_hAttribLayout = m_pDevice->createInputLayout(vertexAttribLayout, sizeof(vertexAttribLayout) / sizeof(vertexAttribLayout[0]), m_hVS);

	// creating constant buffer
	{
		nvrhi::BufferDesc desc;
		desc.byteSize = sizeof(IMGUI_VS_CBUFFER);
		desc.isConstantBuffer = true;
		desc.debugName = "ImGUI constant buffer";
		desc.keepInitialState = true;
		desc.initialState = nvrhi::ResourceStates::ConstantBuffer;

		m_hCB = m_pDevice->createBuffer(desc);
	}

	// creating font texture
	{
	uint8_t *pixels;
	int width, height;

	io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
		nvrhi::TextureDesc desc;
		desc.width = width;
		desc.height = height;
		desc.format = nvrhi::Format::RGBA8_UNORM;
		desc.debugName = "ImGui font texture";
		m_hFontTexture = m_pDevice->createTexture(desc);
		if (m_hFontTexture == nullptr) return false;

		m_hCommandList->beginTrackingTextureState(m_hFontTexture, nvrhi::AllSubresources, nvrhi::ResourceStates::Common);
		m_hCommandList->writeTexture(m_hFontTexture, 0, 0, pixels, width * 4);
		m_hCommandList->setPermanentTextureState(m_hFontTexture, nvrhi::ResourceStates::ShaderResource);
		m_hCommandList->commitBarriers();

		io.Fonts->SetTexID((ImTextureID)(uintptr_t)m_hFontTexture.Get());
	}

	// Creating sampler
	{
		nvrhi::SamplerDesc desc;
		desc.addressU = nvrhi::SamplerAddressMode::Wrap;
		desc.addressV = nvrhi::SamplerAddressMode::Wrap;
		desc.addressW = nvrhi::SamplerAddressMode::Wrap;
		desc.mipBias = 0.0;
		desc.maxAnisotropy = 1.0;
		desc.minFilter = true;
		desc.magFilter = true;
		desc.mipFilter = true;

		m_hFontSampler = m_pDevice->createSampler(desc);

		if (m_hFontSampler == nullptr) return false;
	}

	// Creating graphics pipeline
	{
		nvrhi::BlendState blendState;
		blendState.targets[0].blendEnable = true;
		blendState.targets[0].srcBlend = nvrhi::BlendFactor::SrcAlpha;
		blendState.targets[0].destBlend = nvrhi::BlendFactor::InvSrcAlpha;
		blendState.targets[0].blendOp = nvrhi::BlendOp::Add;
		blendState.targets[0].srcBlendAlpha = nvrhi::BlendFactor::InvSrcAlpha;
		blendState.targets[0].destBlendAlpha = nvrhi::BlendFactor::Zero;
		blendState.targets[0].blendOpAlpha = nvrhi::BlendOp::Add;
		blendState.targets[0].colorWriteMask = nvrhi::ColorMask::All;

		nvrhi::RasterState rasterState;
		rasterState.fillMode = nvrhi::RasterFillMode::Solid;
		rasterState.cullMode = nvrhi::RasterCullMode::None;
		rasterState.scissorEnable = true;
		rasterState.depthClipEnable = true;

		nvrhi::DepthStencilState depthStencilState;
		depthStencilState.depthTestEnable = false;
		depthStencilState.depthWriteEnable = false;
		depthStencilState.depthFunc = nvrhi::ComparisonFunc::Always;
		depthStencilState.stencilEnable = false;

		nvrhi::RenderState renderState;
		renderState.blendState = blendState;
		renderState.depthStencilState = depthStencilState;
		renderState.rasterState = rasterState;

		nvrhi::BindingLayoutDesc layoutDesc;
		layoutDesc.visibility = nvrhi::ShaderType::All;
		layoutDesc.bindings = { nvrhi::BindingLayoutItem::ConstantBuffer(0),
								nvrhi::BindingLayoutItem::Texture_SRV(0),
								nvrhi::BindingLayoutItem::Sampler(0) };
		m_hBindingLayout = m_pDevice->createBindingLayout(layoutDesc);

		nvrhi::BindingSetDesc bsDesc;
		bsDesc.bindings = { nvrhi::BindingSetItem::ConstantBuffer(0, m_hCB), 
							nvrhi::BindingSetItem::Texture_SRV(0, m_hFontTexture),
							nvrhi::BindingSetItem::Sampler(0, m_hFontSampler) };
		m_hBindingSet = m_pDevice->createBindingSet(bsDesc, m_hBindingLayout);

		nvrhi::TextureDesc td;
		td.width = m_backBufferWidth;
		td.height = m_backBufferHeight;
		td.sampleCount = m_sampleCount;
		td.isRenderTarget = true;
		td.clearValue = nvrhi::Color(1.0f);
		td.useClearValue = true;
		td.debugName = "proxy color target";
#if USE_VK
		td.format = nvrhi::Format::BGRA8_UNORM;
#else
		td.format = nvrhi::Format::RGBA8_UNORM;
#endif
		m_hInitTimeRenderTargetTexture = m_pDevice->createTexture(td);
		nvrhi::FramebufferDesc fbDesc;
		fbDesc.addColorAttachment(m_hInitTimeRenderTargetTexture);
		m_hInitTimeFB = m_pDevice->createFramebuffer(fbDesc);

		nvrhi::GraphicsPipelineDesc psoDesc;
		psoDesc.primType = nvrhi::PrimitiveType::TriangleList;
		psoDesc.inputLayout = m_hAttribLayout;
		psoDesc.VS = m_hVS;
		psoDesc.PS = m_hPS;
		psoDesc.renderState = renderState;
		psoDesc.bindingLayouts = { m_hBindingLayout };
		m_hPSO = m_pDevice->createGraphicsPipeline(psoDesc, m_hInitTimeFB->getFramebufferInfo());
		assert(m_hPSO);
	}

	m_hCommandList->close();
	m_pDevice->executeCommandList(m_hCommandList);

	return true;
}

static ImGuiKey GlfwKeyToImGuiKey(int key)
{
	if (key >= GLFW_KEY_0 && key <= GLFW_KEY_9)
		return ImGuiKey(ImGuiKey_0 + (key - GLFW_KEY_0));
	if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
		return ImGuiKey(ImGuiKey_A + (key - GLFW_KEY_A));
	if (key >= GLFW_KEY_KP_0 && key <= GLFW_KEY_KP_9)
		return ImGuiKey(ImGuiKey_Keypad0 + (key - GLFW_KEY_KP_0));

	switch (key)
	{
	case GLFW_KEY_TAB:           return ImGuiKey_Tab;
	case GLFW_KEY_LEFT:          return ImGuiKey_LeftArrow;
	case GLFW_KEY_RIGHT:         return ImGuiKey_RightArrow;
	case GLFW_KEY_UP:            return ImGuiKey_UpArrow;
	case GLFW_KEY_DOWN:          return ImGuiKey_DownArrow;
	case GLFW_KEY_PAGE_UP:       return ImGuiKey_PageUp;
	case GLFW_KEY_PAGE_DOWN:     return ImGuiKey_PageDown;
	case GLFW_KEY_HOME:          return ImGuiKey_Home;
	case GLFW_KEY_END:           return ImGuiKey_End;
	case GLFW_KEY_INSERT:        return ImGuiKey_Insert;
	case GLFW_KEY_DELETE:        return ImGuiKey_Delete;
	case GLFW_KEY_BACKSPACE:     return ImGuiKey_Backspace;
	case GLFW_KEY_SPACE:         return ImGuiKey_Space;
	case GLFW_KEY_ENTER:         return ImGuiKey_Enter;
	case GLFW_KEY_KP_ENTER:      return ImGuiKey_KeypadEnter;
	case GLFW_KEY_ESCAPE:        return ImGuiKey_Escape;
	case GLFW_KEY_MINUS:         return ImGuiKey_Minus;
	case GLFW_KEY_PERIOD:        return ImGuiKey_Period;
	case GLFW_KEY_KP_DECIMAL:    return ImGuiKey_KeypadDecimal;
	case GLFW_KEY_KP_SUBTRACT:   return ImGuiKey_KeypadSubtract;
	case GLFW_KEY_LEFT_SHIFT:    return ImGuiKey_LeftShift;
	case GLFW_KEY_LEFT_CONTROL:  return ImGuiKey_LeftCtrl;
	case GLFW_KEY_LEFT_ALT:      return ImGuiKey_LeftAlt;
	case GLFW_KEY_LEFT_SUPER:    return ImGuiKey_LeftSuper;
	case GLFW_KEY_RIGHT_SHIFT:   return ImGuiKey_RightShift;
	case GLFW_KEY_RIGHT_CONTROL: return ImGuiKey_RightCtrl;
	case GLFW_KEY_RIGHT_ALT:     return ImGuiKey_RightAlt;
	case GLFW_KEY_RIGHT_SUPER:   return ImGuiKey_RightSuper;
	default:                     return ImGuiKey_None;
	}
}

bool UIRenderer::KeyboardUpdate(int key, int scancode, int action, int mods)
{
    auto& io = ImGui::GetIO();

    if (action == GLFW_REPEAT)
        return io.WantCaptureKeyboard;

    const bool keyIsDown = (action == GLFW_PRESS);

    io.AddKeyEvent(ImGuiMod_Ctrl, (mods & GLFW_MOD_CONTROL) != 0);
    io.AddKeyEvent(ImGuiMod_Shift, (mods & GLFW_MOD_SHIFT) != 0);
    io.AddKeyEvent(ImGuiMod_Alt, (mods & GLFW_MOD_ALT) != 0);
    io.AddKeyEvent(ImGuiMod_Super, (mods & GLFW_MOD_SUPER) != 0);

    const ImGuiKey imguiKey = GlfwKeyToImGuiKey(key);
    if (imguiKey != ImGuiKey_None)
        io.AddKeyEvent(imguiKey, keyIsDown);

    return io.WantCaptureKeyboard;
}

bool UIRenderer::MousePosUpdate(double xpos, double ypos)
{
    auto& io = ImGui::GetIO();
    io.AddMousePosEvent(float(xpos), float(ypos));

    return io.WantCaptureMouse;
}

bool UIRenderer::MouseScrollUpdate(double xoffset, double yoffset)
{
    auto& io = ImGui::GetIO();
    io.AddMouseWheelEvent(float(xoffset), float(yoffset));

    return io.WantCaptureMouse;
}

bool UIRenderer::MouseButtonUpdate(int button, int action, int mods)
{
    auto& io = ImGui::GetIO();

    if (button >= 0 && button < ImGuiMouseButton_COUNT)
        io.AddMouseButtonEvent(button, action == GLFW_PRESS);

    return io.WantCaptureMouse;
}

void UIRenderer::Animate(float elapsedTimeSeconds)
{
    int w, h;
    float scaleX, scaleY;

    m_pDeviceManager->GetWindowDimensions(w, h);
    m_pDeviceManager->GetDPIScaleInfo(scaleX, scaleY);

    // The window size is in pixels, the UI and the mouse positions are in pixels divided by the DPI scale
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(w) / scaleX, float(h) / scaleY);
    io.DisplayFramebufferScale.x = scaleX;
    io.DisplayFramebufferScale.y = scaleY;

	io.DeltaTime = elapsedTimeSeconds > 0.0f ? elapsedTimeSeconds : 1.0f / 60.0f;
	io.MouseDrawCursor = false;

	ImGui::NewFrame();
}

void UIRenderer::createOrRecreateBufferIfNeeded(nvrhi::BufferHandle& buffer, size_t requiredSize, size_t reallocateSize, const bool indexBuffer)
{
	if (buffer == nullptr || size_t(buffer->getDesc().byteSize) < requiredSize)
	{
		nvrhi::BufferDesc desc;
		desc.byteSize = uint32_t(reallocateSize);
		desc.structStride = 0;
		desc.debugName = indexBuffer ? "ImGui index buffer" : "ImGui vertex buffer";
		desc.canHaveUAVs = false;
		desc.isVertexBuffer = !indexBuffer;
		desc.isIndexBuffer = indexBuffer;
		desc.isDrawIndirectArgs = false;
		desc.isVolatile = false;
		desc.initialState = indexBuffer ? nvrhi::ResourceStates::IndexBuffer : nvrhi::ResourceStates::VertexBuffer;
		desc.keepInitialState = true;

		buffer = nullptr;
		buffer = m_pDevice->createBuffer(desc);
	}
}

void UIRenderer::updateGeometry()
{
	ImDrawData *drawData = ImGui::GetDrawData();

	// create/resize vertex and index buffers if needed
	createOrRecreateBufferIfNeeded(m_hVB, drawData->TotalVtxCount * sizeof(ImDrawVert), (drawData->TotalVtxCount + 5000) * sizeof(ImDrawVert), false);
	createOrRecreateBufferIfNeeded(m_hIB, drawData->TotalIdxCount * sizeof(ImDrawIdx), (drawData->TotalIdxCount + 5000) * sizeof(ImDrawIdx), true);

	m_IMVertexBuffer.resize(m_hVB->getDesc().byteSize / sizeof(ImDrawVert));
	m_IMIndexBuffer.resize(m_hIB->getDesc().byteSize / sizeof(ImDrawIdx));

	// copy and convert all vertices into a single contiguous buffer
	ImDrawVert *vtxDst = m_IMVertexBuffer.data();
	ImDrawIdx *idxDst = m_IMIndexBuffer.data();

	for (int n = 0; n < drawData->CmdListsCount; n++)
	{
		const ImDrawList *cmdList = drawData->CmdLists[n];

		memcpy(vtxDst, cmdList->VtxBuffer.Data, cmdList->VtxBuffer.Size * sizeof(ImDrawVert));
		memcpy(idxDst, cmdList->IdxBuffer.Data, cmdList->IdxBuffer.Size * sizeof(ImDrawIdx));

		vtxDst += cmdList->VtxBuffer.Size;
		idxDst += cmdList->IdxBuffer.Size;
	}

	m_hCommandList->writeBuffer(m_hVB, m_IMVertexBuffer.data(), m_hVB->getDesc().byteSize);
	m_hCommandList->writeBuffer(m_hIB, m_IMIndexBuffer.data(), m_hIB->getDesc().byteSize);
}

void UIRenderer::Render(nvrhi::ITexture* renderTarget, uint32_t swapChainIndex)
{
	// Building UI geometry data within ImGUI
    BuildUI();
    ImGui::Render();

	
	ImDrawData *drawData = ImGui::GetDrawData();
	auto& io = ImGui::GetIO();

	m_hCommandList->open();
	m_hCommandList->beginMarker("ImGUI");

	// Getting geometry data from ImGUI
	updateGeometry();

	// Handling DPI scaling
	drawData->ScaleClipRects(io.DisplayFramebufferScale);

	// Updating constant buffer if needed
	if ((io.DisplaySize.x != m_lastDisplaySizeX) || (io.DisplaySize.y != m_lastDisplaySizeY))
	{

		// setup orthgraphic projection matrix into our constant buffer
		float mvp[4][4] =
		{
			{ 2.0f / io.DisplaySize.x, 0.0f,                   0.0f, 0.0f },
			{ 0.0f,                  2.0f / -io.DisplaySize.y, 0.0f, 0.0f },
			{ 0.0f,                  0.0f,                  -1.0f, 0.0f },
			{ -1.0f,                  1.0f,                   0.0f, 1.0f },
		};

		m_hCommandList->writeBuffer(m_hCB, mvp, sizeof(mvp));
		m_lastDisplaySizeX = (uint32_t)io.DisplaySize.x;
		m_lastDisplaySizeY = (uint32_t)io.DisplaySize.y;
	}


	// Setting up graphics state
	nvrhi::GraphicsState drawState;

	nvrhi::FramebufferHandle hFB = getFramebuffer(renderTarget, swapChainIndex);
	drawState.framebuffer = hFB;
	drawState.pipeline = m_hPSO;
	drawState.bindings = { m_hBindingSet };
	drawState.viewport.viewports.resize(0);
	drawState.viewport.viewports.push_back(nvrhi::Viewport(io.DisplaySize.x * io.DisplayFramebufferScale.x,	io.DisplaySize.y * io.DisplayFramebufferScale.y));
	drawState.viewport.scissorRects.resize(1);  

	nvrhi::VertexBufferBinding vbufBinding;
	vbufBinding.buffer = m_hVB;
	vbufBinding.slot = 0;
	vbufBinding.offset = 0;
	drawState.vertexBuffers.push_back(vbufBinding);

	drawState.indexBuffer.buffer = m_hIB;
	drawState.indexBuffer.format = (sizeof(ImDrawIdx) == 2 ? nvrhi::Format::R16_UINT : nvrhi::Format::R32_UINT);
	drawState.indexBuffer.offset = 0;

	// render command lists
	int vtxOffset = 0;
	int idxOffset = 0;
	for (int n = 0; n < drawData->CmdListsCount; n++)
	{
		const ImDrawList *cmdList = drawData->CmdLists[n];
		for (int i = 0; i < cmdList->CmdBuffer.Size; i++)
		{
			const ImDrawCmd *pCmd = &cmdList->CmdBuffer[i];

			if (pCmd->UserCallback)
			{
				pCmd->UserCallback(cmdList, pCmd);
			}
			else {
				// Vulkan does not allow negative scissor offsets
				const int clipMinX = std::max(int(pCmd->ClipRect.x), 0);
				const int clipMinY = std::max(int(pCmd->ClipRect.y), 0);
				const int clipMaxX = int(pCmd->ClipRect.z);
				const int clipMaxY = int(pCmd->ClipRect.w);
				if (clipMaxX <= clipMinX || clipMaxY <= clipMinY)
				{
					idxOffset += pCmd->ElemCount;
					continue;
				}

				drawState.viewport.scissorRects[0] = nvrhi::Rect(clipMinX, clipMaxX, clipMinY, clipMaxY);

				nvrhi::DrawArguments drawArguments;
				drawArguments.vertexCount = pCmd->ElemCount;
				drawArguments.startIndexLocation = idxOffset;
				drawArguments.startVertexLocation = vtxOffset;

				m_hCommandList->setGraphicsState(drawState);
				m_hCommandList->drawIndexed(drawArguments);
			}

			idxOffset += pCmd->ElemCount;
		}

		vtxOffset += cmdList->VtxBuffer.Size;
	}

	m_hCommandList->endMarker();
	m_hCommandList->close();
	m_pDevice->executeCommandList(m_hCommandList);
}

nvrhi::FramebufferHandle UIRenderer::getFramebuffer(nvrhi::TextureHandle renderTarget, uint32_t swapChainIndex)
{
	nvrhi::TextureDesc td = renderTarget->getDesc();

	// Create framebuffers if needed
	if (swapChainIndex >= m_hFBs.size()) m_hFBs.resize(swapChainIndex + 1);

	if (m_hFBs[swapChainIndex] == nullptr)
	{
		nvrhi::FramebufferDesc desc = nvrhi::FramebufferDesc().addColorAttachment(renderTarget);

		m_hFBs[swapChainIndex] = m_pDevice->createFramebuffer(desc);
	}

	if (m_needToRecreatePSOs)
	{
		// Recreating PSOs
		nvrhi::GraphicsPipelineDesc PSOdesc = m_hPSO->getDesc();
		m_hPSO = nullptr;
		m_hPSO = m_pDevice->createGraphicsPipeline(PSOdesc, m_hFBs[swapChainIndex]->getFramebufferInfo());
		m_needToRecreatePSOs = false;
	}

	assert(m_hFBs.at(swapChainIndex));
	return m_hFBs[swapChainIndex];
}

void UIRenderer::BackBufferResizing()
{
	m_hFBs.clear();
}
void UIRenderer::BackBufferResized(const uint32_t width, const uint32_t height, const uint32_t sampleCount)
{
	m_backBufferWidth = width;
	m_backBufferHeight = height;
	m_sampleCount = sampleCount;

	if (m_pDevice == nullptr) return;
	if (m_pState == nullptr) return;

	m_pDevice->waitForIdle();

	m_needToRecreatePSOs = true;
}

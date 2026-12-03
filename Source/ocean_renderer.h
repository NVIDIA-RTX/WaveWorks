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

#ifndef _OCEAN_RENDERER_H
#define _OCEAN_RENDERER_H

#include "../Libraries/WaveWorks/Include/WaveWorks.h"
#include "vector_math.h"
#include <applib/DeviceManager.h>
#include <nvrhi/nvrhi.h>

#include "main_state.h"
#include "thread_pool.h"
#include <memory>


class OceanRenderer: public IRenderPass
{
public:
	// IRenderPass interface
	virtual bool KeyboardUpdate(int key, int scancode, int action, int mods) override;
	virtual bool MousePosUpdate(double xpos, double ypos) override;
	virtual bool MouseButtonUpdate(int button, int action, int mods) override;
	virtual void Animate(float elapsedTimeSeconds) override;
	virtual void Render(nvrhi::ITexture* renderTarget, uint32_t swapChainIndex) override;
	virtual void BackBufferResizing() override;
	virtual void BackBufferResized(const uint32_t width, const uint32_t height, const uint32_t sampleCount) override;

	OceanRenderer(DeviceManager *devManager, MainState *pMainState)	: IRenderPass(devManager)
	{ 
		m_pState = pMainState;
		m_pDevice = devManager->GetDevice();
	}

	// Additional funcs
	bool Init();
	void Shutdown();
	void RebindOceanResources();
	void ResetCameraView();

	std::unique_ptr<ThreadPool> threadPool; // runs the CPU tasks of the wind waves simulation with the CPU backend
	std::unique_ptr<WaveWorksIntegration> windWavesIntegration;
	std::unique_ptr<WaveWorksIntegration> localWavesIntegration;


private:

	void updateCameraProjection();
	WaveWorks::SimulationDesc getWindWavesSimulationDesc() const;
	float4x4 getWorldToView() const; // world space of the ocean is z up
	void createOceanSurfaceBindingSet();
	void addLocalWavesDisturbances(float elapsedTimeSeconds);
	void setReadbackPositions();
	void updateMarkers();
	void renderMarkers(nvrhi::IFramebuffer* framebuffer);
	nvrhi::FramebufferHandle getFramebuffer(nvrhi::TextureHandle renderTarget, uint32_t swapChainIndex);

	MainState* m_pState = nullptr;

	nvrhi::IDevice* m_pDevice = nullptr;
	nvrhi::CommandListHandle m_hCommandList;

	// 3D objects

	nvrhi::TextureHandle m_hFoamIntensityTexture;
	nvrhi::TextureHandle m_hFoamBubblesTexture;
	nvrhi::TextureHandle m_hWindGustsTexture;

	nvrhi::SamplerHandle m_hBilinearSampler;
	nvrhi::SamplerHandle m_hBilinearClampToEdgeSampler;
	nvrhi::SamplerHandle m_hAnisotropicSampler;

	nvrhi::InputLayoutHandle m_hOceanSurfaceLayout;

	nvrhi::BufferHandle m_hOceanSurfaceVB;
	nvrhi::BufferHandle m_hOceanSurfaceIB;

	nvrhi::BufferHandle m_hOceanSurfacePerInstanceCB;

	nvrhi::ShaderHandle m_hOceanSurfaceVS;
	nvrhi::ShaderHandle m_hOceanSurfaceHS;
	nvrhi::ShaderHandle m_hOceanSurfaceDS;
	nvrhi::ShaderHandle m_hOceanSurfacePS;

	nvrhi::BufferHandle m_hOceanSurfaceVSHSDSCB;
	nvrhi::BufferHandle m_hOceanSurfacePSCB;

	nvrhi::GraphicsPipelineHandle m_hOceanSurfaceSolidPSO;
	nvrhi::GraphicsPipelineHandle m_hOceanSurfaceWireframePSO;
	nvrhi::BindingSetHandle m_hOceanSurfaceBindingSet;
	nvrhi::BindingLayoutHandle m_hOceanSurfaceBindingLayout;
	nvrhi::ITexture* m_pBoundWindWavesDisplacements = nullptr;  // WaveWorks outputs referenced by m_hOceanSurfaceBindingSet,
	nvrhi::ITexture* m_pBoundLocalWavesDisplacements = nullptr; // the binding set keeps them alive
	std::vector<nvrhi::FramebufferHandle> m_hFBs; // one entry per swap chain back buffer
	nvrhi::FramebufferHandle m_hInitTimeFB;	      // Framebuffer required at init time to create PSO
	nvrhi::TextureHandle m_hInitTimeRenderTargetTexture; // Render target texture required at init time to create PSO
	nvrhi::GraphicsState m_drawState;


	nvrhi::ShaderHandle m_hMarkerVS;
	nvrhi::ShaderHandle m_hMarkerPS;
	nvrhi::InputLayoutHandle m_hMarkerLayout;
	nvrhi::BufferHandle m_hMarkerVB;
	nvrhi::BufferHandle m_hMarkerIB;
	nvrhi::BufferHandle m_hMarkerInstanceBuffer;
	nvrhi::GraphicsPipelineHandle m_hMarkerPSO;
	nvrhi::BindingSetHandle m_hMarkerBindings;
	nvrhi::BindingLayoutHandle m_hMarkerBindingLayout;
	nvrhi::BufferHandle m_hMarkerVSCB;

	std::vector<WaveWorks::float2> m_readbackPositions;
	std::vector<WaveWorks::float4> m_markerInstances; // xyz: water surface point under the marker tip

	float4x4 m_matView;
	float4x4 m_matProj;
	float4x4 m_matMVP;

	uint32_t m_backBufferWidth = 1280;
	uint32_t m_backBufferHeight = 720;
	uint32_t m_sampleCount = 1;
	bool m_needToRecreatePSOs = false;
	bool m_localWavesSimulated = false;
};

#endif	// _OCEAN_RENDERER_H

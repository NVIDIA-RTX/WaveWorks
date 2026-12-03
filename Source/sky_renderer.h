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

#ifndef _SKY_RENDERER_H
#define _SKY_RENDERER_H

#include "../Libraries/WaveWorks/Include/WaveWorks.h"
#include "vector_math.h"
#include <applib/DeviceManager.h>
#include <nvrhi/nvrhi.h>

#include "./main_state.h"

#define SKYDOME_SLICES_COUNT 50
#define SKYDOME_TEXTURE_SIZE 2048
#define SKYDOME_TEXTURE_MIPMAPCOUNT 12

class SkyRenderer: public IRenderPass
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

	SkyRenderer(DeviceManager *devManager, MainState *pMainState) : IRenderPass(devManager)
	{ 
		m_pState = pMainState;
		m_pDevice = devManager->GetDevice();
	}

	// Additional funcs
	bool Init();
	void GenerateMipmaps();
	void Shutdown();
	//void UpdateSkyTexture();

private:
	nvrhi::FramebufferHandle getFramebuffer(nvrhi::TextureHandle renderTarget, uint32_t swapChainIndex);

	MainState* m_pState;

	nvrhi::IDevice* m_pDevice;
	nvrhi::CommandListHandle m_hCommandList;

	// 3D objects
	nvrhi::InputLayoutHandle m_hRenderSkyLayout;
	nvrhi::BufferHandle m_hRenderSkyVertexBuffer;
	nvrhi::BufferHandle m_hRenderSkyIndexBuffer;
	
	nvrhi::TextureHandle m_hStaticSkyDomeTexture;

	nvrhi::SamplerHandle m_hBilinearSampler;
	nvrhi::SamplerHandle m_hAnisotropicSampler;

	nvrhi::ShaderHandle m_hRenderSkyVS;
	nvrhi::ShaderHandle m_hRenderSkyPS;
	nvrhi::BufferHandle m_hRenderSkyVSCB;
	nvrhi::BufferHandle m_hRenderSkyPSCB;

	nvrhi::GraphicsPipelineHandle m_hRenderSkyPSO;
	std::vector<nvrhi::FramebufferHandle> m_hRenderSkyFBs; // one entry per swap chain back buffer
	nvrhi::FramebufferHandle m_hInitTimeFB;	      // Framebuffer required at init time to create PSO
	nvrhi::TextureHandle m_hInitTimeRenderTargetTexture; // Render target texture required at init time to create PSO
	nvrhi::BindingSetHandle m_hRenderSkyBindingSet;
	nvrhi::BindingLayoutHandle m_hRenderSkyBindingLayout;
	nvrhi::GraphicsState m_drawState;

	nvrhi::InputLayoutHandle m_hUpdateSkyLayout;
	nvrhi::ShaderHandle m_hFullscreenVS;
	nvrhi::ShaderHandle m_hUpdateSkyPS;
	nvrhi::GraphicsPipelineHandle m_hUpdateSkyPSO;
	nvrhi::FramebufferHandle m_hUpdateSkyFB;
	nvrhi::BindingSetHandle m_hUpdateSkyBindingSet;
	nvrhi::BindingLayoutHandle m_hUpdateSkyBindingLayout;
	nvrhi::BufferHandle m_hUpdateSkyVertexBuffer;
	nvrhi::BufferHandle m_hUpdateSkyIndexBuffer;

	nvrhi::GraphicsPipelineHandle m_hMipGenPSO[SKYDOME_TEXTURE_MIPMAPCOUNT - 1];
	nvrhi::FramebufferHandle m_hMipGenFB[SKYDOME_TEXTURE_MIPMAPCOUNT - 1];
	nvrhi::BindingSetHandle m_hMipGenBindingSet[SKYDOME_TEXTURE_MIPMAPCOUNT - 1];
	nvrhi::BindingLayoutHandle m_hMipGenBindingLayout;
	nvrhi::ShaderHandle m_hMipGenPS;

	float4x4 m_matView;
	float4x4 m_matProj;
	float4x4 m_matMVP;

	uint32_t m_backBufferWidth = 1280;
	uint32_t m_backBufferHeight = 720;
	uint32_t m_sampleCount = 1;
	bool m_needToRecreatePSOs = false;
};

#endif	// _OCEAN_RENDERER_H

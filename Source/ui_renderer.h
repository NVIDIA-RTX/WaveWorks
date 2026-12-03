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
#ifndef _UI_RENDERER_H
#define _UI_RENDERER_H

#include <applib/DeviceManager.h>
#include <nvrhi/nvrhi.h>
#include <imgui/imgui.h>

#include "./main_state.h"

class UIRenderer : public IRenderPass
{
public:
	// IRenderPass interface
    virtual bool KeyboardUpdate(int key, int scancode, int action, int mods) override;
    virtual bool MousePosUpdate(double xpos, double ypos) override;
    virtual bool MouseScrollUpdate(double xoffset, double yoffset) override;
    virtual bool MouseButtonUpdate(int button, int action, int mods) override;
    virtual void Animate(float elapsedTimeSeconds) override;
    virtual void Render(nvrhi::ITexture* renderTarget, uint32_t swapChainIndex) override;
	virtual void BackBufferResizing() override;
	virtual void BackBufferResized(const uint32_t width, const uint32_t height, const uint32_t sampleCount) override;

	UIRenderer(DeviceManager *devManager, MainState *pMainState) : IRenderPass(devManager)
	{
		m_pState = pMainState;
		m_pDevice = devManager->GetDevice();
		m_pDeviceManager = devManager;
	}

	~UIRenderer();

	// Additional funcs
	bool Init();

private:
    void BuildUI();
	void createOrRecreateBufferIfNeeded(nvrhi::BufferHandle& buffer, size_t requiredSize, size_t reallocateSize, const bool indexBuffer);
	void updateGeometry();
	nvrhi::FramebufferHandle getFramebuffer(nvrhi::TextureHandle renderTarget, uint32_t swapChainIndex);

	std::vector<ImDrawVert> m_IMVertexBuffer;
	std::vector<ImDrawIdx> m_IMIndexBuffer;

	MainState* m_pState;

	DeviceManager *m_pDeviceManager = nullptr;
	nvrhi::IDevice* m_pDevice = nullptr;
	nvrhi::CommandListHandle m_hCommandList = nullptr;

	// 3D objects

	nvrhi::ShaderHandle m_hVS;
	nvrhi::ShaderHandle m_hPS;
	nvrhi::InputLayoutHandle m_hAttribLayout;
	nvrhi::BufferHandle m_hCB;
	nvrhi::TextureHandle m_hFontTexture;
	nvrhi::SamplerHandle m_hFontSampler;
	nvrhi::BindingLayoutHandle m_hBindingLayout;
	nvrhi::BindingSetHandle m_hBindingSet;
	std::vector<nvrhi::FramebufferHandle> m_hFBs; // one entry per swap chain back buffer
	nvrhi::TextureHandle m_hInitTimeRenderTargetTexture; // Render target texture required at init time to create PSO
	nvrhi::FramebufferHandle m_hInitTimeFB;				 // Framebuffer required at init time to create PSO
	nvrhi::GraphicsPipelineHandle m_hPSO;
	nvrhi::BufferHandle m_hVB;
	nvrhi::BufferHandle m_hIB;

	uint32_t m_backBufferWidth = 1280;
	uint32_t m_backBufferHeight = 720;
	uint32_t m_sampleCount = 1;
	bool m_needToRecreatePSOs = false;
	uint32_t m_lastDisplaySizeX = 0;
	uint32_t m_lastDisplaySizeY = 0;
};

#endif //_UI_RENDERER_H

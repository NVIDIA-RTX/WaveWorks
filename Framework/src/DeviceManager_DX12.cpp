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
 
#include <stdio.h>
#include <assert.h>

#include <string>
#include <algorithm>
#include <vector>

#include <applib/DeviceManager.h>

#include <windows.h>
#include <DXGI.h>
#include <DXGI1_3.h>
#include <DXGI1_4.h>

#include <nvrhi/d3d12.h>
#include <nvrhi/validation.h>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")

using nvrhi::RefCountPtr;

class DeviceManager_DX12 : public DeviceManager
{
    RefCountPtr<ID3D12Device>                   m_Device12;
    RefCountPtr<ID3D12CommandQueue>             m_DefaultQueue;
    RefCountPtr<IDXGISwapChain3>                m_SwapChain;
    DXGI_SWAP_CHAIN_DESC1                       m_SwapChainDesc;
    DXGI_SWAP_CHAIN_FULLSCREEN_DESC             m_FullScreenDesc;
    RefCountPtr<IDXGIAdapter>                   m_DxgiAdapter;
    HWND                                        m_hWnd;

    std::vector<RefCountPtr<ID3D12Resource>>    m_SwapChainBuffers;
    std::vector<nvrhi::TextureHandle>           m_rhiSwapChainBuffers;
    RefCountPtr<ID3D12Fence>                    m_FrameFence;
    std::vector<HANDLE>                         m_FrameFenceEvents;

    UINT64                                      m_FrameCount = 1;

    nvrhi::DeviceHandle                         m_NvrhiDevice;

    std::string                                 m_rendererString;

public:
    virtual const char *GetRendererString() override
    {
        return m_rendererString.c_str();
    }

    virtual nvrhi::IDevice *GetDevice() override
    {
        return m_NvrhiDevice;
    }

protected:
    virtual bool CreateDeviceAndSwapChain() override;
    virtual void DestroyDeviceAndSwapChain() override;
    virtual void ResizeSwapChain() override;
    virtual nvrhi::ITexture* GetBackBuffer() override;
    virtual uint32_t GetSwapChainIndex() override;
    virtual void BeginFrame() override;
    virtual void Present() override;

private:
    bool CreateRenderTargets();
    void ReleaseRenderTargets();
};

static bool IsNvDeviceID(UINT id)
{
    return id == 0x10DE;
}

static std::string WideToUtf8(const wchar_t* text)
{
    const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1)
        return std::string();

    std::string result(size_t(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, result.data(), length, nullptr, nullptr);
    return result;
}

// Find an adapter whose name contains the given string.
static RefCountPtr<IDXGIAdapter> FindAdapter(const char *targetName, nvrhi::IMessageCallback* messageCallback)
{
    RefCountPtr<IDXGIAdapter> targetAdapter;
    RefCountPtr<IDXGIFactory> DXGIFactory;
    HRESULT hres = CreateDXGIFactory(IID_PPV_ARGS(&DXGIFactory));
    if (hres != S_OK)
    {
        messageCallback->message(nvrhi::MessageSeverity::Error, "CreateDXGIFactory failed");
        return targetAdapter;
    }

    unsigned int adapterNo = 0;
    while (SUCCEEDED(hres))
    {
        RefCountPtr<IDXGIAdapter> pAdapter;
        hres = DXGIFactory->EnumAdapters(adapterNo, &pAdapter);

        if (SUCCEEDED(hres))
        {
            DXGI_ADAPTER_DESC aDesc;
            pAdapter->GetDesc(&aDesc);

            // If no name is specified, return the first adapater.  This is the same behaviour as the
            // default specified for D3D11CreateDevice when no adapter is specified.
            if (targetName == nullptr || strlen(targetName) == 0)
            {
                targetAdapter = pAdapter;
                break;
            }

            std::string aName = WideToUtf8(aDesc.Description);

            if (aName.find(targetName) != std::string::npos)
            {
                targetAdapter = pAdapter;
                break;
            }
        }

        adapterNo++;
    }

    return targetAdapter;
}

// Adjust window rect so that it is centred on the given adapter.  Clamps to fit if it's too big.
static RECT MoveWindowOntoAdapter(IDXGIAdapter* targetAdapter, const RECT& rect)
{
    assert(targetAdapter != NULL);

    RECT result = rect;
    HRESULT hres = S_OK;
    unsigned int outputNo = 0;
    while (SUCCEEDED(hres))
    {
        RefCountPtr<IDXGIOutput> pOutput;
        hres = targetAdapter->EnumOutputs(outputNo++, &pOutput);

        if (SUCCEEDED(hres) && pOutput)
        {
            DXGI_OUTPUT_DESC OutputDesc;
            pOutput->GetDesc(&OutputDesc);
            const RECT desktop = OutputDesc.DesktopCoordinates;
            const int centreX = (int)desktop.left + (int)(desktop.right - desktop.left) / 2;
            const int centreY = (int)desktop.top + (int)(desktop.bottom - desktop.top) / 2;
            const int winW = rect.right - rect.left;
            const int winH = rect.bottom - rect.top;
            int left = centreX - winW / 2;
            int right = left + winW;
            int top = centreY - winH / 2;
            int bottom = top + winH;
            result.left = std::max(left, (int)desktop.left);
            result.right = std::min(right, (int)desktop.right);
            result.bottom = std::min(bottom, (int)desktop.bottom);
            result.top = std::max(top, (int)desktop.top);

            // If there is more than one output, go with the first found.  Multi-monitor support could go here.
            break;
        }
    }
    return result;
}

bool DeviceManager_DX12::CreateDeviceAndSwapChain()
{
#define HR_RETURN(hr) if(FAILED(hr)) return false;

    UINT windowStyle = m_DeviceParams.startFullscreen
        ? (WS_POPUP | WS_SYSMENU | WS_VISIBLE)
        : m_DeviceParams.startMaximized
            ? (WS_OVERLAPPEDWINDOW | WS_VISIBLE | WS_MAXIMIZE)
            : (WS_OVERLAPPEDWINDOW | WS_VISIBLE);

    RECT rect = { 0, 0, LONG(m_DeviceParams.backBufferWidth), LONG(m_DeviceParams.backBufferHeight) };
    AdjustWindowRect(&rect, windowStyle, FALSE);

    RefCountPtr<IDXGIAdapter> targetAdapter;

    if (m_DeviceParams.adapter)
    {
        targetAdapter = m_DeviceParams.adapter;
    }
    else
    {
        targetAdapter = FindAdapter(m_DeviceParams.adapterNameSubstring, GetMessageCallback());

        if (!targetAdapter)
        {
            char buf[256];
            sprintf_s(buf, "Could not find an adapter matching %s\n", m_DeviceParams.adapterNameSubstring);
            GetMessageCallback()->message(nvrhi::MessageSeverity::Error, buf);
            return false;
        }
    }

    {
        DXGI_ADAPTER_DESC aDesc;
        targetAdapter->GetDesc(&aDesc);

        m_rendererString = WideToUtf8(aDesc.Description);

        m_IsNvidia = IsNvDeviceID(aDesc.VendorId);
    }

    rect = MoveWindowOntoAdapter(targetAdapter, rect);

    glfwSetWindowPos(m_Window, rect.left, rect.top);

    m_hWnd = glfwGetWin32Window(m_Window);

    HRESULT hr = E_FAIL;

    RECT clientRect;
    GetClientRect(m_hWnd, &clientRect);
    UINT width = clientRect.right - clientRect.left;
    UINT height = clientRect.bottom - clientRect.top;

    ZeroMemory(&m_SwapChainDesc, sizeof(m_SwapChainDesc));
    m_SwapChainDesc.Width = width;
    m_SwapChainDesc.Height = height;
    m_SwapChainDesc.SampleDesc.Count = m_DeviceParams.swapChainSampleCount;
    m_SwapChainDesc.SampleDesc.Quality = 0;
    m_SwapChainDesc.BufferUsage = m_DeviceParams.swapChainUsage;
    m_SwapChainDesc.BufferCount = m_DeviceParams.swapChainBufferCount;
    m_SwapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    m_SwapChainDesc.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;

    // Special processing for sRGB swap chain formats.
    // DXGI will not create a swap chain with an sRGB format, but its contents will be interpreted as sRGB.
    // So we need to use a non-sRGB format here, but store the true sRGB format for later framebuffer creation.
    switch (m_DeviceParams.swapChainFormat)
    {
    case nvrhi::Format::SRGBA8_UNORM:
        m_SwapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        break;
    case nvrhi::Format::SBGRA8_UNORM:
        m_SwapChainDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        break;
    default:
        m_SwapChainDesc.Format = nvrhi::d3d12::convertFormat(m_DeviceParams.swapChainFormat);
        break;
    }

    if(m_DeviceParams.enableDebugRuntime)
    {
        RefCountPtr<ID3D12Debug> pDebug;
        hr = D3D12GetDebugInterface(IID_PPV_ARGS(&pDebug));
        HR_RETURN(hr);

        pDebug->EnableDebugLayer();
    }

    // The debug factory needs the optional Windows "Graphics Tools" feature to be installed
    const UINT factoryFlags = m_DeviceParams.enableDebugRuntime ? DXGI_CREATE_FACTORY_DEBUG : 0;

    RefCountPtr<IDXGIFactory2> pDxgiFactory;
    hr = CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&pDxgiFactory));
    HR_RETURN(hr);

    hr = D3D12CreateDevice(
        targetAdapter,
        m_DeviceParams.featureLevel,
        IID_PPV_ARGS(&m_Device12));
    HR_RETURN(hr);

    m_DxgiAdapter = targetAdapter;

    D3D12_COMMAND_QUEUE_DESC queueDesc;
    ZeroMemory(&queueDesc, sizeof(queueDesc));
    queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
    queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    queueDesc.NodeMask = 1;
    hr = m_Device12->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_DefaultQueue));
    HR_RETURN(hr);

    m_FullScreenDesc = {};
    m_FullScreenDesc.RefreshRate.Numerator = m_DeviceParams.refreshRate;
    m_FullScreenDesc.RefreshRate.Denominator = 1;
    m_FullScreenDesc.ScanlineOrdering = DXGI_MODE_SCANLINE_ORDER_PROGRESSIVE;
    m_FullScreenDesc.Scaling = DXGI_MODE_SCALING_UNSPECIFIED;
    m_FullScreenDesc.Windowed = !m_DeviceParams.startFullscreen;

    RefCountPtr<IDXGISwapChain1> pSwapChain1;
    hr = pDxgiFactory->CreateSwapChainForHwnd(m_DefaultQueue, m_hWnd, &m_SwapChainDesc, &m_FullScreenDesc, NULL, &pSwapChain1);
    HR_RETURN(hr);

	hr = pSwapChain1->QueryInterface(IID_PPV_ARGS(&m_SwapChain));
	HR_RETURN(hr);

    nvrhi::d3d12::DeviceDesc deviceDesc;
    deviceDesc.errorCB = GetMessageCallback();
    deviceDesc.pDevice = m_Device12;
    deviceDesc.pGraphicsCommandQueue = m_DefaultQueue;

    m_NvrhiDevice = nvrhi::d3d12::createDevice(deviceDesc);

    if (m_DeviceParams.enableNvrhiValidationLayer)
    {
        m_NvrhiDevice = nvrhi::validation::createValidationLayer(m_NvrhiDevice);
    }

    if (!CreateRenderTargets())
        return false;

    hr = m_Device12->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_FrameFence));
    HR_RETURN(hr);

    for(UINT bufferIndex = 0; bufferIndex < m_SwapChainDesc.BufferCount; bufferIndex++)
    {
        m_FrameFenceEvents.push_back( CreateEvent(NULL, false, true, NULL) );
    }

    return true;
}

void DeviceManager_DX12::DestroyDeviceAndSwapChain()
{
    m_rhiSwapChainBuffers.clear();
    m_rendererString.clear();

    ReleaseRenderTargets();

    m_NvrhiDevice = nullptr;

    for (auto fenceEvent : m_FrameFenceEvents)
    {
        WaitForSingleObject(fenceEvent, INFINITE);
        CloseHandle(fenceEvent);
    }

    m_FrameFenceEvents.clear();

    if (m_SwapChain)
    {
        m_SwapChain->SetFullscreenState(false, nullptr);
    }

    m_SwapChainBuffers.clear();

    m_FrameFence = nullptr;
    m_SwapChain = nullptr;
    m_DefaultQueue = nullptr;
    m_Device12 = nullptr;
    m_DxgiAdapter = nullptr;
}

bool DeviceManager_DX12::CreateRenderTargets()
{
    HRESULT hr;

    m_SwapChainBuffers.resize(m_SwapChainDesc.BufferCount);
    m_rhiSwapChainBuffers.resize(m_SwapChainDesc.BufferCount);

    for(UINT n = 0; n < m_SwapChainDesc.BufferCount; n++)
    {
        hr = m_SwapChain->GetBuffer(n, IID_PPV_ARGS(&m_SwapChainBuffers[n]));
        HR_RETURN(hr);

        nvrhi::TextureDesc textureDesc;
        textureDesc.width = m_DeviceParams.backBufferWidth;
        textureDesc.height = m_DeviceParams.backBufferHeight;
        textureDesc.sampleCount = m_DeviceParams.swapChainSampleCount;
        textureDesc.sampleQuality = m_DeviceParams.swapChainSampleQuality;
        textureDesc.format = m_DeviceParams.swapChainFormat;
        textureDesc.debugName = "SwapChainBuffer";
        textureDesc.isRenderTarget = true;
        textureDesc.isUAV = false;
        textureDesc.initialState = nvrhi::ResourceStates::Present;
        textureDesc.keepInitialState = true;

        m_rhiSwapChainBuffers[n] = m_NvrhiDevice->createHandleForNativeTexture(nvrhi::ObjectTypes::D3D12_Resource, nvrhi::Object(m_SwapChainBuffers[n]), textureDesc);
    }

    return true;
}

void DeviceManager_DX12::ReleaseRenderTargets()
{
    if(m_FrameFenceEvents.size() == 0)
        return;

    // Make sure that all frames have finished rendering
    WaitForMultipleObjects(DWORD(m_FrameFenceEvents.size()), &m_FrameFenceEvents[0], true, INFINITE);

    // Release all in-flight references to the render targets
    m_NvrhiDevice->runGarbageCollection();

    // Set the events so that WaitForSingleObject in OneFrame will not hang later
    for(auto e : m_FrameFenceEvents)
        SetEvent(e);

    m_NvrhiDevice->waitForIdle();

    // Release the old buffers because ResizeBuffers requires that
    m_rhiSwapChainBuffers.clear();
    m_SwapChainBuffers.clear();
}

void DeviceManager_DX12::ResizeSwapChain()
{
    ReleaseRenderTargets();

    if (!m_SwapChain)
        return;

    HRESULT hr;
    hr = m_SwapChain->ResizeBuffers(m_DeviceParams.swapChainBufferCount,
                                    m_DeviceParams.backBufferWidth,
                                    m_DeviceParams.backBufferHeight,
                                    m_SwapChainDesc.Format,
                                    m_SwapChainDesc.Flags);

    if (FAILED(hr))
    {
        GetMessageCallback()->message(nvrhi::MessageSeverity::Error, "ResizeBuffers failed");
        abort();
    }

    bool ret = CreateRenderTargets();
    if (!ret)
    {
        GetMessageCallback()->message(nvrhi::MessageSeverity::Error, "CreateRenderTarget failed");
        abort();
    }
}

void DeviceManager_DX12::BeginFrame()
{
    auto bufferIndex = m_SwapChain->GetCurrentBackBufferIndex();

    WaitForSingleObject(m_FrameFenceEvents[bufferIndex], INFINITE);
}

nvrhi::ITexture* DeviceManager_DX12::GetBackBuffer()
{
    return m_rhiSwapChainBuffers[m_SwapChain->GetCurrentBackBufferIndex()];
}

uint32_t DeviceManager_DX12::GetSwapChainIndex()
{
    return m_SwapChain->GetCurrentBackBufferIndex();
}

void DeviceManager_DX12::Present()
{
    auto bufferIndex = m_SwapChain->GetCurrentBackBufferIndex();

    m_SwapChain->Present(m_DeviceParams.vsyncEnabled ? 1 : 0, 0);

    m_FrameFence->SetEventOnCompletion(m_FrameCount, m_FrameFenceEvents[bufferIndex]);
    m_DefaultQueue->Signal(m_FrameFence, m_FrameCount);
    m_FrameCount++;
}

DeviceManager *DeviceManager::Create(void)
{
    return new DeviceManager_DX12();
}

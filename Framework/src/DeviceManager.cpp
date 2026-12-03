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
#include <thread>

#include <applib/DeviceManager.h>

#ifdef _WINDOWS
#include <ShellScalingApi.h>
#endif

static void ErrorCallback_GLFW(int error, const char *description)
{
    fprintf(stderr, "GLFW error: %s\n", description);
    exit(1);
}

static void WindowIconifyCallback_GLFW(GLFWwindow *window, int iconified)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->WindowIconifyCallback(iconified);
}

static void WindowFocusCallback_GLFW(GLFWwindow *window, int focused)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->WindowFocusCallback(focused);
}

static void WindowRefreshCallback_GLFW(GLFWwindow *window)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->WindowRefreshCallback();
}

static void WindowCloseCallback_GLFW(GLFWwindow *window)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->WindowCloseCallback();
}

static void WindowSizeCallback_GLFW(GLFWwindow *window, int width, int height)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->WindowSizeCallback(width, height);
}

static void WindowContentScaleCallback_GLFW(GLFWwindow *window, float xscale, float yscale)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->WindowContentScaleCallback(xscale, yscale);
}

static void KeyCallback_GLFW(GLFWwindow *window, int key, int scancode, int action, int mods)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->KeyboardUpdate(key, scancode, action, mods);
}

static void MousePosCallback_GLFW(GLFWwindow *window, double xpos, double ypos)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->MousePosUpdate(xpos, ypos);
}

static void MouseButtonCallback_GLFW(GLFWwindow *window, int button, int action, int mods)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->MouseButtonUpdate(button, action, mods);
}

static void MouseScrollCallback_GLFW(GLFWwindow *window, double xoffset, double yoffset)
{
    DeviceManager *manager = reinterpret_cast<DeviceManager *>(glfwGetWindowUserPointer(window));
    manager->MouseScrollUpdate(xoffset, yoffset);
}

bool DeviceManager::CreateWindowDeviceAndSwapChain(const DeviceCreationParameters& params, const char *windowTitle)
{
#ifdef _WINDOWS
    // glfwInit makes the process per-monitor DPI aware, this needs to happen before glfwInit in order to override GLFW behavior
    if (!params.enablePerMonitorDPI)
        SetProcessDpiAwareness(PROCESS_DPI_UNAWARE);
#endif

    if (!glfwInit())
    {
        return false;
    }

    this->m_DeviceParams = params;

    this->m_pMessageCallback = params.messageCallback ? params.messageCallback : &DefaultMessageCallback::GetInstance();

    glfwSetErrorCallback(ErrorCallback_GLFW);

    glfwDefaultWindowHints();

    glfwWindowHint(GLFW_REFRESH_RATE, params.refreshRate);

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);

    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);

    glfwWindowHint(GLFW_SCALE_TO_MONITOR, params.enablePerMonitorDPI ? GLFW_TRUE : GLFW_FALSE);

    m_WindowTitle = windowTitle ? windowTitle : "";
    m_Window = glfwCreateWindow(params.backBufferWidth, params.backBufferHeight,
                                m_WindowTitle.c_str(),
                                params.startFullscreen ? glfwGetPrimaryMonitor() : nullptr,
                                nullptr);

    if (m_Window == nullptr)
    {
        return false;
    }

    glfwSetWindowUserPointer(m_Window, this);

    if (params.windowPosX != -1 && params.windowPosY != -1)
    {
        glfwSetWindowPos(m_Window, params.windowPosX, params.windowPosY);
    }

    if (params.startMaximized)
    {
        glfwMaximizeWindow(m_Window);
    }

    if (params.enablePerMonitorDPI)
    {
        glfwGetWindowContentScale(m_Window, &m_DPIScaleFactorX, &m_DPIScaleFactorY);
        glfwSetWindowContentScaleCallback(m_Window, WindowContentScaleCallback_GLFW);
    }

    glfwSetWindowSizeCallback(m_Window, WindowSizeCallback_GLFW);
    glfwSetWindowCloseCallback(m_Window, WindowCloseCallback_GLFW);
    glfwSetWindowRefreshCallback(m_Window, WindowRefreshCallback_GLFW);
    glfwSetWindowFocusCallback(m_Window, WindowFocusCallback_GLFW);
    glfwSetWindowIconifyCallback(m_Window, WindowIconifyCallback_GLFW);
    glfwSetKeyCallback(m_Window, KeyCallback_GLFW);
    glfwSetCursorPosCallback(m_Window, MousePosCallback_GLFW);
    glfwSetMouseButtonCallback(m_Window, MouseButtonCallback_GLFW);
    glfwSetScrollCallback(m_Window, MouseScrollCallback_GLFW);

    // The window can be larger than requested: scaled to the monitor DPI or maximized before the size callback was set
    int windowWidth, windowHeight;
    glfwGetWindowSize(m_Window, &windowWidth, &windowHeight);
    m_DeviceParams.backBufferWidth = uint32_t(windowWidth);
    m_DeviceParams.backBufferHeight = uint32_t(windowHeight);

    if (!CreateDeviceAndSwapChain())
        return false;

    glfwShowWindow(m_Window);
    windowVisible = true;

    return true;
}

void DeviceManager::AddRenderPassToFront(IRenderPass *pRenderPass)
{
    m_vRenderPasses.remove(pRenderPass);
    m_vRenderPasses.push_front(pRenderPass);

    pRenderPass->BackBufferResizing();
    pRenderPass->BackBufferResized(
        m_DeviceParams.backBufferWidth,
        m_DeviceParams.backBufferHeight,
        m_DeviceParams.swapChainSampleCount);
}

void DeviceManager::AddRenderPassToBack(IRenderPass *pRenderPass)
{
    m_vRenderPasses.remove(pRenderPass);
    m_vRenderPasses.push_back(pRenderPass);

    pRenderPass->BackBufferResizing();
    pRenderPass->BackBufferResized(
        m_DeviceParams.backBufferWidth,
        m_DeviceParams.backBufferHeight,
        m_DeviceParams.swapChainSampleCount);
}

void DeviceManager::RemoveRenderPass(IRenderPass *pRenderPass)
{
    m_vRenderPasses.remove(pRenderPass);
}

void DeviceManager::BackBufferResizing()
{
    for (auto it : m_vRenderPasses)
    {
        if(it) it->BackBufferResizing();
    }
}

void DeviceManager::BackBufferResized()
{
    for(auto it : m_vRenderPasses)
    {
        it->BackBufferResized(m_DeviceParams.backBufferWidth,
                              m_DeviceParams.backBufferHeight,
                              m_DeviceParams.swapChainSampleCount);
    }
}

void DeviceManager::Animate(double elapsedTime)
{
    for(auto it : m_vRenderPasses)
    {
        it->Animate(float(elapsedTime));
    }
}

void DeviceManager::Render()
{
    BeginFrame();
    
    for(auto it : m_vRenderPasses)
    {
        it->Render(GetBackBuffer(), GetSwapChainIndex());
    }
}

void DeviceManager::UpdateAverageFrameTime(double elapsedTime)
{
    m_FrameTimeSum += elapsedTime;
    m_NumberOfAccumulatedFrames += 1;
    
    if (m_FrameTimeSum > m_AverageTimeUpdateInterval && m_NumberOfAccumulatedFrames > 0)
    {
        m_AverageFrameTime = m_FrameTimeSum / double(m_NumberOfAccumulatedFrames);
        m_NumberOfAccumulatedFrames = 0;
        m_FrameTimeSum = 0.0;
    }
}

void DeviceManager::RunMessageLoop()
{
    m_PreviousFrameTimestamp = glfwGetTime();

    while(!glfwWindowShouldClose(m_Window))
    {
        glfwPollEvents();

        double curTime = glfwGetTime();
        double elapsedTime = curTime - m_PreviousFrameTimestamp;

        if (windowVisible)
        {
            double animationTime = (m_FixedTimeStep > 0.0) ? m_FixedTimeStep : elapsedTime;
            if (m_StopFrame > 0)
            {
                if (m_AnimatedFrameNum == m_StopFrame)
                    animationTime = 0.0;
                else if (++m_AnimatedFrameNum == m_StopFrame)
                    glfwSetWindowTitle(m_Window, (m_WindowTitle + " - stopped at frame " + std::to_string(m_StopFrame)).c_str());
            }

            Animate(animationTime);
            Render();
            Present();
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(windowVisible ? 0 : 10));

        GetDevice()->runGarbageCollection();

        UpdateAverageFrameTime(elapsedTime);
        m_PreviousFrameTimestamp = curTime;
    }
}

void DeviceManager::GetWindowDimensions(int& width, int& height)
{
    glfwGetWindowSize(m_Window, &width, &height);
}

const DeviceCreationParameters& DeviceManager::GetDeviceParams()
{
    return m_DeviceParams;
}

void DeviceManager::WindowSizeCallback(int width, int height)
{
    // The swap chain is kept while the window is minimized, rendering is paused until it is restored
    windowVisible = width != 0 && height != 0;
    if (!windowVisible)
        return;

    if (uint32_t(width) == m_DeviceParams.backBufferWidth && uint32_t(height) == m_DeviceParams.backBufferHeight)
        return;

    // The render passes release their references to the back buffers before the swap chain is resized
    BackBufferResizing();

    m_DeviceParams.backBufferWidth = width;
    m_DeviceParams.backBufferHeight = height;

    ResizeSwapChain();
    BackBufferResized();
}

void DeviceManager::WindowContentScaleCallback(float xscale, float yscale)
{
    m_DPIScaleFactorX = xscale;
    m_DPIScaleFactorY = yscale;
}

void DeviceManager::KeyboardUpdate(int key, int scancode, int action, int mods)
{
    if (key == -1)
    {
        // filter unknown keys
        return;
    }

    for (auto it = m_vRenderPasses.crbegin(); it != m_vRenderPasses.crend(); it++)
    {
        bool ret = (*it)->KeyboardUpdate(key, scancode, action, mods);
        if (ret)
            break;
    }
}

void DeviceManager::MousePosUpdate(double xpos, double ypos)
{
    xpos /= m_DPIScaleFactorX;
    ypos /= m_DPIScaleFactorY;

    for (auto it = m_vRenderPasses.crbegin(); it != m_vRenderPasses.crend(); it++)
    {
        bool ret = (*it)->MousePosUpdate(xpos, ypos);
        if (ret)
            break;
    }
}

void DeviceManager::MouseButtonUpdate(int button, int action, int mods)
{
    for (auto it = m_vRenderPasses.crbegin(); it != m_vRenderPasses.crend(); it++)
    {
        bool ret = (*it)->MouseButtonUpdate(button, action, mods);
        if (ret)
            break;
    }
}

void DeviceManager::MouseScrollUpdate(double xoffset, double yoffset)
{
    for (auto it = m_vRenderPasses.crbegin(); it != m_vRenderPasses.crend(); it++)
    {
        bool ret = (*it)->MouseScrollUpdate(xoffset, yoffset);
        if (ret)
            break;
    }
}

void DeviceManager::Shutdown()
{
    DestroyDeviceAndSwapChain();

    if (m_Window)
    {
        glfwDestroyWindow(m_Window);
        m_Window = nullptr;
    }

    glfwTerminate();
}

DefaultMessageCallback& DefaultMessageCallback::GetInstance()
{
    static DefaultMessageCallback Instance;
    return Instance;
}

void DefaultMessageCallback::message(nvrhi::MessageSeverity severity, const char* messageText)
{
    const char* severityText = "ERROR";
    switch (severity)
    {
    case nvrhi::MessageSeverity::Info:
        severityText = "INFO";
        break;
    case nvrhi::MessageSeverity::Warning:
        severityText = "WARNING";
        break;
    case nvrhi::MessageSeverity::Error:
        severityText = "ERROR";
        break;
    case nvrhi::MessageSeverity::Fatal:
        severityText = "FATAL ERROR";
        break;
    }

    char buf[4096];
        snprintf(buf, 4096, "%s: %s", severityText, messageText);

#if _WIN32
    OutputDebugStringA(buf);
    OutputDebugStringA("\n");

    if (severity == nvrhi::MessageSeverity::Error || severity == nvrhi::MessageSeverity::Fatal)
    {
        MessageBoxA(0, buf, "Error", MB_ICONERROR);
    }
#else
    fprintf(stderr, "%s\n", buf);
#endif

    if (severity == nvrhi::MessageSeverity::Fatal)
        abort();
}

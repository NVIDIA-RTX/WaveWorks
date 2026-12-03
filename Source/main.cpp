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
#include <applib/DeviceManager.h>

#include "main_state.h"
#include "ui_renderer.h"
#include "sky_renderer.h"
#include "ocean_renderer.h"
#include "quadtree.h"

#include <cstdlib>
#include <cstring>

#ifndef SAFE_DELETE
#define SAFE_DELETE(p)       { if (p) { delete (p);     (p) = nullptr; } }
#endif

// Global variables
MainState*	   g_pMainState = nullptr;
DeviceManager* g_pDeviceManager = nullptr;
UIRenderer*    g_pUIRenderer = nullptr;
SkyRenderer*   g_pSkyRenderer = nullptr;
OceanRenderer* g_pOceanRenderer = nullptr;

#if USE_DX12
#define API_STRING "DX12"
#elif USE_VK
#define API_STRING "Vulkan"
#endif

static const char* windowTitle = "NVIDIA WaveWorks sample (" API_STRING ")";

int main(int argc, char** argv)
{
	g_pMainState = new MainState();

	// Initializing the wind waves simulation parameters & settings
	g_pMainState->windWavesSettings.lateralMultiplier = 1.f;
	g_pMainState->windWavesSettings.uvWarpingAmplitude = 0.03f;
	g_pMainState->windWavesSettings.uvWarpingFrequency = 2.f;

	g_pMainState->windWavesSettings.baseSpectrumSettings.windDirection = { 1.0f, 0.0f };
	g_pMainState->windWavesSettings.baseSpectrumSettings.windSpeed = 4.7f;
	g_pMainState->windWavesSettings.baseSpectrumSettings.windDistance = 0.1f;
	g_pMainState->windWavesSettings.baseSpectrumSettings.windDependency = 1.0f;
	g_pMainState->windWavesSettings.baseSpectrumSettings.spectrumPeaking = 3.3f;
	g_pMainState->windWavesSettings.baseSpectrumSettings.smallWavesCutoffLength = 0.0f;
	g_pMainState->windWavesSettings.baseSpectrumSettings.smallWavesCutoffPower = 0.0f;
	g_pMainState->windWavesSettings.baseSpectrumSettings.amplitudeMultiplier = 1.0f;

	g_pMainState->windWavesSettings.swellSpectrumSettings.windDirection = { 0.0f, 1.0f };
	g_pMainState->windWavesSettings.swellSpectrumSettings.windSpeed = 1.5f;
	g_pMainState->windWavesSettings.swellSpectrumSettings.windDistance = 520.0f;
	g_pMainState->windWavesSettings.swellSpectrumSettings.windDependency = 1.0f;
	g_pMainState->windWavesSettings.swellSpectrumSettings.spectrumPeaking = 10.0f;
	g_pMainState->windWavesSettings.swellSpectrumSettings.smallWavesCutoffLength = 60.0f;
	g_pMainState->windWavesSettings.swellSpectrumSettings.smallWavesCutoffPower = 1.0f;
	g_pMainState->windWavesSettings.swellSpectrumSettings.amplitudeMultiplier = 1.0f;

	g_pMainState->windWavesSettings.foamSettings.foamWhitecapsThreshold = 0.5f;
	g_pMainState->windWavesSettings.foamSettings.foamSpreadSpeed = 2.34f;
	g_pMainState->windWavesSettings.foamSettings.foamRetentionPerSecond = 0.47f;
	g_pMainState->windWavesSettings.foamSettings.foamGenerationRate = 6.0f;
	g_pMainState->windWavesSettings.foamSettings.foamGenerationThreshold = 0.37f;

	g_pMainState->windWavesSettings.simulationPeriod = 1000.0f;
	g_pMainState->windWavesSettings.simulationQuality = WaveWorks::WindWavesSimulationQuality::EXTREME;
	g_pMainState->windWavesSettings.globalTime = 0;
	g_pMainState->windWavesSettings.elapsedTime = 0;
	g_pMainState->windWavesSettings.useBeaufortScale = true;

	// Initializing the local waves simulation settings
	g_pMainState->localWavesSettings.deltaTime = 0;
	g_pMainState->localWavesSettings.simulationQuality = WaveWorks::LocalWavesSimulationQuality::LOCAL_WAVES_512;
	g_pMainState->localWavesSettings.simulationDomainCenter = { 0.0f, 0.0f };
	g_pMainState->localWavesSettings.simulationDomainWorldspaceSize = 200.0f;
	g_pMainState->localWavesSettings.amplitudeMultiplier = 1.0f;
	g_pMainState->localWavesSettings.lateralMultiplier = 1.0f;

	g_pMainState->localWavesSettings.foamSettings.foamWhitecapsThreshold = 0.3f;
	g_pMainState->localWavesSettings.foamSettings.foamGenerationThreshold = 0.6f;
	g_pMainState->localWavesSettings.foamSettings.foamGenerationRate = 10.0f;
	g_pMainState->localWavesSettings.foamSettings.foamSpreadSpeed = 0.3f;
	g_pMainState->localWavesSettings.foamSettings.foamRetentionPerSecond = 0.6f;

	// Initializing device manager
	g_pDeviceManager = DeviceManager::Create();

	// Creating device and swap chain
	DeviceCreationParameters deviceParams;
	deviceParams.backBufferWidth = 1280;
	deviceParams.backBufferHeight = 720;
#if USE_VK
	deviceParams.swapChainFormat = nvrhi::Format::BGRA8_UNORM;
#else
	deviceParams.swapChainFormat = nvrhi::Format::RGBA8_UNORM;
#endif
	deviceParams.swapChainSampleCount = 1;
	deviceParams.swapChainSampleQuality = 0;
	deviceParams.swapChainBufferCount = 2;
	deviceParams.startFullscreen = false;
	deviceParams.enablePerMonitorDPI = true;
	deviceParams.enableDebugRuntime = false;
	deviceParams.enableNvrhiValidationLayer = false;

	// "-debug" enables the D3D12 debug layer / Vulkan validation layer and the NVRHI validation layer.
	// "-fixedTimeStep <seconds>" and "-stopAtFrame <frame>" make every run show the same frames, to compare captures.
	// "-cpuWindWaves" starts with the wind waves simulated on the CPU
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "-debug") == 0)
		{
			deviceParams.enableDebugRuntime = true;
			deviceParams.enableNvrhiValidationLayer = true;
		}
		else if (strcmp(argv[i], "-cpuWindWaves") == 0)
		{
			g_pMainState->bSimulateWindWavesOnCPU = true;
		}
		else if (strcmp(argv[i], "-fixedTimeStep") == 0 && i + 1 < argc)
		{
			g_pDeviceManager->SetFixedTimeStep(atof(argv[++i]));
		}
		else if (strcmp(argv[i], "-stopAtFrame") == 0 && i + 1 < argc)
		{
			g_pDeviceManager->SetStopFrame((uint32_t)strtoul(argv[++i], nullptr, 10));
		}
	}

	if (!g_pDeviceManager->CreateWindowDeviceAndSwapChain(deviceParams, windowTitle))
	{
#if WIN32
		MessageBoxA(NULL, "Cannot initialize the " API_STRING " device with the requested parameters", "Error", MB_OK | MB_ICONERROR);
#else
		fprintf(stderr, "Cannot initialize the " API_STRING " GPU device with the requested parameters\n");
#endif
		return 1;
	}

	// Creating quadtree
	g_pMainState->oceanQuadtreeParameters.minPatchLength = 5.0f;
	g_pMainState->oceanQuadtreeParameters.maxEdgeLength = 10.0f;
	g_pMainState->oceanQuadtreeParameters.cellCount = 64;
	g_pMainState->oceanQuadtreeParameters.meanSeaLevel = 0.0f;
	g_pMainState->oceanQuadtreeParameters.maxLODNumber = 15;
	g_pMainState->oceanQuadtreeParameters.geomorphingDegree = 1.0f;
	g_pMainState->oceanQuadtreeParameters.generateDiamondPattern = false;
	g_pMainState->pOceanQuadtree = new Quadtree(g_pMainState->oceanQuadtreeParameters);

	// Initializing render passes
	g_pUIRenderer = new UIRenderer(g_pDeviceManager, g_pMainState);
	g_pSkyRenderer = new SkyRenderer(g_pDeviceManager, g_pMainState);
	g_pOceanRenderer = new OceanRenderer(g_pDeviceManager, g_pMainState);

	g_pDeviceManager->AddRenderPassToFront(g_pOceanRenderer);
	g_pDeviceManager->AddRenderPassToBack(g_pSkyRenderer);
	g_pDeviceManager->AddRenderPassToBack(g_pUIRenderer);
	g_pOceanRenderer->ResetCameraView();

	g_pUIRenderer->Init();
	g_pSkyRenderer->Init();
	const bool oceanInitialized = g_pOceanRenderer->Init();

	// Main loop
	if (oceanInitialized)
		g_pDeviceManager->RunMessageLoop();
	else
	{
#if WIN32
		MessageBoxA(NULL, "Cannot create the WaveWorks simulations, see the console output", "Error", MB_OK | MB_ICONERROR);
#else
		fprintf(stderr, "Cannot create the WaveWorks simulations\n");
#endif
	}

	// Tearing down
	SAFE_DELETE(g_pUIRenderer);

	g_pSkyRenderer->Shutdown();
	SAFE_DELETE(g_pSkyRenderer);

	g_pOceanRenderer->Shutdown();
	SAFE_DELETE(g_pOceanRenderer);

	SAFE_DELETE(g_pMainState->pOceanQuadtree);
	SAFE_DELETE(g_pMainState);

	g_pDeviceManager->Shutdown();
	SAFE_DELETE(g_pDeviceManager);

	return oceanInitialized ? 0 : 1;
}

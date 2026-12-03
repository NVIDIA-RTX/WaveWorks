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

#include "../Libraries/WaveWorks/Include/WaveWorks.h"
#include "Camera.h"
#include "quadtree.h"
#include "waveworks_integration.h"

#include <nvrhi/nvrhi.h>

#include <stdio.h>
#include <assert.h>

#ifndef MAINSTATE
#define MAINSTATE

// Markers showing the water surface read back on a grid around the camera
enum { NumMarkersXY = 64, NumMarkers = NumMarkersXY*NumMarkersXY };
constexpr float kMarkerSpacing = 2.0f; // in meters

struct MainState
{
	WaveWorks::WindWavesSimulationSettings windWavesSettings;
	WaveWorks::LocalWavesSimulationSettings localWavesSettings;
	bool bSimulateWindWavesOnCPU = false; // the CPU backend of the wind waves simulation, instead of the GPU one
	float fWindWavesCPUTime = 0.0f;       // of a simulation step with the CPU backend, in milliseconds
	int iCPUThreadNum = 0;                // that run the CPU tasks
	bool bSimulateLocalWaves = false;
	bool bNeedToResetLocalWaves = false;
	bool bNeedToAddLocalWavesDisturbance = false;

	Quadtree*                          pOceanQuadtree;
	QuadtreeParams                     oceanQuadtreeParameters;
	QuadtreeStats                      oceanQuadtreeStats;

	// Animation & rendering state
	nvrhi::TextureHandle hDepthBufferTexture;
	nvrhi::TextureHandle hDynamicSkyDomeTexture;

	FPSCamera Camera;
	float fCameraClipNear = 0.1f;
	float fCameraClipFar = 100000.0f;
	bool bBoat = false;
	bool bNeedToUpdateSky = true;
	float fBaseWindDirection = 45.0f;
	float fSwellWindDirection = -18.0f;
	float fTessellationAmount = 1.0f;
	float fTessellationOffset = 0.0f;

	float fBoatX = 0;
	float fBoatY = 0;

	// Rendering variables
	bool bRenderWireframe = false;
	bool bRenderWater = true;
	bool bRenderSky = true;
	bool bUseDynamicSky = true;
	bool bSimulateWater = true;
	float fSunAngle = 20.0f; // sun elevation in degrees for the atmosphere model, see GetSunAngle
    float fSunSize = 1.0f; // in degrees
	float fBeckmannRoughness = 0.00001f;
	float fSunIntensity = 1.0f;
	float fWaterTurbidity = 0.4f;  // from clear arctic water at 0 to a turbid river at 1, 0.4 is open ocean water
	float fWaterVisibility = 0.0f; // for the turbidity, in meters
	bool bUseMicrofacetFresnel = true;
	bool bUseMicrofacetSpecular = true;
	bool bUseMicrofacetReflection = true;

	// Readbacks of the water surface, shown as markers
	int iReadbackMode = 0;                     // 0: off, 1: asynchronous, 2: synchronous, waiting for the GPU every frame
	bool bReadbackLateralDisplacements = true; // markers follow the water particles sideways, otherwise they stay at their grid points
	int iReadbackLatency = 0;                  // of the results shown, in frames
	float fReadbackMaxOffset = 0.0f;           // largest horizontal distance between a surface point read back and its grid point, in meters
	
	bool bShowCascades = false;
	bool bNeedToUpdateQuadtreeProperties = false;

	double dTotalTime = 0;
	float  fElapsedTime = 0;

	// Sun elevation in degrees, the static sky dome texture is used with a fixed one
	static constexpr float kSkyDomeSunAngle = 45.0f;
	float GetSunAngle() const { return bUseDynamicSky ? fSunAngle : kSkyDomeSunAngle; }
};
#endif //MAINSTATE

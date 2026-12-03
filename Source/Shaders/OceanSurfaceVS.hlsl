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

// ---------------------------------------------------------------------------
// Global structs
// ---------------------------------------------------------------------------

struct WAVEWORKS_VERTEX_INPUT
{
	float2 vertexPos2D								: POSITION;
	uint   instanceID                               : SV_InstanceID;
};

struct VS_OUTPUT
{
	float4 worldspacePosition                       : VSO;
};

// ---------------------------------------------------------------------------
// Global variables
// ---------------------------------------------------------------------------
struct PerInstanceElement
{
	float2 patchWorldspaceOrigin;
	float  patchWorldspaceScale;
	float  patchMorphConstantAndSign;
};

cbuffer OCEAN_VS_CBUFFER_PERINSTANCE                : register(b0)
{
	PerInstanceElement g_perInstanceData[4096];
};

cbuffer OCEAN_VS_HS_DS_CBUFFER                      : register(b1)
{
	float4x4       g_matViewProj;

	float3         g_eyePos;
	float          g_meanOceanLevel;

	float          g_useDiamondPattern;
	float          g_dynamicTesselationAmount;
	float          g_staticTesselationOffset;
	float          g_cascade0UVScale;

	float          g_cascade1UVScale;
	float          g_cascade2UVScale;
	float          g_cascade3UVScale;
	float          g_cascade0UVOffset;

	float          g_cascade1UVOffset;
	float          g_cascade2UVOffset;
	float          g_cascade3UVOffset;
	float          g_UVWarpingAmplitude;

	float          g_UVWarpingFrequency;
	float          g_localWavesSimulationDomainWorldspaceSize;
	float2         g_localWavesSimulationDomainWorldspaceCenter;
};

// ---------------------------------------------------------------------------
// Helper functions
// ---------------------------------------------------------------------------

float3 WaveWorks_GetUndisplacedVertexWorldPosition(WAVEWORKS_VERTEX_INPUT In)
{
	float2 vertexPos2D = In.vertexPos2D;
	PerInstanceElement instanceData = g_perInstanceData[In.instanceID];

	// Use geo-morphing in 2D on the plane to smooth away LOD boundaries.
	float geomorphConstant = abs(instanceData.patchMorphConstantAndSign);
	float geomorphSign = -sign(instanceData.patchMorphConstantAndSign);
	if (geomorphSign == 0.0) geomorphSign = 1.0;
	float2 geomorphOffset = geomorphSign.xx;

	// Calculating origin and target positions for geomorphing iteratively, 
	// as the geomorphing can morph vertices multiple (up to 4) levels down
	float geomorphScale = 1.0;
	float2 vertexPos2DSrc = vertexPos2D;
	float2 vertexPos2DTarget = vertexPos2D;
	float geomorphAmount = 0.0;

	for (int geomorphCurrentLevel = 0; geomorphCurrentLevel < 4; geomorphCurrentLevel++)
	{
		if (g_useDiamondPattern == 0)
		{
			float2 intpart;
			float2 rempart = modf(0.5*geomorphScale*vertexPos2DSrc, intpart);

			if (rempart.x == 0.5) vertexPos2DTarget.x = vertexPos2DSrc.x + geomorphOffset.x;
			if (rempart.y == 0.5) vertexPos2DTarget.y = vertexPos2DSrc.y + geomorphOffset.y;
		}
		else
		{
			// Calculating target vertex positions is more complicated for diamond pattern
			float2 intpart;
			float2 rempart = modf(0.25*geomorphScale*vertexPos2DSrc, intpart);
			float2 mirror = float2(1.0, 1.0);

			if (rempart.x > 0.5)
			{
				rempart.x = 1.0 - rempart.x;
				mirror.x = -mirror.x;
			}
			if (rempart.y > 0.5)
			{
				rempart.y = 1.0 - rempart.y;
				mirror.y = -mirror.y;
			}

			if (rempart.x == 0.25 && rempart.y == 0.25) vertexPos2DTarget.xy = vertexPos2DSrc.xy - geomorphOffset*mirror;
			else if (rempart.x == 0.25)                 vertexPos2DTarget.x = vertexPos2DSrc.x + geomorphOffset.x*mirror.x;
			else if (rempart.y == 0.25)                 vertexPos2DTarget.y = vertexPos2DSrc.y + geomorphOffset.y*mirror.y;
		}

		// Calculating target geomorphing LOD
		float3 worldspacePos = float3(vertexPos2DTarget * instanceData.patchWorldspaceScale + instanceData.patchWorldspaceOrigin, g_meanOceanLevel);
		float3 eyeVec = worldspacePos - g_eyePos;
		float d = length(eyeVec);
		float geomorphTargetLevel = log2(d * geomorphConstant) + 1.0;

		geomorphAmount = saturate(2.0 * (geomorphTargetLevel - float(geomorphCurrentLevel)));

		if (geomorphAmount < 1.0)
		{
			break;
		}
		else
		{
			vertexPos2DSrc = vertexPos2DTarget;
			geomorphScale *= 0.5;

			if (g_useDiamondPattern > 0)
			{
				geomorphOffset *= -2.0;
			}
			else
			{
				geomorphOffset *= 2.0;
			}
		}
	}

	// Lerping 
	vertexPos2D = lerp(vertexPos2DSrc, vertexPos2DTarget, geomorphAmount);

	// Transforming the patch vertices to worldspace
	return float3(vertexPos2D.xy * instanceData.patchWorldspaceScale + instanceData.patchWorldspaceOrigin, g_meanOceanLevel);
}

// ---------------------------------------------------------------------------
// Vertex shader
// ---------------------------------------------------------------------------
VS_OUTPUT main(WAVEWORKS_VERTEX_INPUT In)
{
	VS_OUTPUT Output;
	Output.worldspacePosition = float4(WaveWorks_GetUndisplacedVertexWorldPosition(In), 1.0);
	return Output; 
}

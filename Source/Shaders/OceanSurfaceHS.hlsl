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
struct VS_OUTPUT 
{
	float4 worldspacePosition                       : VSO;
};

struct HS_CONSTANTOUTPUT
{
	float edgeTessFactors[3]                        : SV_TessFactor; 
	float insideTessFactor                          : SV_InsideTessFactor;
};

struct HS_OUTPUT
{
	float4 worldspacePosition                       : HSO;
};

// ---------------------------------------------------------------------------
// Global variables
// ---------------------------------------------------------------------------
cbuffer OCEAN_VS_HS_DS_CBUFFER : register(b1)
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
float WaveWorks_GetEdgeTessellationFactor(float4 vertex1, float4 vertex2)
{
	float3 edgeCenter = 0.5 * (vertex1.xyz + vertex2.xyz);
	float  edgeLength = length(vertex1.xyz - vertex2.xyz);
	float  distanceToEdge = length(g_eyePos - edgeCenter);
	return g_staticTesselationOffset + g_dynamicTesselationAmount * edgeLength / distanceToEdge;
}

// ---------------------------------------------------------------------------
// Hull constant shader
// ---------------------------------------------------------------------------

HS_CONSTANTOUTPUT HS_Constant( InputPatch<VS_OUTPUT, 3> I )
{
	HS_CONSTANTOUTPUT Output;
	Output.edgeTessFactors[0] = WaveWorks_GetEdgeTessellationFactor(I[1].worldspacePosition, I[2].worldspacePosition);
	Output.edgeTessFactors[1] = WaveWorks_GetEdgeTessellationFactor(I[2].worldspacePosition, I[0].worldspacePosition);
	Output.edgeTessFactors[2] = WaveWorks_GetEdgeTessellationFactor(I[0].worldspacePosition, I[1].worldspacePosition);
	Output.insideTessFactor = (Output.edgeTessFactors[0] + Output.edgeTessFactors[1] + Output.edgeTessFactors[2]) / 3.0;
	return Output;
}

// ---------------------------------------------------------------------------
// Hull shader
// ---------------------------------------------------------------------------
[domain("tri")]
[partitioning("fractional_odd")]
[outputtopology("triangle_cw")]
[patchconstantfunc("HS_Constant")]
[outputcontrolpoints(3)]
HS_OUTPUT main( InputPatch<VS_OUTPUT, 3> I, uint uCPID : SV_OutputControlPointID )
{
	HS_OUTPUT Output;
	Output.worldspacePosition = float4(I[uCPID].worldspacePosition);
	return Output;
}

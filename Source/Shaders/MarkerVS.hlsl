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

struct MARKER_VERTEX_INPUT
{
	float4 vPos										: POSITION;
	float4 vPerInstanceData							: PERINSTANCEDATA; 
};

struct VS_OUTPUT
{
	float4 vClipPos                                 : SV_Position;
	float3 vLocalPos								: TEXCOORD0;
};

// ---------------------------------------------------------------------------
// Global variables
// ---------------------------------------------------------------------------

cbuffer VS_CBUFFER_APP								: register(b0)
{
	float4x4 g_matViewProj;
};


// ---------------------------------------------------------------------------
// Vertex shader
// ---------------------------------------------------------------------------

VS_OUTPUT main(MARKER_VERTEX_INPUT In)
{
	VS_OUTPUT Output ;
	Output.vLocalPos = In.vPos.xyz;
	Output.vClipPos = mul(g_matViewProj, float4(In.vPos.xyz + In.vPerInstanceData.xyz, 1.0));
	return Output;
}

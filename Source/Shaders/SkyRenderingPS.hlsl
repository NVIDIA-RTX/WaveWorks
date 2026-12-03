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
	float4 vClipPos									: SV_Position;
	float2 vTexCoord								: TEXCOORD0;
	float3 vEyeToPixel								: TEXCOORD1;
};

// ---------------------------------------------------------------------------
// Global variables
// ---------------------------------------------------------------------------

cbuffer PS_CBUFFER									: register (b1)
{
	float3 g_sunDirection;
	float g_sunIntensity;
	float g_skyRotation;
	float g_rayleighScattering;
	float g_mieScattering;
	float g_useDynamicSkyTexture;
    float g_sunSize;
    float3 dummy0;
}

Texture2D g_textureDynamicSkyDome					: register(t0);
SamplerState g_samplerBilinear						: register(s0);

// ---------------------------------------------------------------------------
// Helper functions
// ---------------------------------------------------------------------------

float3 ToneMapping(float3 color)
{
	float A = 0.22;
	float B = 0.30;
	float C = 0.1;
	float D = 0.2;
	float E = 0.01;
	float F = 0.3;
	return ((color*(A*color + C*B) + D*E) / (color*(A*color + B) + D*F)) - E / F;
}

#define PI 3.141592

// ---------------------------------------------------------------------------
// Pixel shader
// ---------------------------------------------------------------------------
float4 main(VS_OUTPUT In) : SV_Target
{
	
	float3 V = normalize(In.vEyeToPixel);
	float3 L = normalize(g_sunDirection);

    // Adjusting L vector to take area of the light in account
    float3 ctr = V - L;
    float ctrl = length(ctr);
    float s = sin(g_sunSize);
    if (ctrl > s) ctr = normalize(ctr) * s;
    L += ctr;
    L = normalize(L);

    float sun_disk = dot(V, L) > 0.999999 ? 0.25 : 0.0;

	// Getting sky color
	float2 uv = (V.xy / (1.0 + V.z))*(0.5 / 1.5) + 0.5;
	float3 sky_color = g_textureDynamicSkyDome.Sample(g_samplerBilinear, uv).rgb;
	sky_color *= g_sunIntensity;
	
	// Getting sun color
	float3 sun_color = g_textureDynamicSkyDome.Sample(g_samplerBilinear, uv).rgb * g_sunIntensity * sun_disk * 100.0;

	// Combining sky clolr and sun disk
	float3 color = sky_color + sun_color;

	float ExposureBias = 1.0;
	float3 curr = ToneMapping(ExposureBias*color);

	float3 whiteScale = 1.0 / ToneMapping(3.0);
	color = curr * whiteScale;

	color = pow(color, 1 / 2.2);
	return float4(color, 1.0);
} 

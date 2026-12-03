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

#pragma once

#include "../Libraries/WaveWorks/Include/WaveWorks_FloatTypes.h"

#include <cstdint>
#include <math.h>

// The vector math of the sample, on the vector types of the WaveWorks API

// Implicit row major
struct float4x4
{
    float _11, _12, _13, _14;
    float _21, _22, _23, _24;
    float _31, _32, _33, _34;
    float _41, _42, _43, _44;
};

inline WaveWorks::float2 make_float2(float x, float y) { return { x, y }; }
inline WaveWorks::float3 make_float3(float x, float y, float z) { return { x, y, z }; }
inline WaveWorks::float3 make_float3(const WaveWorks::float4& a) { return { a.x, a.y, a.z }; }
inline WaveWorks::float4 make_float4(float x, float y, float z, float w) { return { x, y, z, w }; }
inline WaveWorks::float4 make_float4(const WaveWorks::float3& a, float w) { return { a.x, a.y, a.z, w }; }

inline WaveWorks::float2 operator+(const WaveWorks::float2& a, const WaveWorks::float2& b) { return { a.x + b.x, a.y + b.y }; }
inline WaveWorks::float3 operator+(const WaveWorks::float3& a, const WaveWorks::float3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline WaveWorks::float4 operator+(const WaveWorks::float4& a, const WaveWorks::float4& b) { return { a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w }; }

inline WaveWorks::float2 operator-(const WaveWorks::float2& a, const WaveWorks::float2& b) { return { a.x - b.x, a.y - b.y }; }
inline WaveWorks::float3 operator-(const WaveWorks::float3& a, const WaveWorks::float3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline WaveWorks::float4 operator-(const WaveWorks::float4& a, const WaveWorks::float4& b) { return { a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w }; }

inline WaveWorks::float2 operator*(const WaveWorks::float2& b, const float s) { return { s * b.x, s * b.y }; }
inline WaveWorks::float3 operator*(const float s, const WaveWorks::float3& b) { return { s * b.x, s * b.y, s * b.z }; }
inline WaveWorks::float4 operator*(const float s, const WaveWorks::float4& b) { return { s * b.x, s * b.y, s * b.z, s * b.w }; }

inline WaveWorks::float2& operator+=(WaveWorks::float2& a, const WaveWorks::float2& b) { a.x += b.x; a.y += b.y; return a; }
inline WaveWorks::float3& operator+=(WaveWorks::float3& a, const WaveWorks::float3& b) { a.x += b.x; a.y += b.y; a.z += b.z; return a; }
inline WaveWorks::float4& operator+=(WaveWorks::float4& a, const WaveWorks::float4& b) { a.x += b.x; a.y += b.y; a.z += b.z; a.w += b.w; return a; }

inline WaveWorks::float2& operator*=(WaveWorks::float2& a, const float b) { a.x *= b; a.y *= b; return a; }
inline WaveWorks::float3& operator*=(WaveWorks::float3& a, const float b) { a.x *= b; a.y *= b; a.z *= b; return a; }
inline WaveWorks::float4& operator*=(WaveWorks::float4& a, const float b) { a.x *= b; a.y *= b; a.z *= b; a.w *= b; return a; }

inline float length(const WaveWorks::float2& a) { return sqrtf(a.x * a.x + a.y * a.y); }
inline float length(const WaveWorks::float3& a) { return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float length(const WaveWorks::float4& a) { return sqrtf(a.x * a.x + a.y * a.y + a.z * a.z + a.w * a.w); }

inline WaveWorks::float2 normalize(const WaveWorks::float2& a) { float f = length(a); if (f == 0) f = 1.0f; return { a.x / f, a.y / f }; }
inline WaveWorks::float3 normalize(const WaveWorks::float3& a) { float f = length(a); if (f == 0) f = 1.0f; return { a.x / f, a.y / f, a.z / f }; }
inline WaveWorks::float4 normalize(const WaveWorks::float4& a) { float f = length(a); if (f == 0) f = 1.0f; return { a.x / f, a.y / f, a.z / f, a.w / f }; }
inline WaveWorks::float3 cross(const WaveWorks::float3& a, const WaveWorks::float3& b) { return { (a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x) }; }
inline float dot(const WaveWorks::float3& a, const WaveWorks::float3& b) { return { a.x * b.x + a.y * b.y + a.z * b.z }; }

inline float4x4 identity() { return { /*row1*/1.0f, 0, 0, 0, /*row2*/0, 1.0f, 0, 0, /*row3*/0, 0, 1.0f, 0, /*row4*/0, 0, 0, 1.0f }; }

inline float4x4 operator*(const float4x4& a, const float4x4& b)
{
    float4x4 result;
    for (uint32_t i = 0; i < 4; i++)
    {
        for (uint32_t j = 0; j < 4; j++)
        {
            float temp = 0;
            for (uint32_t k = 0; k < 4; k++)
            {
                temp += (&a._11)[k * 4 + j] * (&b._11)[i * 4 + k];
            }
            (&result._11)[i * 4 + j] = temp;
        }
    }
    return result;
}

inline WaveWorks::float4 operator*(const float4x4& b, const WaveWorks::float4& a)
{
    WaveWorks::float4 result;
    uint32_t i, k;
    float temp;
    for (i = 0; i < 4; ++i)
    {
        temp = 0;
        for (k = 0; k < 4; ++k)
        {
            temp += (&b._11)[k * 4 + i] * (&a.x)[k];
        }
        (&result.x)[i] = temp;
    }
    return result;
}

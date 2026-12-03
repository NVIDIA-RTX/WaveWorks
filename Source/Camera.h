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

#include "vector_math.h"
#include <applib/DeviceManager.h>

#include <map>

// FPS-style camera
class FPSCamera
{
public:
    void SetProjection(float fovy, float aspect, float znear, float zfar);
	void LookAt(WaveWorks::float3 posCamera, WaveWorks::float3 posTarget, WaveWorks::float3 up = { 0.f, 1.f, 0.f });
	void SetSpeeds(float movementSpeed, float rotationSpeed) { moveSpeed = movementSpeed; rotateSpeed = rotationSpeed; }

    void KeyboardUpdate(int key, int scancode, int action, int mods);
    void MousePosUpdate(double xpos, double ypos);
    void MouseButtonUpdate(int button, int action, int mods);
    void Animate(float deltaT);


	WaveWorks::float3 GetCameraPosition() const { return cameraPos; }
	float4x4 GetProjection()  const { return matProjection; }
	float4x4 GetWorldToView() const { return matWorldToView; }
	float4x4 GetWorldToClip() const { return matWorldToClip; }

protected:
	void updateWorldToView();
	void updateWorldToClip();

	float4x4 matWorldToView;    // transform from world space to screen UV [0, 1]
	float4x4 matProjection;     // projection matrix (view space to clip space)
	float4x4 matWorldToClip;    // transform from world space to clip space [-1, 1] (WorldToView * Projection)

    float moveSpeed = 1.f;      // movement speed in units/second
    float rotateSpeed = .005f;  // mouse sensitivity in radians/pixel

	WaveWorks::float2 mousePos;
	WaveWorks::float2 mousePosPrev;

	WaveWorks::float3 cameraPos;   // in worldspace
	WaveWorks::float3 cameraDir;   // normalized
	WaveWorks::float3 cameraUp;    // normalized
	WaveWorks::float3 cameraRight; // normalized

    typedef enum
    {
        MoveUp,
        MoveDown,
        MoveLeft,
        MoveRight,
        MoveForward,
        MoveBackward,

        YawRight,
        YawLeft,
        PitchUp,
        PitchDown,
        RollLeft,
        RollRight,

        SpeedUp,
        SlowDown,

        KeyboardControlCount,
    } KeyboardControls;

    typedef enum
    {
        Left,
        Middle,
        Right,

        MouseButtonCount,
        MouseButtonFirst = Left,
    } MouseButtons;

    const std::map<int, int> keyboardMap = {
        { GLFW_KEY_E, KeyboardControls::MoveUp },
        { GLFW_KEY_Q, KeyboardControls::MoveDown },
        { GLFW_KEY_A, KeyboardControls::MoveLeft },
        { GLFW_KEY_D, KeyboardControls::MoveRight },
        { GLFW_KEY_W, KeyboardControls::MoveForward },
        { GLFW_KEY_S, KeyboardControls::MoveBackward },
        { GLFW_KEY_LEFT, KeyboardControls::YawLeft },
        { GLFW_KEY_RIGHT, KeyboardControls::YawRight },
        { GLFW_KEY_UP, KeyboardControls::PitchUp },
        { GLFW_KEY_DOWN, KeyboardControls::PitchDown },
        { GLFW_KEY_Z, KeyboardControls::RollLeft },
        { GLFW_KEY_C, KeyboardControls::RollRight },
        { GLFW_KEY_LEFT_SHIFT, KeyboardControls::SpeedUp },
        { GLFW_KEY_RIGHT_SHIFT, KeyboardControls::SpeedUp },
        { GLFW_KEY_LEFT_CONTROL, KeyboardControls::SlowDown },
        { GLFW_KEY_RIGHT_CONTROL, KeyboardControls::SlowDown },
    };

    const std::map<int, int> mouseButtonMap = {
        { GLFW_MOUSE_BUTTON_LEFT, MouseButtons::Left },
        { GLFW_MOUSE_BUTTON_MIDDLE, MouseButtons::Middle },
        { GLFW_MOUSE_BUTTON_RIGHT, MouseButtons::Right },
    };

    std::array<bool, KeyboardControls::KeyboardControlCount> keyboardState = { false };
    std::array<bool, MouseButtons::MouseButtonCount> mouseButtonState = { false };

private:
	float4x4 perspective(const float fovy, const float aspect, const float zNear, const float zFar);
	float4x4 lookAtLH(const WaveWorks::float3& eyePos, const WaveWorks::float3& targetPoint, const WaveWorks::float3& eyeUp);
	float4x4 rotate(const float rotAngle, const WaveWorks::float3& rotAxis);
};

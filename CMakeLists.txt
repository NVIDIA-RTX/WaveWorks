#
# Copyright (c) 2026, NVIDIA CORPORATION. All rights reserved.
#
# Permission is hereby granted, free of charge, to any person obtaining a
# copy of this software and associated documentation files (the "Software"),
# to deal in the Software without restriction, including without limitation
# the rights to use, copy, modify, merge, publish, distribute, sublicense,
# and/or sell copies of the Software, and to permit persons to whom the
# Software is furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in
# all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL
# THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
# FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
# DEALINGS IN THE SOFTWARE.
#

cmake_minimum_required(VERSION 3.16)

project(WaveWorks LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

set(CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

#
# Build options
#

set(LIBRARY_OUTPUT_PATH "${CMAKE_BINARY_DIR}/bin")
set(EXECUTABLE_OUTPUT_PATH "${CMAKE_BINARY_DIR}/bin")

#
# Media
#

set(MEDIA_FOLDER "${CMAKE_CURRENT_SOURCE_DIR}/media")

#
# Dependencies
#

# NVRHI requires Vulkan headers 1.4.318 or newer; the WaveWorks library also needs the Vulkan SDK DXC for SPIR-V
find_package(Vulkan 1.4.318 REQUIRED)

# DirectX-Headers, which NVRHI fetches for D3D12, includes CTest: its dashboard targets show up unless testing is off
set(BUILD_TESTING OFF CACHE BOOL "" FORCE)

set(NVRHI_WITH_DX11 OFF CACHE BOOL "" FORCE)
set(NVRHI_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(nvrhi)
foreach(directx_target DirectX-Headers DirectX-Guids)
    if (TARGET ${directx_target})
        set_target_properties(${directx_target} PROPERTIES FOLDER "External")
    endif()
endforeach()

add_subdirectory(Libraries/WaveWorks)

set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
add_subdirectory(External/glfw)
set_target_properties(glfw PROPERTIES FOLDER "External")
# GLFW always adds update_mappings, a maintenance target that regenerates the gamepad mappings in its sources
if (TARGET update_mappings)
    set_target_properties(update_mappings PROPERTIES FOLDER "External")
endif()

add_library(imgui STATIC
    External/imgui/imgui.cpp
    External/imgui/imgui_draw.cpp
    External/imgui/imgui_tables.cpp
    External/imgui/imgui_widgets.cpp)
target_include_directories(imgui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/External")
set_target_properties(imgui PROPERTIES FOLDER "External")

add_subdirectory(Framework)

#
# General compiler settings
#

if(MSVC)
    add_compile_options(
        # Use warning level recommended for production purposes.
        /W3
    )

    add_compile_definitions(
        # Make sure WinDef.h does not define min and max macros which
        # will conflict with std::min() and std::max().
        NOMINMAX

        # Make sure the constants in <math.h> get defined.
        _USE_MATH_DEFINES
    )
endif()

#
# Build example
#

add_subdirectory(Source)

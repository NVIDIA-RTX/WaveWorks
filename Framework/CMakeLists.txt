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

set(applib_sources_common
    include/applib/DeviceManager.h
    src/DeviceManager.cpp)

set(applib_definitions_common
    NOMINMAX
    STRICT
    _CRT_SECURE_NO_WARNINGS)

if (WIN32)
    add_library(applib_d3d12 STATIC src/DeviceManager_DX12.cpp ${applib_sources_common})
    target_include_directories(applib_d3d12 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
    target_link_libraries(applib_d3d12 PUBLIC nvrhi nvrhi_d3d12 glfw PRIVATE dxgi shcore)
    target_compile_definitions(applib_d3d12 PUBLIC
                               USE_DX=1 USE_DX12=1 USE_VK=0
                               GLFW_EXPOSE_NATIVE_WIN32
                               ${applib_definitions_common})
    set_target_properties(applib_d3d12 PROPERTIES FOLDER "Framework")
endif()

add_library(applib_vk STATIC src/DeviceManager_VK.cpp ${applib_sources_common})
target_include_directories(applib_vk PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(applib_vk PUBLIC nvrhi nvrhi_vk glfw Vulkan::Headers)
target_compile_definitions(applib_vk PUBLIC
                           USE_DX=0 USE_DX12=0 USE_VK=1
                           ${applib_definitions_common})
if (WIN32)
    target_link_libraries(applib_vk PRIVATE shcore)
    target_compile_definitions(applib_vk PUBLIC GLFW_EXPOSE_NATIVE_WIN32)
endif()
set_target_properties(applib_vk PROPERTIES FOLDER "Framework")

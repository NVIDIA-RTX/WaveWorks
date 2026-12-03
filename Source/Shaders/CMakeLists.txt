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

# shader source files (extension is .hlsl)

set (SHADER_SOURCE_FILES
    FullscreenVS
    ImGUIPS
    ImGUIVS
    MarkerPS
    MarkerVS
    MipmapGenerationPS
    OceanSurfaceDS
    OceanSurfaceHS
    OceanSurfacePS
    OceanSurfaceVS
    SkyRenderingPS
    SkyRenderingVS
    SkyUpdatePS
)

set(bytecode_dir "${CMAKE_CURRENT_BINARY_DIR}/bytecode")

file(MAKE_DIRECTORY "${bytecode_dir}")

# Shader stage is encoded in the last two letters of the shader name
function(get_shader_profile SHADER PROFILE)
    string(LENGTH "${SHADER}" length)
    math(EXPR stage_start "${length} - 2")
    string(SUBSTRING "${SHADER}" ${stage_start} 2 stage)
    string(TOLOWER "${stage}" stage)
    set(${PROFILE} "${stage}_6_0" PARENT_SCOPE)
endfunction()

#
# DX12: DXIL from the Windows SDK DXC, which ships dxil.dll to sign the bytecode
#

if (WIN32)

    find_package(DXCdxil REQUIRED)

    set(dx_headers "")
    foreach(shader ${SHADER_SOURCE_FILES})

        set(infile "${CMAKE_CURRENT_SOURCE_DIR}/${shader}.hlsl")
        set(fheader "${bytecode_dir}/${shader}_dx.h")
        get_shader_profile(${shader} smodel)

        add_custom_command(
            OUTPUT "${fheader}"
            COMMAND "${DXC_DXIL_EXECUTABLE}" -nologo "${infile}" -E main -T ${smodel} -Vn ${shader}_bytecode_dx -Fh "${fheader}"
            MAIN_DEPENDENCY "${infile}"
            DEPENDS "${DXC_DXIL_EXECUTABLE}"
            VERBATIM
        )
        list(APPEND dx_headers "${fheader}")
    endforeach()

    add_custom_target(example_d3d12_shaders DEPENDS ${dx_headers})
    set_target_properties(example_d3d12_shaders PROPERTIES FOLDER "Sample")
endif()

#
# Vulkan: SPIR-V from the Vulkan SDK DXC
#

if (WAVEWORKS_DXC_CUSTOM_PATH)
    find_program(DXC_SPIRV_EXECUTABLE "${WAVEWORKS_DXC_CUSTOM_PATH}")
else()
    find_program(DXC_SPIRV_EXECUTABLE dxc HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin")
endif()
if (NOT DXC_SPIRV_EXECUTABLE)
    message(FATAL_ERROR "Can't find DXC with SPIR-V support: install the Vulkan SDK or set WAVEWORKS_DXC_CUSTOM_PATH.")
endif()

set(register_shifts -fvk-t-shift 0 0 -fvk-s-shift 128 0 -fvk-b-shift 256 0 -fvk-u-shift 384 0)

set(vk_headers "")
foreach(shader ${SHADER_SOURCE_FILES})

    set(infile "${CMAKE_CURRENT_SOURCE_DIR}/${shader}.hlsl")
    set(fheader "${bytecode_dir}/${shader}_vk.h")
    get_shader_profile(${shader} smodel)

    add_custom_command(
        OUTPUT "${fheader}"
        COMMAND "${DXC_SPIRV_EXECUTABLE}" -nologo "${infile}" -E main -T ${smodel} -spirv -Vn ${shader}_bytecode_vk -Fh "${fheader}" ${register_shifts}
        MAIN_DEPENDENCY "${infile}"
        DEPENDS "${DXC_SPIRV_EXECUTABLE}"
        VERBATIM
    )
    list(APPEND vk_headers "${fheader}")
endforeach()

add_custom_target(example_vk_shaders DEPENDS ${vk_headers})
set_target_properties(example_vk_shaders PROPERTIES FOLDER "Sample")

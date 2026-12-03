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

find_package(PackageHandleStandardArgs)

if (WIN32 AND NOT DEFINED DXC_DXIL_EXECUTABLE)

    # the DXC built for the host comes first: on ARM64, the x64 one runs emulated
    if (CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "ARM64")
        set(winsdk_host_archs arm64 x64)
    else()
        set(winsdk_host_archs x64)
    endif()

    # locate Win 10 kits
    get_filename_component(kit10_dir "[HKEY_LOCAL_MACHINE\\SOFTWARE\\Microsoft\\Windows Kits\\Installed Roots;KitsRoot10]" REALPATH)
    file(GLOB W10SDK_VERSIONS RELATIVE ${kit10_dir}/Include ${kit10_dir}/Include/10.*)          # enumerate pre-release and not yet known release versions
    list(APPEND W10SDK_VERSIONS "10.0.15063.0" "10.0.16299.0" "10.0.17134.0")   # enumerate well known release versions
    list(REMOVE_DUPLICATES W10SDK_VERSIONS)
    list(SORT W10SDK_VERSIONS)  # sort from low to high
    list(REVERSE W10SDK_VERSIONS) # reverse to start from high

    foreach(W10SDK_VER ${W10SDK_VERSIONS})

        set(WINSDK_PATHS "")
        foreach(host_arch ${winsdk_host_archs})
            list(APPEND WINSDK_PATHS "${kit10_dir}/bin/${W10SDK_VER}/${host_arch}" "C:/Program Files (x86)/Windows Kits/10/bin/${W10SDK_VER}/${host_arch}" "C:/Program Files/Windows Kits/10/bin/${W10SDK_VER}/${host_arch}")
        endforeach()

        # only the Windows SDK, whose DXC ships dxil.dll: the Vulkan SDK installer puts its own DXC in PATH
        find_program(DXC_DXIL_EXECUTABLE dxc PATHS ${WINSDK_PATHS} NO_DEFAULT_PATH)

        if (EXISTS ${DXC_DXIL_EXECUTABLE})

            set(DXC_DXIL_VERSION "${W10SDK_VER}")
            break()
        endif()

    endforeach()
endif()

include(FindPackageHandleStandardArgs)

find_package_handle_standard_args(DXCdxil
    REQUIRED_VARS
        DXC_DXIL_EXECUTABLE
    VERSION_VAR
        DXC_DXIL_VERSION
)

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

add_subdirectory(Shaders)
set(SOURCE_FILES
    main.cpp
    main_state.h
    ocean_renderer.cpp
    ocean_renderer.h
    sky_renderer.cpp
    sky_renderer.h
    test_util.cpp
    test_util.h
    ui_renderer.cpp
    ui_renderer.h
    Camera.cpp
    Camera.h
    quadtree.cpp
    quadtree.h
    BindingCache.cpp
    BindingCache.h
    thread_pool.cpp
    thread_pool.h
    waveworks_integration.cpp
    waveworks_integration.h
)

# NAME: executable name, API: dx or vk
function(add_waveworks_sample NAME API)
    if (API STREQUAL "dx")
        set(APPLIB_TARGET applib_d3d12)
    else()
        set(APPLIB_TARGET applib_vk)
    endif()

    add_executable(${NAME} ${SOURCE_FILES})
    target_include_directories(${NAME} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(${NAME} PRIVATE WaveWorks ${APPLIB_TARGET} imgui)
    target_compile_definitions(${NAME} PRIVATE WAVEWORKS_MEDIA_FOLDER="${MEDIA_FOLDER}")
    add_dependencies(${NAME} ${NAME}_shaders)
    set_target_properties(${NAME} PROPERTIES FOLDER "Sample")
endfunction()

if (WIN32)
    add_waveworks_sample(example_d3d12 dx)
endif()

add_waveworks_sample(example_vk vk)

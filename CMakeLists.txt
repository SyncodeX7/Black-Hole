cmake_minimum_required(VERSION 3.24)

project(event-horizon VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(EH_ENABLE_VULKAN "Build the Vulkan GPU renderer" ON)
option(EH_WITH_SDL "Build the interactive SDL2 viewer" ON)

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Renderer core: pure C++ physics, camera, CPU reference, image output
# ---------------------------------------------------------------------------

add_library(eh_core STATIC
    src/core/log.cpp
    src/core/config.cpp
    src/physics/blackbody.cpp
    src/physics/camera.cpp
    src/physics/geodesic.cpp
    src/render/image.cpp
    src/render/cpu_renderer.cpp
)
target_include_directories(eh_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
target_compile_definitions(eh_core PUBLIC EH_VERSION="${PROJECT_VERSION}")
target_link_libraries(eh_core PUBLIC Threads::Threads)
if(MSVC)
    target_compile_options(eh_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(eh_core PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(eh_tests
        tests/test_main.cpp
        tests/test_physics.cpp
        tests/test_config.cpp
        tests/test_render.cpp
    )
    target_link_libraries(eh_tests PRIVATE eh_core)
    add_test(NAME eh_tests COMMAND eh_tests)
endif()

# ---------------------------------------------------------------------------
# Vulkan backend + shaders
# ---------------------------------------------------------------------------

if(EH_ENABLE_VULKAN)
    find_package(Vulkan REQUIRED)

    find_program(EH_GLSLC_EXECUTABLE NAMES glslc)
    find_program(EH_GLSLANG_EXECUTABLE NAMES glslangValidator)
    if(NOT EH_GLSLC_EXECUTABLE AND NOT EH_GLSLANG_EXECUTABLE)
        message(FATAL_ERROR "No GLSL compiler found. Install glslc (shaderc) or glslangValidator.")
    endif()
    if(EH_GLSLC_EXECUTABLE)
        message(STATUS "Shader compiler: ${EH_GLSLC_EXECUTABLE}")
    else()
        message(STATUS "Shader compiler: ${EH_GLSLANG_EXECUTABLE}")
    endif()

    set(EH_SHADER_OUT ${CMAKE_CURRENT_BINARY_DIR}/shaders)
    file(MAKE_DIRECTORY ${EH_SHADER_OUT})
    set(EH_SHADER_SPVS)

    function(eh_compile_shader name stage)
        set(source ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${name}.${stage})
        set(output ${EH_SHADER_OUT}/${name}_${stage}.spv)
        if(EH_GLSLC_EXECUTABLE)
            add_custom_command(
                OUTPUT ${output}
                COMMAND ${EH_GLSLC_EXECUTABLE} -fshader-stage=${stage} --target-env=vulkan1.2 -O
                        -o ${output} ${source}
                DEPENDS ${source}
                COMMENT "Compiling shader ${name}.${stage}"
                VERBATIM)
        else()
            add_custom_command(
                OUTPUT ${output}
                COMMAND ${EH_GLSLANG_EXECUTABLE} -V --target-env vulkan1.2 -S ${stage} -o
                        ${output} ${source}
                DEPENDS ${source}
                COMMENT "Compiling shader ${name}.${stage}"
                VERBATIM)
        endif()
        set(EH_SHADER_SPVS ${EH_SHADER_SPVS} ${output} PARENT_SCOPE)
    endfunction()

    eh_compile_shader(blackhole comp)
    eh_compile_shader(tonemap vert)
    eh_compile_shader(tonemap frag)

    set(EH_EMBED_CPP ${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_shaders.cpp)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/generated)
    add_custom_command(
        OUTPUT ${EH_EMBED_CPP}
        COMMAND ${CMAKE_COMMAND}
                -DSPV_DIR=${EH_SHADER_OUT}
                -DOUTPUT=${EH_EMBED_CPP}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedSpirv.cmake
        DEPENDS ${EH_SHADER_SPVS} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedSpirv.cmake
        COMMENT "Embedding SPIR-V shaders"
        VERBATIM)

    add_library(eh_shaders STATIC ${EH_EMBED_CPP})
    set_source_files_properties(${EH_EMBED_CPP} PROPERTIES GENERATED TRUE)
    target_include_directories(eh_shaders PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

    add_executable(event-horizon
        src/main.cpp
        src/app.cpp
        src/vk/vk_common.cpp
        src/vk/context.cpp
        src/vk/window.cpp
        src/vk/swapchain.cpp
        src/vk/renderer.cpp
    )
    target_link_libraries(event-horizon PRIVATE eh_core eh_shaders Vulkan::Vulkan)
    if(MSVC)
        target_compile_options(event-horizon PRIVATE /W4 /permissive-)
    else()
        target_compile_options(event-horizon PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
    endif()

    if(EH_WITH_SDL)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
        endif()
        if(SDL2_FOUND)
            target_compile_definitions(event-horizon PRIVATE EH_WITH_SDL=1)
            target_link_libraries(event-horizon PRIVATE PkgConfig::SDL2)
            message(STATUS "SDL2 found: interactive viewer enabled")
        else()
            message(STATUS "SDL2 not found: building headless-only (use --output)")
        endif()
    endif()

    if(BUILD_TESTING)
        add_test(NAME headless_vulkan
            COMMAND event-horizon --width 64 --height 36 --samples 2 --batch 2
                    --output ${CMAKE_CURRENT_BINARY_DIR}/vulkan-smoke.png)
        set_tests_properties(headless_vulkan PROPERTIES TIMEOUT 300)
        add_test(NAME cli_help COMMAND event-horizon --help)
    endif()
endif()

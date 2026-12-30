cmake_minimum_required(VERSION 3.20)

project(OpenGLRenderer
    VERSION 0.4.0
    LANGUAGES C CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(glfw3 3.3 REQUIRED)
find_package(assimp REQUIRED)
find_path(GLM_INCLUDE_DIR glm/glm.hpp REQUIRED)
find_path(STB_INCLUDE_DIR stb_image.h PATH_SUFFIXES stb REQUIRED)

option(RENDERER_ENABLE_OPENEXR "Enable OpenEXR 3 environment loading when available" ON)
if(RENDERER_ENABLE_OPENEXR)
    find_package(OpenEXR 3 QUIET CONFIG)
endif()

add_library(glad STATIC
    external/glad/src/gl.c
)

target_include_directories(glad PUBLIC
    external/glad/include
)

target_link_libraries(glad PUBLIC
    ${CMAKE_DL_LIBS}
)

add_library(renderer_core STATIC
    src/game/Terrain.cpp
    src/game/CollisionWorld.cpp
    src/game/PlayerController.cpp
    src/world/WorldShowcase.cpp
    src/renderer/Shader.cpp
    src/renderer/Mesh.cpp
    src/renderer/Geometry.cpp
    src/renderer/Camera.cpp
    src/renderer/Model.cpp
    src/renderer/ShadowMap.cpp
    src/renderer/PointShadowMap.cpp
    src/renderer/PostProcessor.cpp
    src/renderer/IBL.cpp
    src/renderer/HdrImage.cpp
    src/renderer/Scene.cpp
    src/renderer/SSAO.cpp
    src/renderer/ScreenReflections.cpp
    src/renderer/Renderer.cpp
    src/renderer/ThreadPool.cpp
)

target_include_directories(renderer_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_include_directories(renderer_core SYSTEM PUBLIC
    ${GLM_INCLUDE_DIR}
    ${STB_INCLUDE_DIR}
)

target_link_libraries(renderer_core PUBLIC
    glfw
    glad
    assimp::assimp
)

target_compile_definitions(renderer_core PUBLIC
    RENDERER_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)
if(RENDERER_ENABLE_OPENEXR AND TARGET OpenEXR::OpenEXR)
    target_link_libraries(renderer_core PUBLIC OpenEXR::OpenEXR)
    target_compile_definitions(renderer_core PUBLIC RENDERER_HAS_OPENEXR=1)
    message(STATUS "OpenEXR environment support enabled")
else()
    message(STATUS "OpenEXR environment support disabled (Radiance HDR remains available)")
endif()


target_compile_options(renderer_core PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(renderer
    src/main.cpp
)

target_link_libraries(renderer PRIVATE
    renderer_core
)

target_compile_options(renderer PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(bench_multithreading
    src/bench_multithreading.cpp
)

target_link_libraries(bench_multithreading PRIVATE
    renderer_core
)

target_compile_options(bench_multithreading PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(test_renderer
    src/test_renderer.cpp
)

target_link_libraries(test_renderer PRIVATE
    renderer_core
)

target_compile_options(test_renderer PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

add_executable(test_gameplay
    src/test_gameplay.cpp
)

target_link_libraries(test_gameplay PRIVATE
    renderer_core
)

target_compile_options(test_gameplay PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

# Optional editor; keep the core and benchmark targets independent of ImGui.
option(RENDERER_ENABLE_UI "Build the Dear ImGui editor" OFF)
set(IMGUI_DIR "" CACHE PATH "Path to an existing Dear ImGui source checkout")
set(IMGUI_GIT_TAG "v1.91.9" CACHE STRING "Pinned Dear ImGui release")
if(RENDERER_ENABLE_UI)
    if(IMGUI_DIR)
        set(imgui_SOURCE_DIR "${IMGUI_DIR}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/imgui/imgui.cpp")
        set(imgui_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/imgui")
    else()
        include(FetchContent)
        FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git
            GIT_TAG ${IMGUI_GIT_TAG} GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(imgui)
    endif()
    if(NOT EXISTS "${imgui_SOURCE_DIR}/imgui.cpp")
        message(FATAL_ERROR "IMGUI_DIR must point to a complete Dear ImGui source checkout")
    endif()
    add_library(renderer_imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
    target_include_directories(renderer_imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_compile_definitions(renderer_imgui PRIVATE GLFW_INCLUDE_NONE)
    target_link_libraries(renderer_imgui PUBLIC glfw ${CMAKE_DL_LIBS})
    target_sources(renderer PRIVATE src/ui/Editor.cpp)
    target_link_libraries(renderer PRIVATE renderer_imgui)
    target_compile_definitions(renderer PRIVATE RENDERER_HAS_UI=1)
    message(STATUS "Dear ImGui editor enabled")
endif()

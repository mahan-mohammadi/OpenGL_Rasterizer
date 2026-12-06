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
    src/renderer/Shader.cpp
    src/renderer/Mesh.cpp
    src/renderer/Geometry.cpp
    src/renderer/Camera.cpp
    src/renderer/Model.cpp
    src/renderer/ShadowMap.cpp
    src/renderer/PointShadowMap.cpp
    src/renderer/PostProcessor.cpp
    src/renderer/IBL.cpp
    src/renderer/Scene.cpp
    src/renderer/SSAO.cpp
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

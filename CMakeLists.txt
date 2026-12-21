cmake_minimum_required(VERSION 3.21)
project(R2D2Frets LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(BUILD_HAILO "Activer l'inférence sur NPU Hailo-10H (AI HAT+ 2)" OFF)
option(BUILD_ONNX  "Activer l'inférence ONNX Runtime" ON)

if(BUILD_HAILO)
    set(BUILD_ONNX OFF CACHE BOOL "" FORCE)
endif()

# Le jeu choisit exactement ce qu'il veut dans le moteur :
set(BUILD_PY_BINDINGS OFF CACHE BOOL "" FORCE)
set(BUILD_DEMO        OFF CACHE BOOL "" FORCE)
set(BUILD_TESTING     OFF CACHE BOOL "" FORCE)
set(BUILD_AUDIO       ON  CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(
        R2D2Engine2D
        GIT_REPOSITORY https://github.com/Ethan23066/R2D2Engine2D
        GIT_TAG        testing-cmake-migration
        GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(R2D2Engine2D)

file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS "src/*.cpp")
add_executable(R2D2Frets ${GAME_SOURCES})
target_link_libraries(R2D2Frets PRIVATE r2d2_core)

if(COMMAND r2d2_setup_onnx_runtime)
    r2d2_setup_onnx_runtime(R2D2Frets)
endif()

if(BUILD_HAILO)
    find_package(HailoRT REQUIRED)
    target_link_libraries(R2D2Frets PRIVATE HailoRT::libhailort)
    target_compile_definitions(R2D2Frets PRIVATE R2D2_HAS_HAILO)
endif()

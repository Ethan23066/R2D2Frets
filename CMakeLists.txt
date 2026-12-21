cmake_minimum_required(VERSION 3.21)
project(R2D2Frets LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Le jeu choisit exactement ce qu'il veut dans le moteur :
set(BUILD_PY_BINDINGS OFF  CACHE BOOL "" FORCE) # Modding Python activé
set(BUILD_DEMO        OFF CACHE BOOL "" FORCE) # Pas besoin de la démo
set(BUILD_TESTING     OFF CACHE BOOL "" FORCE) # Pas besoin des tests du moteur
set(BUILD_AUDIO       ON  CACHE BOOL "" FORCE) # Audio miniaudio activé
set(BUILD_ONNX        ON  CACHE BOOL "" FORCE) # ONNX Runtime activé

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


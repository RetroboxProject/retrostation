cmake_minimum_required(VERSION 3.22.1)

project(retrostation_android C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# android/app/src/main/cpp -> the root of the repository
get_filename_component(RS_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../.." ABSOLUTE)

if(NOT SDL2_SOURCE_DIR OR NOT EXISTS "${SDL2_SOURCE_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "SDL2 sources not found. Run: bash android/scripts/fetch-sdl.sh")
endif()

# Android 15+ devices can use 16 KB memory pages: the libraries must be aligned to it.
# Newer NDKs do it by default; this makes older ones do it too (it applies to SDL2 as well).
set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,-z,max-page-size=16384")

# SDL2 builds libSDL2.so; SDLActivity loads it first, then libmain.so (this project)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
add_subdirectory("${SDL2_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/SDL2")

# SDLActivity runs the function SDL_main() of the library called "main".
# Milestone 2 replaces station_main.cpp with the EmulationStation sources (see android/README.md).
add_library(main SHARED
    station_main.cpp
    "${RS_ROOT}/es-core/src/platform/android/AndroidBridge.cpp"
)

target_include_directories(main PRIVATE "${RS_ROOT}/es-core/src")
target_link_libraries(main PRIVATE SDL2::SDL2 log android)

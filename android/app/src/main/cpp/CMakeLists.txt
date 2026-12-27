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

option(RS_SKELETON "Build the small app grid (station_main.cpp) instead of EmulationStation" OFF)

if(RS_SKELETON)
    # SDLActivity runs the function SDL_main() of the library called "main".
    add_library(main SHARED
        station_main.cpp
        "${RS_ROOT}/es-core/src/platform/android/AndroidBridge.cpp"
    )

    target_include_directories(main PRIVATE "${RS_ROOT}/es-core/src")
    target_link_libraries(main PRIVATE SDL2::SDL2 log android)
else()
    # EmulationStation itself: the root project builds libmain.so (see CMake/AndroidDeps.cmake
    # for what it fetches). What Android cannot use is switched off, and each switch has a
    # stand-in that keeps the code compiling.
    set(GLES3 ON CACHE BOOL "" FORCE)
    set(CEC OFF CACHE BOOL "" FORCE)
    set(NO_FREEIMAGE ON CACHE BOOL "" FORCE) # stb and Android decode the images (see ImageIO.cpp)
    set(NO_VLC ON CACHE BOOL "" FORCE)       # no libVLC: videos use MediaCodec (see es-core/CMakeLists.txt)
    set(NO_CURL ON CACHE BOOL "" FORCE)      # no libcurl: HttpReqAndroid.cpp (HttpURLConnection through the bridge)
    set(NO_OPENSSL ON CACHE BOOL "" FORCE)   # no phone configuration page
    set(NO_ROMM ON CACHE BOOL "" FORCE)      # integrations of the PC that make no sense here: RomM...
    set(DISABLE_KODI ON CACHE BOOL "" FORCE) # ...and Kodi, which is one more app of the drawer

    # ScreenScraper: the login is compiled into libmain.so exactly as in the Linux builds
    # (packaging/build.sh): the same -D variables reach the root project through this one.
    # Without a login the scraper is not in the app.
    if(DEFINED SCREENSCRAPER_DEV_LOGIN AND NOT SCREENSCRAPER_DEV_LOGIN STREQUAL "")
        message(STATUS "ScreenScraper support: ON")
    else()
        message(STATUS "ScreenScraper support: OFF (SCREENSCRAPER_DEV_LOGIN is not set, so the scraper will not exist)")
    endif()

    add_subdirectory("${RS_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/es")
endif()

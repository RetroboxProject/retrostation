# Dependencies of the Android build.
#
# Included by the root CMakeLists.txt in place of the find_package() calls. It expects:
#   - the SDL2 target (SDL2::SDL2), added by android/app/src/main/cpp/CMakeLists.txt
#   - SDL2_SOURCE_DIR, the folder it was added from
# and defines the variables the rest of the build reads from the find modules.

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

if(NOT TARGET SDL2::SDL2)
    message(FATAL_ERROR "AndroidDeps.cmake needs the SDL2::SDL2 target: add SDL2 before the root project")
endif()
if(NOT SDL2_SOURCE_DIR)
    message(FATAL_ERROR "AndroidDeps.cmake needs SDL2_SOURCE_DIR")
endif()

# Everything fetched below is linked into libmain.so
set(BUILD_SHARED_LIBS OFF)

# SDL2
set(SDL2_INCLUDE_DIR "${SDL2_SOURCE_DIR}/include")
set(SDL2_LIBRARY SDL2::SDL2)

# OpenGL ES 3.0: the NDK ships the headers and the stub libraries
set(OPENGLES3_INCLUDE_DIR "")
set(OPENGLES3_LIBRARIES GLESv3)

# FreeType, without the optional codecs
set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
FetchContent_Declare(freetype
    GIT_REPOSITORY https://github.com/freetype/freetype.git
    GIT_TAG VER-2-13-3
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(freetype)
set(FREETYPE_INCLUDE_DIRS "${freetype_SOURCE_DIR}/include")
set(FREETYPE_LIBRARIES freetype)

# SDL2_mixer built as a static library asks for the target SDL2::SDL2-static. Our SDL2 is the
# shared one, so without this name SDL2_mixer falls back to its own find module, which ends up
# with the bare string "SDL2::SDL2" as a file to link and Ninja stops on it.
if(NOT TARGET SDL2::SDL2-static)
    add_library(SDL2::SDL2-static ALIAS SDL2)
endif()

# SDL2_mixer, with the decoders it carries itself (WAV, MP3 and Ogg Vorbis through stb)
set(SDL2MIXER_VENDORED ON CACHE BOOL "" FORCE)
set(SDL2MIXER_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_SAMPLES OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_DEPS_SHARED OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_WAVE ON CACHE BOOL "" FORCE)
set(SDL2MIXER_MP3 ON CACHE BOOL "" FORCE)
set(SDL2MIXER_MP3_MINIMP3 ON CACHE BOOL "" FORCE)
set(SDL2MIXER_VORBIS STB CACHE STRING "" FORCE)
set(SDL2MIXER_FLAC OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_OPUS OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_MOD OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_MIDI OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_GME OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_WAVPACK OFF CACHE BOOL "" FORCE)
set(SDL2MIXER_CMD OFF CACHE BOOL "" FORCE)
FetchContent_Declare(SDL2_mixer
    GIT_REPOSITORY https://github.com/libsdl-org/SDL_mixer.git
    GIT_TAG release-2.8.0
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(SDL2_mixer)
set(SDLMIXER_INCLUDE_DIR "${sdl2_mixer_SOURCE_DIR}/include")
set(SDLMIXER_LIBRARY SDL2_mixer)

# RapidJSON is header-only: its own CMake builds tests and docs, so only unpack it
FetchContent_Declare(rapidjson
    GIT_REPOSITORY https://github.com/Tencent/rapidjson.git
    GIT_TAG 297637bc0a0f00dc504dbc1a47ebdaa577f8ae19
    GIT_SUBMODULES ""
    SOURCE_SUBDIR does-not-exist)
FetchContent_MakeAvailable(rapidjson)
set(RAPIDJSON_INCLUDE_DIRS "${rapidjson_SOURCE_DIR}/include")

# libvterm, the terminal of the task screen. It has no CMake, and its tags lack the tables that this branch has made already
FetchContent_Declare(vterm
    GIT_REPOSITORY https://github.com/neovim/libvterm.git
    GIT_TAG 934bc2fbf21800ac3458a499df8820ca5fb45fd3
    SOURCE_SUBDIR does-not-exist)
FetchContent_MakeAvailable(vterm)
file(GLOB VTERM_SOURCES "${vterm_SOURCE_DIR}/src/*.c")
add_library(vterm STATIC ${VTERM_SOURCES})
target_include_directories(vterm PUBLIC "${vterm_SOURCE_DIR}/include")
set(VTERM_LIBRARIES vterm)

# yaml-cpp, for the consoles and the emulators of the user
set(YAML_CPP_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(yaml-cpp
    GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
    GIT_TAG 0.8.0
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(yaml-cpp)
set(YAMLCPP_LIBRARIES yaml-cpp::yaml-cpp)

# What the Android sources link against besides the above
set(ANDROID_EXTRA_LIBRARIES log android)

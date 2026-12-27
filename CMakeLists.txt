cmake_minimum_required(VERSION 3.20)

project(wic_heic_codec LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "wic_heic_codec can only be built on Windows.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(WIC_HEIC_USE_FETCHCONTENT "Fetch libde265 and libheif via CMake FetchContent instead of vcpkg/find_package" OFF)

if(WIC_HEIC_USE_FETCHCONTENT)
    include(FetchContent)

    # Fetch libde265 first so libheif can link against its CMake target.
    set(ENABLE_SDL OFF CACHE BOOL "" FORCE)
    set(ENABLE_DECODER ON CACHE BOOL "" FORCE)
    set(ENABLE_ENCODER OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        libde265
        GIT_REPOSITORY https://github.com/strukturag/libde265.git
        GIT_TAG v1.0.15
    )
    FetchContent_MakeAvailable(libde265)

    set(WITH_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(WITH_GDK_PIXBUF OFF CACHE BOOL "" FORCE)
    set(WITH_LIBDE265 ON CACHE BOOL "" FORCE)
    set(WITH_X265 OFF CACHE BOOL "" FORCE)
    set(WITH_AOM_DECODER OFF CACHE BOOL "" FORCE)
    set(WITH_AOM_ENCODER OFF CACHE BOOL "" FORCE)
    set(WITH_DAV1D OFF CACHE BOOL "" FORCE)
    set(WITH_RAV1E OFF CACHE BOOL "" FORCE)
    set(WITH_SVT OFF CACHE BOOL "" FORCE)
    set(WITH_SvtEnc OFF CACHE BOOL "" FORCE)
    set(WITH_LIBSHARPYUV OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        libheif
        GIT_REPOSITORY https://github.com/strukturag/libheif.git
        GIT_TAG v1.19.5
    )
    FetchContent_MakeAvailable(libheif)
    set(HEIF_LINK_TARGET heif)
else()
    # Recommended on Windows: install via vcpkg (libde265 provides HEVC decoding):
    #   vcpkg install libheif[libde265]:x64-windows
    find_package(libheif CONFIG REQUIRED)
    if(TARGET libheif::heif)
        set(HEIF_LINK_TARGET libheif::heif)
    else()
        set(HEIF_LINK_TARGET heif)
    endif()
endif()

add_library(wic_heic_codec SHARED
    src/dllmain.cpp
    src/class_factory.cpp
    src/heic_decoder.cpp
    src/heic_frame.cpp
    src/exif_orientation.cpp
    src/registration.cpp
    exports.def
)

target_include_directories(wic_heic_codec PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(wic_heic_codec PRIVATE
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0A00
)

if(MSVC)
    target_compile_options(wic_heic_codec PRIVATE
        /W4
        /permissive-
        /Zc:__cplusplus
        /EHsc
    )
endif()

target_link_libraries(wic_heic_codec PRIVATE
    ${HEIF_LINK_TARGET}
    windowscodecs
    ole32
    advapi32
    shell32
    shlwapi
    uuid
)

# Copy libheif / libde265 runtime DLLs next to wic_heic_codec.dll so regsvr32 and
# Windows Explorer / dllhost.exe can resolve them without modifying global PATH.
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.21)
    add_custom_command(TARGET wic_heic_codec POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:wic_heic_codec>
            $<TARGET_FILE_DIR:wic_heic_codec>
        COMMAND_EXPAND_LISTS
    )
endif()

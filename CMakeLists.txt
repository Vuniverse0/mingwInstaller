cmake_minimum_required(VERSION 3.20)
# The version is set only here: the window, the file properties and the manifest take it from this line.
project(mingwInstaller VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

if(MINGW)
    # Lets the linker drop the parts of FLTK that are not used, such as printing.
    add_compile_options(-ffunction-sections -fdata-sections)
    add_link_options(-Wl,--gc-sections)
endif()

option(INSTALLER_TESTS "Build the test programs" OFF)
set(INSTALLER_API_URL "https://api.github.com/repos/niXman/mingw-builds-binaries/releases"
    CACHE STRING "Release list to read (change it only for tests)")

configure_file(src/version.hpp.in generated/version.hpp @ONLY)
include_directories(${CMAKE_CURRENT_BINARY_DIR}/generated)

# ---- 7z decoder (LZMA SDK, bundled) -------------------------------------------------------------
set(LZMA third_party/lzma2201/C)
add_library(lzma STATIC
    ${LZMA}/7zAlloc.c ${LZMA}/7zArcIn.c ${LZMA}/7zBuf.c ${LZMA}/7zCrc.c ${LZMA}/7zCrcOpt.c ${LZMA}/7zDec.c
    ${LZMA}/7zFile.c ${LZMA}/7zStream.c ${LZMA}/Bcj2.c ${LZMA}/Bra.c ${LZMA}/Bra86.c ${LZMA}/BraIA64.c
    ${LZMA}/CpuArch.c ${LZMA}/Delta.c ${LZMA}/Lzma2Dec.c ${LZMA}/LzmaDec.c ${LZMA}/Sha256.c ${LZMA}/Sha256Opt.c)
target_include_directories(lzma PUBLIC ${LZMA})

# ---- everything except the window and Windows itself: also builds on Linux for tests -------------
add_library(core STATIC src/core/Error.cpp src/core/Json.cpp src/core/Catalog.cpp src/core/Archive.cpp
    src/core/Checksum.cpp src/core/Files.cpp)
target_link_libraries(core PUBLIC lzma)

if(WIN32)
    add_library(engine STATIC src/platform/System.cpp src/platform/Http.cpp src/app/Installer.cpp src/ui/icon.cpp)
    target_compile_definitions(engine PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0601)
    target_compile_definitions(engine PRIVATE INSTALLER_API_URL="${INSTALLER_API_URL}")
    target_link_libraries(engine PUBLIC core winhttp ole32 shell32 uuid advapi32)

    # ---- FLTK: its source is in third_party, CMake unpacks it, builds static libraries and links them in.
    # Nothing is downloaded and nothing has to be installed.
    include(FetchContent)
    foreach(off FLTK_BUILD_TEST FLTK_BUILD_FLUID FLTK_BUILD_FLTK_OPTIONS FLTK_BUILD_FORMS FLTK_BUILD_GL
                FLTK_BUILD_EXAMPLES FLTK_BUILD_HTML_DOCS FLTK_BUILD_SHARED_LIBS FLTK_OPTION_PRINT_SUPPORT
                FLTK_USE_SYSTEM_LIBJPEG FLTK_USE_SYSTEM_LIBPNG FLTK_USE_SYSTEM_ZLIB)
        set(${off} OFF CACHE BOOL "" FORCE)
    endforeach()
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    FetchContent_Declare(fltk
        URL ${PROJECT_SOURCE_DIR}/third_party/fltk-1.4.5.tar.xz
        URL_HASH SHA256=7d50dcf882ab4d2fe1cd51d3c9876515caef8e2d4533d7a8f353281e8c5ca7aa)
    FetchContent_MakeAvailable(fltk)

    file(GLOB UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp)
    list(FILTER UI_SOURCES EXCLUDE REGEX "/icon\\.cpp$")
    add_executable(${PROJECT_NAME} src/main.cpp ${UI_SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/generated/app.rc)
    configure_file(res/app.rc.in generated/app.rc @ONLY)
    configure_file(res/app.manifest.in generated/app.manifest @ONLY)
    target_link_libraries(${PROJECT_NAME} PRIVATE engine fltk::fltk fltk::images)
    # The debug build keeps its symbols and opens a console with the log.
    set_target_properties(${PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE $<NOT:$<CONFIG:Debug>>)
    if(MINGW)
        # -static also pulls in libstdc++, libgcc and the thread library: one .exe, nothing next to it.
        target_link_options(${PROJECT_NAME} PRIVATE -static $<$<CONFIG:Release>:-s>)
    elseif(MSVC)
        set_property(TARGET ${PROJECT_NAME} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
endif()

if(INSTALLER_TESTS)
    add_subdirectory(tests)
endif()

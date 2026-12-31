cmake_minimum_required(VERSION 3.21)
project(EasyHammer LANGUAGES CXX C VERSION 1.0.0)
if(WIN32)
  enable_language(RC)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

include(FetchContent)
find_package(OpenGL REQUIRED)

# ---------------- SDL2 (built via its CMake) ----------------
FetchContent_Declare(
  sdl2
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG        release-2.30.9
  GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(sdl2)

# ---------------- Header/single-file deps (download only) ----------------
FetchContent_Declare(
  glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG        0.9.9.8
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(glm)

FetchContent_Declare(
  imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG        v1.90.9-docking
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(imgui)

# sourcepp kvpp (KeyValues / VMF read/write)
FetchContent_Declare(
  kvpp
  GIT_REPOSITORY https://github.com/craftablescience/sourcepp.git
  GIT_TAG        main
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(kvpp)

# sourcepp / kvpp dependency: BufferStream (BufferStream.h)
FetchContent_Declare(
  bufferstream
  GIT_REPOSITORY https://github.com/craftablescience/BufferStream.git
  GIT_TAG        dd1b4da701430bf7540f247482b05cb4df93ddae
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(bufferstream)

# vtkpp needs tsl/htrie_map.h (hat-trie)
FetchContent_Declare(
  hattrie
  GIT_REPOSITORY https://github.com/Tessil/hat-trie.git
  GIT_TAG        f1380d704eccf753db5f9df175789fff8ff353e0
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(hattrie)

# vtkpp needs miniz
FetchContent_Declare(
  miniz
  GIT_REPOSITORY https://github.com/richgel999/miniz.git
  GIT_TAG        master
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(miniz)

# minizip-ng (needed by vtkpp ZIP.cpp) - Linux only
if(NOT WIN32)
  FetchContent_Declare(
    minizip-ng
    GIT_REPOSITORY https://github.com/craftablescience/minizip-ng.git
    GIT_TAG        2235fcc1d77e0f660b3101e2a30f81f82dfdc7f3
    GIT_SHALLOW    TRUE
  )
  FetchContent_MakeAvailable(minizip-ng)
endif(NOT WIN32)

# bcdec (needed by vtfpp for BC texture decompression)
FetchContent_Declare(
  bcdec
  GIT_REPOSITORY https://github.com/craftablescience/bcdec.git
  GIT_TAG        c3542bb56443d2b1f596127200b062b6ee2888c2
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(bcdec)

# stb (header-only image loading, needed by vtfpp)
FetchContent_Declare(
  stb
  GIT_REPOSITORY https://github.com/nothings/stb.git
  GIT_TAG        master
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(stb)

# ---------------- Source files ----------------
set(IMGUI_CORE_SOURCES
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
)
set(IMGUI_BACKEND_SOURCES
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)

# sourcepp core implementation files needed by toolpp (fgdpp)
set(SOURCEPP_CORE_SOURCES
  ${kvpp_SOURCE_DIR}/src/sourcepp/FS.cpp
  ${kvpp_SOURCE_DIR}/src/sourcepp/String.cpp
  ${kvpp_SOURCE_DIR}/src/sourcepp/parser/Text.cpp
  ${kvpp_SOURCE_DIR}/src/sourcepp/parser/Binary.cpp
)

# sourcepp toolpp (fgdpp - FGD parsing)
set(TOOLPP_SOURCES
  ${SOURCEPP_CORE_SOURCES}
  ${kvpp_SOURCE_DIR}/src/toolpp/FGD.cpp
  ${kvpp_SOURCE_DIR}/src/toolpp/CmdSeq.cpp
)

# sourcepp crypto files that compile with system libtomcrypt-dev 1.18.2
# (SHA256.cpp, RSA.cpp, Globals.cpp need newer libtomcrypt API - stubbed in crypto_stub.cpp)
set(SOURCEPP_CRYPTO_SOURCES
  ${kvpp_SOURCE_DIR}/src/sourcepp/crypto/Adler32.cpp
  ${kvpp_SOURCE_DIR}/src/sourcepp/crypto/CRC32.cpp
)

# miniz.c (needed by VPK.cpp on Linux)
set(MINIZ_SOURCES
  ${miniz_SOURCE_DIR}/miniz.c
)

# sourcepp_compression (needed by vtfpp) - Linux only
if(NOT WIN32)
set(SOURCEPP_COMPRESSION_SOURCES
  ${kvpp_SOURCE_DIR}/src/sourcepp/compression/LZMA.cpp
)
else(NOT WIN32)
set(SOURCEPP_COMPRESSION_SOURCES "")
endif(NOT WIN32)

# vtFpp source files (texture decoding) - Linux and Windows
# Exclude ImageConversion.cpp which needs newer stb APNG support
set(VTFPP_ALL_SRCS "")
file(GLOB VTFPP_ALL_SRCS "${kvpp_SOURCE_DIR}/src/vtfpp/*.cpp")
set(VTFPP_SOURCES "")
foreach(src IN LISTS VTFPP_ALL_SRCS)
  if(NOT src MATCHES "ImageConversion")
    list(APPEND VTFPP_SOURCES "${src}")
  endif()
endforeach()

# Studio-model reader used by the 3D entity preview.
set(MDLPP_SOURCES
  ${kvpp_SOURCE_DIR}/src/mdlpp/mdlpp.cpp
  ${kvpp_SOURCE_DIR}/src/mdlpp/structs/MDL.cpp
  ${kvpp_SOURCE_DIR}/src/mdlpp/structs/VTX.cpp
  ${kvpp_SOURCE_DIR}/src/mdlpp/structs/VVD.cpp
)

message(STATUS "kvpp_SOURCE_DIR=${kvpp_SOURCE_DIR}")
message(STATUS "VTFPP_ALL_SRCS=${VTFPP_ALL_SRCS}")
message(STATUS "VTFPP_SOURCES=${VTFPP_SOURCES}")

# vtkpp/vpkpp source files (VPK mounting for textures) - Linux only
# Windows cross-compile uses manual VPK parser (VPKMount.cpp) instead
if(NOT WIN32)
  file(GLOB VPKPP_FORMAT_SRCS "${kvpp_SOURCE_DIR}/src/vpkpp/format/*.cpp")
  set(VPKPP_SOURCES
    ${kvpp_SOURCE_DIR}/src/vpkpp/PackFile.cpp
    ${VPKPP_FORMAT_SRCS}
  )
else(NOT WIN32)
  set(VPKPP_SOURCES "")
endif(NOT WIN32)

# ---------------- EasyHammer sources ----------------
file(GLOB_RECURSE EH_SOURCES "src/*.cpp")

add_executable(EasyHammer
  ${EH_SOURCES}
  ${IMGUI_CORE_SOURCES}
  ${IMGUI_BACKEND_SOURCES}
  ${TOOLPP_SOURCES}
  ${SOURCEPP_CRYPTO_SOURCES}
  ${SOURCEPP_COMPRESSION_SOURCES}
  ${VPKPP_SOURCES}
  ${MDLPP_SOURCES}
)

if(WIN32)
  target_sources(EasyHammer PRIVATE assets/easyhammer.rc)
endif()

target_include_directories(EasyHammer PRIVATE
  ${CMAKE_SOURCE_DIR}/include
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
  ${glm_SOURCE_DIR}
  ${kvpp_SOURCE_DIR}
  ${kvpp_SOURCE_DIR}/include
  ${bufferstream_SOURCE_DIR}
  ${bufferstream_SOURCE_DIR}/include
  ${hattrie_SOURCE_DIR}/include
  ${miniz_SOURCE_DIR}
  ${kvpp_SOURCE_DIR}/ext/half/include
  ${bcdec_SOURCE_DIR}
  ${bcdec_SOURCE_DIR}/include
  ${stb_SOURCE_DIR}
  ${stb_SOURCE_DIR}/deprecated
)
if(NOT WIN32)
  target_include_directories(EasyHammer PRIVATE
    ${minizip-ng_SOURCE_DIR}
    ${minizip-ng_BINARY_DIR}
  )
endif(NOT WIN32)

if(WIN32)
  # Link SDL2 statically so EasyHammer.exe is fully standalone (no SDL2.dll needed)
  target_link_libraries(EasyHammer PRIVATE SDL2::SDL2-static)
else()
  target_link_libraries(EasyHammer PRIVATE SDL2::SDL2)
endif()
target_link_libraries(EasyHammer PRIVATE OpenGL::GL)
if(NOT WIN32)
  target_link_libraries(EasyHammer PRIVATE
    tomcrypt
    tommath
    z
    zstd
    minizip
  )
endif(NOT WIN32)

target_compile_features(EasyHammer PRIVATE cxx_std_20)
target_compile_definitions(EasyHammer PRIVATE SDL_MAIN_HANDLED NOMINMAX WIN32_LEAN_AND_MEAN)

# sourcepp headers use std::filesystem/std::string without including them;
# force-include a prefix header for C++ sources so the fetched sources compile standalone.
if(MSVC)
  target_compile_options(EasyHammer PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/FIEasyHammer/force_include.h>)
else()
  target_compile_options(EasyHammer PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-include> $<$<COMPILE_LANGUAGE:CXX>:EasyHammer/force_include.h>)
endif()

if(WIN32)
  set_target_properties(EasyHammer PROPERTIES WIN32_EXECUTABLE TRUE)
  target_link_libraries(EasyHammer PRIVATE
    opengl32 gdi32 user32 shell32 comdlg32 ws2_32
  )
  if(MINGW)
    target_compile_options(EasyHammer PRIVATE -static -static-libgcc -static-libstdc++)
    target_link_options(EasyHammer PRIVATE -static -static-libgcc -static-libstdc++)
  endif()
endif()

include(CTest)
if(BUILD_TESTING)
  add_executable(eh_tests
    tests/test_main.cpp src/Brush.cpp src/VMF.cpp src/Pointfile.cpp src/EntityIO.cpp src/VPKMount.cpp src/MCPServer.cpp
    ${SOURCEPP_CORE_SOURCES}
  )
  get_target_property(EH_INCLUDE_DIRS EasyHammer INCLUDE_DIRECTORIES)
  target_include_directories(eh_tests PRIVATE ${EH_INCLUDE_DIRS})
  target_compile_features(eh_tests PRIVATE cxx_std_20)
  target_compile_definitions(eh_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  if(MSVC)
    target_compile_options(eh_tests PRIVATE /FIEasyHammer/force_include.h)
  else()
    target_compile_options(eh_tests PRIVATE -include EasyHammer/force_include.h)
  endif()
  add_test(NAME eh_tests COMMAND eh_tests)
endif()

cmake_minimum_required(VERSION 3.21)
project(EasyHammer LANGUAGES CXX VERSION 1.0.0)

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
  GIT_TAG        docking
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

# Source files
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

# ---------------- EasyHammer sources ----------------
file(GLOB_RECURSE EH_SOURCES "src/*.cpp")

add_executable(EasyHammer
  ${EH_SOURCES}
  ${IMGUI_CORE_SOURCES}
  ${IMGUI_BACKEND_SOURCES}
  ${TOOLPP_SOURCES}
)

target_include_directories(EasyHammer PRIVATE
  ${CMAKE_SOURCE_DIR}/include
  ${imgui_SOURCE_DIR}
  ${imgui_SOURCE_DIR}/backends
  ${glm_SOURCE_DIR}
  ${kvpp_SOURCE_DIR}
  ${kvpp_SOURCE_DIR}/include
  ${kvpp_SOURCE_DIR}/include/sourcepp
  ${kvpp_SOURCE_DIR}/include/sourcepp/parser
  ${kvpp_SOURCE_DIR}/include/kvpp
  ${kvpp_SOURCE_DIR}/include/toolpp
  ${kvpp_SOURCE_DIR}/ext/half/include
  ${bufferstream_SOURCE_DIR}
  ${bufferstream_SOURCE_DIR}/include
)

target_link_libraries(EasyHammer PRIVATE
  SDL2::SDL2
  OpenGL::GL
)

target_compile_features(EasyHammer PRIVATE cxx_std_20)

# sourcepp headers (toolpp/FGD.h) use std::filesystem without including it;
# force-include <filesystem> so the fetched headers compile standalone.
target_compile_options(EasyHammer PRIVATE -include filesystem)

if(WIN32)
  target_link_libraries(EasyHammer PRIVATE
    opengl32 gdi32 user32 shell32
  )
  target_compile_options(EasyHammer PRIVATE -static -static-libgcc -static-libstdc++)
  target_link_options(EasyHammer PRIVATE -static -static-libgcc -static-libstdc++)
endif()

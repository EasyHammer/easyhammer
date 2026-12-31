cmake_minimum_required(VERSION 3.21)
project(EasyHammerTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)

# sourcepp kvpp (KeyValues / VMF read/write)
FetchContent_Declare(
  kvpp
  GIT_REPOSITORY https://github.com/craftablescience/sourcepp.git
  GIT_TAG        main
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(kvpp)

# BufferStream dependency
FetchContent_Declare(
  bufferstream
  GIT_REPOSITORY https://github.com/craftablescience/BufferStream.git
  GIT_TAG        dd1b4da701430bf7540f247482b05cb4df93ddae
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(bufferstream)

FetchContent_Declare(
  glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG        0.9.9.8
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(glm)

add_executable(eh_tests
  test_main.cpp
  ../src/VMF.cpp
  ../src/Brush.cpp
  ../src/Pointfile.cpp
  ../src/EntityIO.cpp
  ../src/MCPServer.cpp
  ../src/VPKMount.cpp
  ${kvpp_SOURCE_DIR}/src/sourcepp/FS.cpp
  ${kvpp_SOURCE_DIR}/src/sourcepp/String.cpp
  ${kvpp_SOURCE_DIR}/src/sourcepp/parser/Text.cpp
  ${kvpp_SOURCE_DIR}/src/sourcepp/parser/Binary.cpp
)

target_include_directories(eh_tests PRIVATE
  ${CMAKE_SOURCE_DIR}/../include
  ${kvpp_SOURCE_DIR}/include
  ${kvpp_SOURCE_DIR}/ext/half/include
  ${glm_SOURCE_DIR}
  ${bufferstream_SOURCE_DIR}
  ${bufferstream_SOURCE_DIR}/include
)

target_compile_features(eh_tests PRIVATE cxx_std_20)
if(MSVC)
  target_compile_options(eh_tests PRIVATE /FIEasyHammer/force_include.h)
else()
  target_compile_options(eh_tests PRIVATE -include EasyHammer/force_include.h)
endif()

include(CTest)
add_test(NAME eh_tests COMMAND eh_tests)

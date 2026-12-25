cmake_minimum_required(VERSION 3.21)
project(EasyHammerTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
FetchContent_Declare(
  glm
  GIT_REPOSITORY https://github.com/g-truc/glm.git
  GIT_TAG        0.9.9.8
  GIT_SHALLOW    TRUE
)
FetchContent_Populate(glm)

add_executable(eh_tests
  test_main.cpp
  test_planes.cpp
  test_vmf.cpp
  test_pointfile.cpp
  ../src/VMF.cpp
  ../src/Brush.cpp
  ../src/Pointfile.cpp
)

target_include_directories(eh_tests PRIVATE
  ${CMAKE_SOURCE_DIR}/../include
  ${glm_SOURCE_DIR}
)

target_link_libraries(eh_tests PRIVATE
)

target_compile_features(eh_tests PRIVATE cxx_std_20)

include(CTest)
add_test(NAME eh_tests COMMAND eh_tests)

cmake_minimum_required(VERSION 3.21)
project(IdleCam VERSION 1.0.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
FetchContent_Declare(commonlib
  GIT_REPOSITORY https://github.com/CharmedBaryon/CommonLibSSE-NG.git
  GIT_TAG v3.7.0)
FetchContent_MakeAvailable(commonlib)
include(${commonlib_SOURCE_DIR}/cmake/CommonLibSSE.cmake)

add_commonlibsse_plugin(IdleCam USE_ADDRESS_LIBRARY SOURCES main.cpp)
file(WRITE ${CMAKE_BINARY_DIR}/pch.h "#include <RE/Skyrim.h>\n#include <SKSE/SKSE.h>\nusing namespace std::literals;\n")
target_precompile_headers(IdleCam PRIVATE ${CMAKE_BINARY_DIR}/pch.h)

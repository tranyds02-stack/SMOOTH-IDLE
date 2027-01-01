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

# file tu sinh cua CommonLib can header va hau to "sv" duoc nap truoc
file(WRITE ${CMAKE_BINARY_DIR}/pch.h "#include <RE/Skyrim.h>\n#include <SKSE/SKSE.h>\nusing namespace std::literals;\n")
target_precompile_headers(IdleCam PRIVATE ${CMAKE_BINARY_DIR}/pch.h)

# header cua SKSE Menu Framework, tu tai khi build
file(DOWNLOAD
  https://raw.githubusercontent.com/Thiago099/SKSE-Menu-Framework-3-Example/aa8effa0fea681d89633541991072c7d4bbe6b93/include/SKSEMenuFramework.h
  ${CMAKE_BINARY_DIR}/sdk/SKSEMenuFramework.h
  STATUS sdk_status)
list(GET sdk_status 0 sdk_code)
if(NOT sdk_code EQUAL 0)
  message(FATAL_ERROR "Khong tai duoc SKSEMenuFramework.h: ${sdk_status}")
endif()
target_include_directories(IdleCam PRIVATE ${CMAKE_BINARY_DIR}/sdk)
target_compile_definitions(IdleCam PRIVATE NOMINMAX)

# chu tieng Viet co dau trong ma nguon
target_compile_options(IdleCam PRIVATE /utf-8)

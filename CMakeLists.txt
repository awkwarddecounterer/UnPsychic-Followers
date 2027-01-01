cmake_minimum_required(VERSION 3.23)

if(DEFINED ENV{VCPKG_ROOT} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake" CACHE STRING "")
endif()

project(
    UnPsychicFollowers
    VERSION 2.3.9
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# CommonLibSSE NG is built from the pinned submodule: one DLL for SE, AE (including 1.7) and VR.
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/CommonLibSSE-NG EXCLUDE_FROM_ALL)
include(extern/CommonLibSSE-NG/cmake/CommonLibSSE.cmake)  # add_commonlibsse_plugin()
find_package(spdlog CONFIG REQUIRED)
find_package(SimpleIni CONFIG REQUIRED)

set(HEADERS
    src/PCH.h
    src/DebugLog.h
    src/Menu.h
    src/SKSEMenuFramework.h
    src/Settings.h
    src/SneakManager.h
)

set(SOURCES
    src/PCH.cpp
    src/DebugLog.cpp
    src/Menu.cpp
    src/Settings.cpp
    src/SneakManager.cpp
    src/main.cpp
)

add_commonlibsse_plugin(${PROJECT_NAME} SOURCES ${HEADERS} ${SOURCES})
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    CommonLibSSE::CommonLibSSE
    spdlog::spdlog
    SimpleIni::SimpleIni
)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE
        /bigobj
        /utf-8
        /W4
    )

    target_compile_definitions(${PROJECT_NAME} PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )
endif()

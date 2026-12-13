cmake_minimum_required(VERSION 3.16)
project(daheng_camera LANGUAGES CXX)

find_package(OpenCV REQUIRED COMPONENTS core highgui videoio)
find_package(yaml-cpp REQUIRED)

add_executable(daheng_camera src/main.cpp src/camera.cpp src/daheng.cpp)
target_compile_features(daheng_camera PRIVATE cxx_std_17)
target_include_directories(daheng_camera PRIVATE include ${OpenCV_INCLUDE_DIRS})
if(TARGET yaml-cpp::yaml-cpp)
    target_link_libraries(daheng_camera PRIVATE ${OpenCV_LIBS} yaml-cpp::yaml-cpp)
else()
    target_link_libraries(daheng_camera PRIVATE ${OpenCV_LIBS} yaml-cpp)
endif()

set(GALAXY_SDK_ROOT "$ENV{GALAXY_SDK_ROOT}" CACHE PATH "Path to the installed Galaxy_camera directory")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    file(GLOB galaxy_home_dirs LIST_DIRECTORIES true
        "$ENV{HOME}/Galaxy_camera"
        "$ENV{HOME}/Galaxy_Linux-*/Galaxy_camera"
        "$ENV{HOME}/Galaxy_Linux-*/Galaxy_Linux-*/Galaxy_camera")
    find_path(GALAXY_INCLUDE_DIR NAMES GxIAPI.h
        HINTS ${GALAXY_SDK_ROOT} ${galaxy_home_dirs} PATH_SUFFIXES inc include)
    find_library(GALAXY_LIBRARY NAMES gxiapi HINTS /usr/lib /usr/local/lib)
    if(NOT GALAXY_LIBRARY AND GALAXY_SDK_ROOT)
        find_library(GALAXY_LIBRARY NAMES gxiapi HINTS "${GALAXY_SDK_ROOT}"
            PATH_SUFFIXES lib lib/armv8 lib/aarch64 lib/x86_64)
    endif()
    if(GALAXY_INCLUDE_DIR AND EXISTS "${GALAXY_INCLUDE_DIR}/DxImageProc.h" AND GALAXY_LIBRARY)
        target_compile_definitions(daheng_camera PRIVATE HAVE_GALAXY_SDK)
        target_include_directories(daheng_camera SYSTEM PRIVATE "${GALAXY_INCLUDE_DIR}")
        target_link_libraries(daheng_camera PRIVATE "${GALAXY_LIBRARY}")
        message(STATUS "Daheng backend enabled: ${GALAXY_LIBRARY}")
    else()
        message(STATUS "Daheng SDK not found. The OpenCV backend is available.")
    endif()
endif()

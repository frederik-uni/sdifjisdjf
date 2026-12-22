cmake_minimum_required(VERSION 3.6)

project(
        AEVRSSE
        VERSION 0.0.1
        LANGUAGES CXX)
set(PROJECT_LICENSE "MIT")
set(PROJECT_FRIENDLY_NAME ${PROJECT_NAME})
set(PROJECT_LONG_NAME "AEVRSSE CommonLibSSE-NG")
set(PROJECT_DESCRIPTION ${PROJECT_LONG_NAME})
set(PROJECT_COPYRIGHT "Copyright")

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(GNUInstallDirs)
include(addpluginsources)
find_package(directxtk CONFIG REQUIRED)
include(pluginconfig)
include(plugintarget)
include(pluginpackage)
include("${PROJECT_SOURCE_DIR}/local.cmake" OPTIONAL)

# These need Windows definitions that PCH.h removes; see src/MediaFoundation.h.
set_source_files_properties(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/MediaFoundationEncoder.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/EncoderCapabilities.cpp"
    PROPERTIES SKIP_PRECOMPILE_HEADERS ON)

######## dependencies
target_link_libraries(${PROJECT_NAME} PRIVATE ws2_32 d3d11 dxgi bcrypt shell32 ole32 mfuuid mfplat mf strmiids)

find_package(libjpeg-turbo CONFIG REQUIRED)
if(TARGET libjpeg-turbo::turbojpeg-static)
    target_link_libraries(${PROJECT_NAME} PRIVATE libjpeg-turbo::turbojpeg-static)
else()
    target_link_libraries(${PROJECT_NAME} PRIVATE libjpeg-turbo::turbojpeg)
endif()
find_package(LibDataChannel CONFIG REQUIRED)
find_path(OPENH264_INCLUDE_DIR NAMES wels/codec_api.h REQUIRED)
find_library(OPENH264_LIBRARY NAMES openh264 REQUIRED)
target_include_directories(${PROJECT_NAME} PRIVATE ${OPENH264_INCLUDE_DIR})
target_link_libraries(${PROJECT_NAME} PRIVATE LibDataChannel::LibDataChannel ${OPENH264_LIBRARY})

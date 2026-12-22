######## target
add_library(${PROJECT_NAME} SHARED ${SOURCE_FILES})
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_${CMAKE_CXX_STANDARD})

find_path(CommonLibSSEPath "include/REL/Relocation.h"
                PATHS   "${CMAKE_SOURCE_DIR}/extern/CommonLibSSE"
                        "${CMAKE_SOURCE_DIR}/extern/CommonLibSSE-NG"
                        "${CMAKE_SOURCE_DIR}/external/CommonLibSSE"
                        "${CMAKE_SOURCE_DIR}/external/CommonLibSSE-NG" NO_DEFAULT_PATH)
find_path(CommonLibVRPath "include/REL/Relocation.h"
                PATHS   "${CMAKE_SOURCE_DIR}/extern/CommonLibVR"
                        "${CMAKE_SOURCE_DIR}/external/CommonLibVR" NO_DEFAULT_PATH)
if(EXISTS "${CommonLibSSEPath}")
        set(BUILD_TESTS OFF CACHE BOOL "Disable CommonLibSSE build tests")
        add_subdirectory("${CommonLibSSEPath}" CommonLibSSE EXCLUDE_FROM_ALL)
        target_link_libraries(${PROJECT_NAME} PRIVATE CommonLibSSE::CommonLibSSE)
        target_include_directories(${PROJECT_NAME} PRIVATE CommonLibSSE::CommonLibSSE)
elseif(EXISTS "${CommonLibVRPath}" AND ENABLE_SKYRIM_VR)
        set(BUILD_SKYRIMVR ON CACHE BOOL "Build VR")
        add_subdirectory("${CommonLibVRPath}" CommonLibVR EXCLUDE_FROM_ALL)
        target_link_libraries(${PROJECT_NAME} PRIVATE CommonLibVR::CommonLibVR)
        target_include_directories(${PROJECT_NAME} PRIVATE CommonLibVR::CommonLibVR)
        target_compile_definitions(CommonLibVR PUBLIC SKYRIMVR)
else()
        ##use vcpkg
        find_package(CommonLibSSE REQUIRED)
        # CommonLibSSE exports openvr_api.lib by its path in vcpkg's build tree, which does not
        # exist when vcpkg restores the library from a cache. Use the installed copy instead.
        set(commonlib_target CommonLibSSE::CommonLibSSE)
        get_target_property(commonlib_alias ${commonlib_target} ALIASED_TARGET)
        if(commonlib_alias)
                set(commonlib_target ${commonlib_alias})
        endif()
        get_target_property(commonlib_links ${commonlib_target} INTERFACE_LINK_LIBRARIES)
        if("${commonlib_links}" MATCHES "([A-Za-z]:)?/[^;<>]*openvr_api\\.lib")
                set(commonlib_openvr "${CMAKE_MATCH_0}")
                if(NOT EXISTS "${commonlib_openvr}")
                        find_library(OPENVR_IMPORT_LIBRARY NAMES openvr_api REQUIRED)
                        string(REPLACE "${commonlib_openvr}" "${OPENVR_IMPORT_LIBRARY}" commonlib_links "${commonlib_links}")
                        set_target_properties(${commonlib_target} PROPERTIES INTERFACE_LINK_LIBRARIES "${commonlib_links}")
                        message(STATUS "CommonLibSSE: using ${OPENVR_IMPORT_LIBRARY}")
                endif()
        endif()
        target_link_libraries(${PROJECT_NAME} PRIVATE CommonLibSSE::CommonLibSSE)
        target_include_directories(${PROJECT_NAME} PRIVATE CommonLibSSE::CommonLibSSE)
endif()
find_path(DETOURS_INCLUDE_DIRS "detours/detours.h")
find_library(DETOURS_LIBRARY detours REQUIRED)

target_include_directories(${PROJECT_NAME} PRIVATE ${DETOURS_INCLUDE_DIRS})
target_link_libraries(${PROJECT_NAME} PRIVATE ${DETOURS_LIBRARY}) 

if(MSVC)
        target_compile_options(${PROJECT_NAME} PRIVATE /Zi)
        # getenv, u8path and shared_ptr atomics are intentional; /WX would reject them.
        target_compile_definitions(${PROJECT_NAME} PRIVATE _CRT_SECURE_NO_WARNINGS _SILENCE_ALL_CXX20_DEPRECATION_WARNINGS)
        target_link_options(${PROJECT_NAME} PRIVATE "$<$<CONFIG:RELEASE>:/DEBUG:FULL;/INCREMENTAL:NO;/OPT:REF,ICF>")
endif()

target_include_directories(${PROJECT_NAME}
        PRIVATE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/src>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}/cmake>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/extern/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/external/include>
        $<INSTALL_INTERFACE:src>)

target_include_directories(${PROJECT_NAME}
        PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/extern/include>
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/external/include>
        )

if(EXISTS "${CMAKE_SOURCE_DIR}/src/PCH.h")
    target_precompile_headers(${PROJECT_NAME} PRIVATE "${CMAKE_SOURCE_DIR}/src/PCH.h")
endif()
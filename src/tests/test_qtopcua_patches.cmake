cmake_minimum_required(VERSION 3.24)

find_package(Git REQUIRED)
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/qtopcua_patches.cmake")

if(NOT QTOPCUA_VERSION OR NOT IS_DIRECTORY "${QTOPCUA_SOURCE_DIR}/.git")
    message(FATAL_ERROR "Pass QTOPCUA_VERSION and QTOPCUA_SOURCE_DIR for a clean Qt OpcUa checkout")
endif()

ouaexp_patch_qtopcua("${QTOPCUA_SOURCE_DIR}")
if(NOT OUAEXP_QTOPCUA_PATCHED)
    message(FATAL_ERROR "Expected to patch the Qt OpcUa ${QTOPCUA_VERSION} checkout")
endif()

unset(OUAEXP_QTOPCUA_PATCHED)
ouaexp_patch_qtopcua("${QTOPCUA_SOURCE_DIR}")
if(OUAEXP_QTOPCUA_PATCHED)
    message(FATAL_ERROR "Reapplying the Qt OpcUa patches changed the source tree")
endif()

include(FetchContent)
find_package(Git REQUIRED)
include("${CMAKE_CURRENT_LIST_DIR}/qtopcua_patches.cmake")

function(ouaexp_copy_qtopcua_runtime target_name)
    if(WIN32)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt${QT_VERSION_MAJOR}::OpcUa>"
                "$<TARGET_FILE_DIR:${target_name}>"
            VERBATIM
        )
    endif()

    if(TARGET Qt${QT_VERSION_MAJOR}::QOpen62541Plugin)
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:${target_name}>/opcua"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt${QT_VERSION_MAJOR}::QOpen62541Plugin>"
                "$<TARGET_FILE_DIR:${target_name}>/opcua"
            VERBATIM
        )
    endif()
endfunction()

set(QTOPCUA_VERSION "${Qt6Core_VERSION}")
set(QTOPCUA_SOURCE_DIR "${CMAKE_BINARY_DIR}/_deps/qtopcua-src")
set(QTOPCUA_BUILD_DIR "${CMAKE_BINARY_DIR}/_deps/qtopcua-build")
set(QTOPCUA_INSTALL_DIR "${CMAKE_BINARY_DIR}/_deps/qtopcua-install")
set(OPCUA_OPEN62541_VERSION "v1.5.11")

function(ouaexp_generate_open62541)
    FetchContent_Declare(open62541
        GIT_REPOSITORY https://github.com/open62541/open62541.git
        GIT_TAG ${OPCUA_OPEN62541_VERSION}
        GIT_SHALLOW TRUE
        GIT_SUBMODULES ""
        SOURCE_SUBDIR cmake-populate-only
    )
    FetchContent_MakeAvailable(open62541)
    set(sdk_options ${QTOPCUA_CONFIGURE_OPTIONS})
    list(FILTER sdk_options INCLUDE REGEX "^-D(OPENSSL_|CMAKE_(C_COMPILER|OSX_ARCHITECTURES))")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env "PATH=${CMAKE_PATH}"
            "${CMAKE_COMMAND}" -G Ninja
            -S "${open62541_SOURCE_DIR}" -B "${open62541_BINARY_DIR}"
            -DCMAKE_BUILD_TYPE=Release -DUA_ENABLE_AMALGAMATION=ON -DUA_ENABLE_ENCRYPTION=OPENSSL
            -DUA_ENABLE_SUBSCRIPTIONS_EVENTS=ON -DUA_ENABLE_HISTORIZING=ON
            ${sdk_options}
        COMMAND_ERROR_IS_FATAL ANY
    )
    execute_process(
        COMMAND "${CMAKE_COMMAND}" --build "${open62541_BINARY_DIR}"
            --target open62541-amalgamation
        COMMAND_ERROR_IS_FATAL ANY
    )
    foreach(ext IN ITEMS c h)
        configure_file("${open62541_BINARY_DIR}/open62541.${ext}"
            "${qtopcua_SOURCE_DIR}/src/3rdparty/open62541/open62541.${ext}" COPYONLY)
    endforeach()
    ouaexp_patch_qtopcua("${qtopcua_SOURCE_DIR}")
endfunction()

function(ouaexp_remove_incomplete_qtopcua_source)
    if(NOT EXISTS "${QTOPCUA_SOURCE_DIR}")
        return()
    endif()
    if(EXISTS "${QTOPCUA_SOURCE_DIR}/src/opcua/client/qopcuabrowserequest.h"
       AND EXISTS "${QTOPCUA_SOURCE_DIR}/src/3rdparty/open62541/open62541.h")
        return()
    endif()
    message(STATUS "Removing incomplete Qt OpcUa source tree")
    file(REMOVE_RECURSE "${QTOPCUA_SOURCE_DIR}")
endfunction()

function(ouaexp_prepare_qtopcua_config_opt build_dir)
    file(REMOVE "${build_dir}/config.opt.in")
    file(TOUCH  "${build_dir}/config.opt.in")
endfunction()

function(ouaexp_find_qtopcua_config out_var)
    set(search_dirs
        "${QTOPCUA_INSTALL_DIR}/${CMAKE_INSTALL_LIBDIR}/cmake/Qt6OpcUa"
        "${QTOPCUA_INSTALL_DIR}/lib/cmake/Qt6OpcUa"
    )
    if(CMAKE_LIBRARY_ARCHITECTURE)
        list(APPEND search_dirs
            "${QTOPCUA_INSTALL_DIR}/lib/${CMAKE_LIBRARY_ARCHITECTURE}/cmake/Qt6OpcUa")
    endif()

    find_file(config_file
        NAMES Qt6OpcUaConfig.cmake
        PATHS ${search_dirs}
        NO_DEFAULT_PATH
        NO_CACHE
    )
    if(NOT config_file)
        file(GLOB_RECURSE config_matches
            "${QTOPCUA_INSTALL_DIR}/Qt6OpcUaConfig.cmake"
            "${QTOPCUA_INSTALL_DIR}/*/Qt6OpcUaConfig.cmake"
            "${QTOPCUA_INSTALL_DIR}/*/*/Qt6OpcUaConfig.cmake"
            "${QTOPCUA_INSTALL_DIR}/*/*/*/Qt6OpcUaConfig.cmake"
            "${QTOPCUA_INSTALL_DIR}/*/*/*/*/Qt6OpcUaConfig.cmake"
        )
        if(config_matches)
            list(GET config_matches 0 config_file)
        endif()
    endif()

    set(${out_var} "${config_file}" PARENT_SCOPE)
endfunction()

# Host Qt installations that ship their own Qt OpcUa (MSYS2, distribution packages) put its
# headers next to QtCore, so <QtOpcUa/...> resolves to the unpatched tree unless the bundled one
# is searched first -- issue #12.
function(ouaexp_find_conflicting_qtopcua_headers out_var)
    set(${out_var} "" PARENT_SCOPE)
    get_target_property(core_dirs Qt${QT_VERSION_MAJOR}::Core INTERFACE_INCLUDE_DIRECTORIES)
    foreach(dir IN LISTS core_dirs)
        if(EXISTS "${dir}/QtOpcUa/qopcuaconnectionsettings.h")
            set(${out_var} "${dir}" PARENT_SCOPE)
            return()
        endif()
    endforeach()
endfunction()

# Gives the bundled patched headers precedence, then makes the compiler prove it picked them:
# a wrong pick surfaces much later as a missing QOpcUaConnectionSettings member.
function(ouaexp_use_bundled_qtopcua_headers)
    get_target_property(opcua_dirs Qt${QT_VERSION_MAJOR}::OpcUa INTERFACE_INCLUDE_DIRECTORIES)
    if(NOT opcua_dirs)
        return()
    endif()
    include_directories(BEFORE SYSTEM ${opcua_dirs})

    ouaexp_find_conflicting_qtopcua_headers(conflicting_root)
    if(NOT conflicting_root)
        return()
    endif()
    message(STATUS
        "Host Qt ships Qt OpcUa headers in ${conflicting_root}; "
        "preferring the patched bundled headers")

    include(CheckCXXSourceCompiles)
    # The result must not be cached: a stale failure would keep failing after the environment is
    # repaired, and the check only runs when a competing header tree exists.
    unset(OUAEXP_QTOPCUA_HEADERS_PATCHED CACHE)
    set(CMAKE_REQUIRED_INCLUDES ${opcua_dirs})
    # Qt6::Core first, as ouaexp_configure_qt_target links it: that is the order which puts the
    # host Qt include root ahead of the bundled one.
    set(CMAKE_REQUIRED_LIBRARIES
        Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::OpcUa)
    set(CMAKE_REQUIRED_QUIET TRUE)
    check_cxx_source_compiles("
        #include <QtCore/qstring.h>
        #include <QtOpcUa/qopcuaconnectionsettings.h>
        int main() {
            QOpcUaConnectionSettings settings;
            settings.setSessionName(QStringLiteral(\"ouaexp\"));
            return 0;
        }" OUAEXP_QTOPCUA_HEADERS_PATCHED)
    if(NOT OUAEXP_QTOPCUA_HEADERS_PATCHED)
        message(FATAL_ERROR
            "The build resolves QtOpcUa headers to ${conflicting_root} instead of the patched "
            "bundled ones in ${QTOPCUA_INSTALL_DIR}. Remove the Qt OpcUa package from the host "
            "Qt installation, or build against a Qt that does not ship it.")
    endif()
endfunction()

ouaexp_patch_qtopcua("${QTOPCUA_SOURCE_DIR}")
set(QTOPCUA_OPENSSL_FILE "${CMAKE_BINARY_DIR}/qtopcua-openssl.txt")
set(QTOPCUA_OPENSSL_SELECTION
    "${OPCUA_OPEN62541_VERSION}|${OPENSSL_ROOT_DIR}|${OPENSSL_INCLUDE_DIR}|${OPENSSL_SSL_LIBRARY}|${OPENSSL_CRYPTO_LIBRARY}")
if(EXISTS "${QTOPCUA_OPENSSL_FILE}")
    file(READ "${QTOPCUA_OPENSSL_FILE}" QTOPCUA_PREVIOUS_OPENSSL_SELECTION)
endif()
if(EXISTS "${QTOPCUA_INSTALL_DIR}" AND
   (OUAEXP_QTOPCUA_PATCHED OR NOT QTOPCUA_OPENSSL_SELECTION STREQUAL QTOPCUA_PREVIOUS_OPENSSL_SELECTION))
    message(STATUS "Qt OpcUa sources, open62541 or OpenSSL selection changed; rebuilding the bundled backend")
    file(REMOVE_RECURSE "${QTOPCUA_BUILD_DIR}" "${QTOPCUA_INSTALL_DIR}")
    unset(Qt6OpcUa_DIR CACHE)
endif()

ouaexp_find_qtopcua_config(QTOPCUA_CONFIG_FILE)
if(QTOPCUA_CONFIG_FILE)
    get_filename_component(QTOPCUA_CONFIG_DIR "${QTOPCUA_CONFIG_FILE}" DIRECTORY)
    find_package(Qt6OpcUa CONFIG QUIET
        PATHS "${QTOPCUA_CONFIG_DIR}" NO_DEFAULT_PATH)
endif()

if(TARGET Qt6::OpcUa)
    set(Qt6OpcUa_DIR "${QTOPCUA_CONFIG_DIR}"
        CACHE PATH "Directory containing Qt6OpcUaConfig.cmake" FORCE)
    ouaexp_use_bundled_qtopcua_headers()
    return()
endif()

FetchContent_Declare(qtopcua
    GIT_REPOSITORY https://code.qt.io/qt/qtopcua.git
    GIT_TAG "v${QTOPCUA_VERSION}"
    GIT_SHALLOW TRUE
    SOURCE_DIR "${QTOPCUA_SOURCE_DIR}"
    BINARY_DIR "${QTOPCUA_BUILD_DIR}"
    SOURCE_SUBDIR cmake-populate-only
)

ouaexp_remove_incomplete_qtopcua_source()
FetchContent_MakeAvailable(qtopcua)
FetchContent_GetProperties(qtopcua)

ouaexp_find_qtopcua_config(QTOPCUA_CONFIG_FILE)

if(NOT EXISTS "${QTOPCUA_CONFIG_FILE}")
    file(MAKE_DIRECTORY "${QTOPCUA_BUILD_DIR}")
    ouaexp_prepare_qtopcua_config_opt("${QTOPCUA_BUILD_DIR}")
  
    set(QTOPCUA_CONFIGURE_OPTIONS
        -DINPUT_open62541=qt
        -DFEATURE_open62541_security=ON
        -DQT_BUILD_TESTS=OFF
        -DQT_BUILD_EXAMPLES=OFF
        "-DCMAKE_TOOLCHAIN_FILE=${Qt6_DIR}/qt.toolchain.cmake"
        "-DCMAKE_INSTALL_PREFIX=${QTOPCUA_INSTALL_DIR}"
    )

    if(NOT "$ENV{CC}" STREQUAL "")
        list(APPEND QTOPCUA_CONFIGURE_OPTIONS
            "-DCMAKE_C_COMPILER=$ENV{CC}")
    endif()
    if(NOT "$ENV{CXX}" STREQUAL "")
        list(APPEND QTOPCUA_CONFIGURE_OPTIONS
            "-DCMAKE_CXX_COMPILER=$ENV{CXX}")
    endif()

    if(OPENSSL_ROOT_DIR)
        list(APPEND QTOPCUA_CONFIGURE_OPTIONS
            "-DOPENSSL_ROOT_DIR=${OPENSSL_ROOT_DIR}")
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT OPENSSL_INCLUDE_DIR)
            list(APPEND QTOPCUA_CONFIGURE_OPTIONS
                "-DOPENSSL_INCLUDE_DIR=${OPENSSL_ROOT_DIR}/include"
                "-DOPENSSL_SSL_LIBRARY=${OPENSSL_ROOT_DIR}/lib/libssl.so"
                "-DOPENSSL_CRYPTO_LIBRARY=${OPENSSL_ROOT_DIR}/lib/libcrypto.so")
        endif()
    endif()
    foreach(openssl_var OPENSSL_INCLUDE_DIR OPENSSL_SSL_LIBRARY OPENSSL_CRYPTO_LIBRARY)
        if(${openssl_var})
            list(APPEND QTOPCUA_CONFIGURE_OPTIONS "-D${openssl_var}=${${openssl_var}}")
        endif()
    endforeach()
    if(APPLE)
        # Qt's toolchain file defaults to a universal build, but Homebrew
        # OpenSSL is single-arch; build the backend for the same architectures
        # as the application.
        if(CMAKE_OSX_ARCHITECTURES)
            set(QTOPCUA_OSX_ARCHITECTURES "${CMAKE_OSX_ARCHITECTURES}")
        else()
            set(QTOPCUA_OSX_ARCHITECTURES "${CMAKE_SYSTEM_PROCESSOR}")
        endif()
        list(APPEND QTOPCUA_CONFIGURE_OPTIONS
            "-DCMAKE_OSX_ARCHITECTURES=${QTOPCUA_OSX_ARCHITECTURES}")
    endif()

    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT "$ENV{CXX}" STREQUAL "")
        list(APPEND QTOPCUA_CONFIGURE_OPTIONS
            "-DCMAKE_SHARED_LINKER_FLAGS=-static-libgcc -static-libstdc++"
            "-DCMAKE_MODULE_LINKER_FLAGS=-static-libgcc -static-libstdc++"
            "-DCMAKE_EXE_LINKER_FLAGS=-static-libgcc -static-libstdc++")
    endif()

    # qt-cmake needs cmake and ninja on PATH, which QtCreator does not set.
    get_filename_component(CMAKE_BIN_DIR "${CMAKE_COMMAND}" DIRECTORY)
    find_program(NINJA NAMES ninja REQUIRED)
    get_filename_component(NINJA_DIR "${NINJA}" DIRECTORY)
    if(CMAKE_HOST_WIN32)
        set(CMAKE_PATH "${CMAKE_BIN_DIR};${NINJA_DIR};$ENV{PATH}")
    else()
        set(CMAKE_PATH "${CMAKE_BIN_DIR}:${NINJA_DIR}:$ENV{PATH}")
    endif()

    ouaexp_generate_open62541()
    message(STATUS
        "Configuring Qt OpcUa ${QTOPCUA_VERSION} with open62541 ${OPCUA_OPEN62541_VERSION}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env "PATH=${CMAKE_PATH}"
            "${CMAKE_COMMAND}"
            -G Ninja
            -S "${qtopcua_SOURCE_DIR}"
            -B "${QTOPCUA_BUILD_DIR}"
            ${QTOPCUA_CONFIGURE_OPTIONS}
        WORKING_DIRECTORY "${QTOPCUA_BUILD_DIR}"
        COMMAND_ERROR_IS_FATAL ANY
    )

    message(STATUS "Building and installing Qt OpcUa ${QTOPCUA_VERSION}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E env "PATH=${CMAKE_PATH}"
            "${CMAKE_COMMAND}"
            --build "${QTOPCUA_BUILD_DIR}"
            --config RelWithDebInfo
            --target install
        COMMAND_ERROR_IS_FATAL ANY
    )
endif()

ouaexp_find_qtopcua_config(QTOPCUA_CONFIG_FILE)
if(NOT QTOPCUA_CONFIG_FILE)
    message(FATAL_ERROR
        "The bundled Qt OpcUa was built but no Qt6OpcUaConfig.cmake was installed under "
        "${QTOPCUA_INSTALL_DIR}.")
endif()
file(WRITE "${QTOPCUA_OPENSSL_FILE}" "${QTOPCUA_OPENSSL_SELECTION}")
get_filename_component(QTOPCUA_CONFIG_DIR "${QTOPCUA_CONFIG_FILE}" DIRECTORY)
set(Qt6OpcUa_DIR "${QTOPCUA_CONFIG_DIR}"
    CACHE PATH "Directory containing Qt6OpcUaConfig.cmake" FORCE)
find_package(Qt6OpcUa CONFIG REQUIRED
    PATHS "${QTOPCUA_CONFIG_DIR}" NO_DEFAULT_PATH)
ouaexp_use_bundled_qtopcua_headers()

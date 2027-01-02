function(ouaexp_normalize_patch patch out_var)
    get_filename_component(name "${patch}" NAME)
    set(normalized "${CMAKE_BINARY_DIR}/qtopcua-patches/${name}")
    configure_file("${patch}" "${normalized}" @ONLY NEWLINE_STYLE UNIX)
    set(${out_var} "${normalized}" PARENT_SCOPE)
endfunction()

function(ouaexp_patch_qtopcua source_dir)
    if(NOT EXISTS "${source_dir}/.git")
        return()
    endif()
    set(patch_dir "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/patches")
    file(STRINGS "${source_dir}/src/3rdparty/open62541/open62541.h" sdk_minor
        REGEX "^#define UA_OPEN62541_VER_MINOR +[0-9]+")
    file(GLOB patches "${patch_dir}/*.patch")
    list(SORT patches)
    foreach(patch IN LISTS patches)
        get_filename_component(name "${patch}" NAME)
        if(name MATCHES "^0009-" AND QTOPCUA_VERSION VERSION_GREATER_EQUAL 6.12)
            continue()
        endif()
        if(name MATCHES "^0007-" AND sdk_minor MATCHES " +5$")
            set(patch "${patch_dir}/6.12/${name}")
        elseif(QTOPCUA_VERSION VERSION_GREATER_EQUAL 6.10 AND EXISTS "${patch_dir}/6.10/${name}")
            set(patch "${patch_dir}/6.10/${name}")
        endif()
        ouaexp_normalize_patch("${patch}" patch)
        execute_process(
            COMMAND ${GIT_EXECUTABLE} apply --reverse --check -C1 "${patch}"
            WORKING_DIRECTORY "${source_dir}"
            RESULT_VARIABLE already_applied
            OUTPUT_QUIET ERROR_QUIET
        )
        if(already_applied EQUAL 0)
            continue()
        endif()
        execute_process(
            COMMAND ${GIT_EXECUTABLE} apply -C1 "${patch}"
            WORKING_DIRECTORY "${source_dir}"
            RESULT_VARIABLE applied
            ERROR_VARIABLE apply_error
        )
        if(NOT applied EQUAL 0)
            message(FATAL_ERROR
                "The Qt OpcUa patch ${name} does not apply to qtopcua ${QTOPCUA_VERSION}: "
                "${apply_error}Rebase the patch onto the new sources, or drop it if the "
                "upstream defect it works around is fixed.")
        endif()
        message(STATUS "Applied Qt OpcUa patch ${name}")
        set(OUAEXP_QTOPCUA_PATCHED TRUE PARENT_SCOPE)
    endforeach()
endfunction()

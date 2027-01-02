file(STRINGS "${SDK_DIR}/open62541.h" version REGEX "^#define UA_OPEN62541_VERSION ")
if(NOT version STREQUAL "#define UA_OPEN62541_VERSION \"${EXPECTED_VERSION}\"")
    message(FATAL_ERROR "Expected open62541 ${EXPECTED_VERSION}, found ${version}")
endif()

file(READ "${SDK_DIR}/open62541.c" source)
foreach(fragment IN ITEMS "if(client->sessionState != UA_SESSIONSTATE_ACTIVATED)\n        return;\n\n    if(client->pendingConnectivityCheck)"
                          "isWildcardHost(&hostname)" "request.endpointUrl = getEndpointUrl(client)")
    string(FIND "${source}" "${fragment}" position)
    if(position EQUAL -1)
        message(FATAL_ERROR "Missing open62541 client patch: ${fragment}")
    endif()
endforeach()

file(STRINGS "${SDK_DIR}/open62541.h" openssl_define REGEX "^#define UA_ENABLE_ENCRYPTION_OPENSSL$")
file(STRINGS "${SDK_DIR}/../../plugins/opcua/open62541/CMakeLists.txt" plugin_define
    REGEX "^[ \t]*UA_ENABLE_ENCRYPTION_OPENSSL")
if(NOT openssl_define OR plugin_define)
    message(FATAL_ERROR "Only the generated SDK header should define UA_ENABLE_ENCRYPTION_OPENSSL")
endif()

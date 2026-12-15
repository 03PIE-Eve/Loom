cmake_minimum_required(VERSION 3.21)
include("${CMAKE_CURRENT_LIST_DIR}/WorkbenchHostReleaseContract.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/ModuleIdentity.cmake")

if(NOT IS_ABSOLUTE "${PACKAGE}" OR NOT EXISTS "${PACKAGE}" OR IS_DIRECTORY "${PACKAGE}")
    message(FATAL_ERROR "Set PACKAGE to the absolute path of a built .pluginpkg archive")
endif()
get_filename_component(asset "${PACKAGE}" NAME)
string(LENGTH "${asset}" asset_length)
if(asset_length GREATER 128 OR NOT asset MATCHES "^[A-Za-z0-9][A-Za-z0-9._-]*[.]pluginpkg$")
    message(FATAL_ERROR "The GitHub attachment name must be an ASCII .pluginpkg basename")
endif()
string(LENGTH "${WorkbenchHost_BUNDLE_CONTRACT}" contract_length)
if(NOT WorkbenchHost_VERSION MATCHES "^(0|[1-9][0-9]*)[.](0|[1-9][0-9]*)[.](0|[1-9][0-9]*)$" OR
        NOT WorkbenchHost_BUNDLE_CONTRACT MATCHES "^[1-9][0-9]*$" OR contract_length GREATER 8)
    message(FATAL_ERROR "The SDK must declare its Workbench product version and bundle contract")
endif()

get_filename_component(directory "${PACKAGE}" DIRECTORY)
file(REAL_PATH "${directory}" directory)
string(RANDOM LENGTH 20 ALPHABET 0123456789abcdef nonce)
set(stage "${directory}/.plugin_runtime-release-${nonce}")
if(EXISTS "${stage}" OR IS_SYMLINK "${stage}")
    message(FATAL_ERROR "Release staging directory already exists")
endif()
file(MAKE_DIRECTORY "${stage}")
function(read_archive_json member output)
    file(ARCHIVE_EXTRACT INPUT "${PACKAGE}" DESTINATION "${stage}" PATTERNS "${member}")
    set(path "${stage}/${member}")
    if(IS_SYMLINK "${path}" OR IS_DIRECTORY "${path}")
        message(FATAL_ERROR "${member} must be a regular archive member")
    endif()
    file(READ "${path}" content)
    set(${output} "${content}" PARENT_SCOPE)
endfunction()
read_archive_json(package.json descriptor)
string(JSON kind GET "${descriptor}" kind)
if(NOT kind STREQUAL "language")
    read_archive_json(module.json native_manifest)
endif()
file(REAL_PATH "${stage}" resolved_stage)
if(NOT resolved_stage STREQUAL stage)
    message(FATAL_ERROR "Release staging directory moved: ${stage}")
endif()
file(REMOVE_RECURSE "${stage}")

string(JSON format_type TYPE "${descriptor}" formatVersion)
string(JSON format GET "${descriptor}" formatVersion)
if(NOT format_type STREQUAL "NUMBER" OR
   (kind STREQUAL "language" AND NOT format STREQUAL "1") OR
   (NOT kind STREQUAL "language" AND NOT format STREQUAL "2") OR
   NOT kind MATCHES "^(business|desktop|desktop-layout|language|service)$")
    message(FATAL_ERROR "Native packages require formatVersion 2 and language resources require version 1")
endif()
if(kind STREQUAL "language")
    string(JSON module GET "${descriptor}" moduleId)
    string(JSON version GET "${descriptor}" version)
    set(platform any)
else()
    string(JSON module GET "${native_manifest}" moduleId)
    string(JSON version GET "${native_manifest}" moduleVersion)
    string(JSON platform GET "${native_manifest}" platform)
    string(JSON sdk_version GET "${descriptor}" workbench version)
    string(JSON sdk_contract_type TYPE "${descriptor}" workbench contract)
    string(JSON sdk_contract GET "${descriptor}" workbench contract)
    if(NOT sdk_contract_type STREQUAL "STRING" OR NOT platform STREQUAL "windows-x64" OR NOT sdk_version STREQUAL WorkbenchHost_VERSION OR
            NOT sdk_contract STREQUAL WorkbenchHost_BUNDLE_CONTRACT)
        message(FATAL_ERROR "The archive must target Windows x64 and declare the publishing SDK's Workbench contract")
    endif()
endif()
plugin_runtime_validate_module_identity("${module}" "${module}" "${version}")

file(SHA256 "${PACKAGE}" digest)
set(temporary "${stage}.json")
file(WRITE "${temporary}"
    "{\n"
    "  \"schemaVersion\": 1,\n"
    "  \"moduleId\": \"${module}\",\n"
    "  \"version\": \"${version}\",\n"
    "  \"workbenchVersion\": \"${WorkbenchHost_VERSION}\",\n"
    "  \"workbenchContract\": \"${WorkbenchHost_BUNDLE_CONTRACT}\",\n"
    "  \"platform\": \"${platform}\",\n"
    "  \"asset\": {\"name\": \"${asset}\", \"sha256\": \"${digest}\"}\n"
    "}\n")
file(RENAME "${temporary}" "${directory}/plugin-release.json")

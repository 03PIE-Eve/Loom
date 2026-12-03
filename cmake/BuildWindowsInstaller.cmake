# 由 plugin_runtime_windows_installer 在依赖目标构建后调用。发行文件位置以当前预设的构建目录为准。
cmake_minimum_required(VERSION 3.21)
include("${CMAKE_CURRENT_LIST_DIR}/WorkbenchDistribution.cmake")
if(NOT IS_ABSOLUTE "${build_dir}" OR NOT EXISTS "${build_dir}/cmake_install.cmake"
   OR NOT IS_ABSOLUTE "${payload_verifier}" OR NOT EXISTS "${payload_verifier}"
   OR NOT app_version MATCHES "^[0-9]+[.][0-9]+[.][0-9]+$")
    message(FATAL_ERROR "Run the plugin_runtime_windows_installer target from the configured Release preset.")
endif()
if(NOT IS_ABSOLUTE "$ENV{PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS}" OR NOT IS_DIRECTORY "$ENV{PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS}"
   OR NOT IS_ABSOLUTE "$ENV{PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK}" OR NOT EXISTS "$ENV{PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK}")
    message(FATAL_ERROR "Set PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS to the published .pluginpkg directory and PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK to the verified release profile.")
endif()

if(DEFINED ENV{PLUGIN_RUNTIME_ISCC} AND NOT "$ENV{PLUGIN_RUNTIME_ISCC}" STREQUAL "")
    set(iscc "$ENV{PLUGIN_RUNTIME_ISCC}")
else()
    find_program(iscc NAMES ISCC.exe
        HINTS "$ENV{LOCALAPPDATA}/Programs/Inno Setup 6"
              "$ENV{ProgramFiles}/Inno Setup 6" "$ENV{ProgramFiles\(x86\)}/Inno Setup 6")
endif()
if(NOT iscc OR NOT EXISTS "${iscc}")
    message(FATAL_ERROR "Install Inno Setup 6.6+ or set PLUGIN_RUNTIME_ISCC to the full path of ISCC.exe.")
endif()

read_workbench_distribution("${distribution_file}")
file(READ "${brand_directory}/brand.json" brand)
string(JSON display_name GET "${brand}" name)
string(JSON publisher GET "${brand}" publisher)
string(JSON installer_name ERROR_VARIABLE installer_name_error GET "${brand}" installerName)
if(installer_name_error)
    set(installer_name "Workbench")
endif()
string(LENGTH "${installer_name}" installer_name_length)
if(NOT installer_name MATCHES "^[A-Za-z0-9][A-Za-z0-9_-]*$" OR installer_name_length GREATER 48)
    message(FATAL_ERROR "installerName must be an ASCII download name of up to 48 letters, digits, hyphens or underscores.")
endif()
foreach(field IN ITEMS display_name publisher)
    string(STRIP "${${field}}" trimmed)
    if(trimmed STREQUAL "" OR NOT trimmed STREQUAL "${${field}}" OR
        trimmed MATCHES "[{}\"\r\n\t]")
        message(FATAL_ERROR "Invalid Windows installer label ${field} in ${brand_directory}/brand.json.")
    endif()
endforeach()
string(TOUPPER "${display_name}" windows_display_name)
if(display_name MATCHES "[<>:/\\|?*;,%]" OR display_name MATCHES "[.]$" OR
    windows_display_name MATCHES "^(CON|NUL|AUX|PRN|COM[1-9]|LPT[1-9])([.]|$)")
    message(FATAL_ERROR "The display name must be a valid Windows shortcut name.")
endif()

file(REAL_PATH "${build_dir}" build_root)
set(dist "${build_root}/dist")
file(MAKE_DIRECTORY "${dist}")
# 独占同一构建目录的发行文件，暂存与编译失败时保留上一份可用安装包。
file(LOCK "${build_root}/plugin_runtime-installer.lock" GUARD PROCESS TIMEOUT 60)
string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef nonce)
set(work "${build_root}/installer-${nonce}")
if(EXISTS "${work}")
    message(FATAL_ERROR "Temporary packaging directory already exists: ${work}")
endif()
file(MAKE_DIRECTORY "${work}/payload" "${work}/output")
execute_process(COMMAND "${CMAKE_COMMAND}" --install "${build_root}" --config Release
    --component PluginRuntimeRuntime --prefix "${work}/payload" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" "-DBUNDLE_INPUT=$ENV{PLUGIN_RUNTIME_DEFAULT_PLUGIN_ASSETS}"
    "-DBUNDLE_DESTINATION=${work}/payload" "-DBUNDLE_LOCK=$ENV{PLUGIN_RUNTIME_DEFAULT_PLUGIN_LOCK}"
    "-DBUNDLE_WORKBENCH_CONTRACT=${workbench_contract}"
    -P "${CMAKE_CURRENT_LIST_DIR}/StageDefaultPlugins.cmake" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" -E env "PATH=${work}/payload;$ENV{PATH}"
    "${payload_verifier}" "${work}/payload" COMMAND_ERROR_IS_FATAL ANY)

file(READ "${work}/payload/system/startup/platform-release.json" release_source)
if(DEFINED release_source_file)
    file(READ "${release_source_file}" selected_source)
    if(NOT selected_source STREQUAL release_source)
        message(FATAL_ERROR "The staged update source differs from the configured distribution.")
    endif()
endif()
string(JSON repository_id_type TYPE "${release_source}" repositoryId)
string(JSON repository_id GET "${release_source}" repositoryId)
if(NOT repository_id_type STREQUAL "NUMBER" OR NOT repository_id MATCHES "^[1-9][0-9]*$")
    message(FATAL_ERROR "Configure the distribution's numeric GitHub repository ID before packaging.")
endif()
string(JSON product GET "${release_source}" productId)
require_distribution_uuid("${product}" productId)
execute_process(COMMAND "${iscc}" /Qp "/DAppVersion=${app_version}" "/DPayloadDir=${work}/payload"
    "/DDistributionAppId=${distribution_app_id}" "/DDataDirectory=${distribution_data_directory}"
    "/DBrandDir=${brand_directory}" "/DDisplayName=${display_name}" "/DPublisher=${publisher}" "/DInstallerName=${installer_name}"
    "/O${work}/output" "${CMAKE_CURRENT_LIST_DIR}/../packaging/windows/Installer.iss"
    COMMAND_ERROR_IS_FATAL ANY)
file(GLOB outputs LIST_DIRECTORIES false RELATIVE "${work}/output" "${work}/output/*")
list(LENGTH outputs count)
if(NOT count EQUAL 1)
    message(FATAL_ERROR "Expected exactly one installer from Inno Setup, got: ${outputs}")
endif()
list(GET outputs 0 exe)
file(SHA256 "${work}/output/${exe}" digest)
file(SIZE "${work}/output/${exe}" size)
file(WRITE "${work}/output/${exe}.sha256" "${digest}  ${exe}\n")
set(manifest "platform-release.json")
file(WRITE "${work}/output/${manifest}"
    "{\n  \"schemaVersion\": 1,\n  \"productId\": \"${product}\",\n  \"version\": \"${app_version}\",\n"
    "  \"kind\": \"installer\",\n  \"platform\": \"windows-x64\",\n"
    "  \"asset\": {\"size\": ${size}, \"sha256\": \"${digest}\"}\n}\n")
# Publish the manifest last. A failed multi-file replacement must not advertise a partial candidate.
if(EXISTS "${dist}/${manifest}")
    file(RENAME "${dist}/${manifest}" "${work}/previous-manifest.json")
endif()
if(EXISTS "${dist}/${exe}.sha256")
    file(RENAME "${dist}/${exe}.sha256" "${work}/previous.sha256")
endif()
file(RENAME "${work}/output/${exe}" "${dist}/${exe}" RESULT publish_error)
if(NOT publish_error STREQUAL "0")
    if(EXISTS "${work}/previous.sha256")
        file(RENAME "${work}/previous.sha256" "${dist}/${exe}.sha256")
    endif()
    if(EXISTS "${work}/previous-manifest.json")
        file(RENAME "${work}/previous-manifest.json" "${dist}/${manifest}")
    endif()
    message(FATAL_ERROR "Could not publish ${exe}: ${publish_error}")
endif()
file(RENAME "${work}/output/${exe}.sha256" "${dist}/${exe}.sha256")
file(RENAME "${work}/output/${manifest}" "${dist}/${manifest}")
file(REAL_PATH "${work}" verified_work)
if(verified_work STREQUAL work AND IS_DIRECTORY "${work}")
    file(REMOVE_RECURSE "${work}")
endif()
message(STATUS "Installer: ${dist}/${exe}\nSHA-256: ${digest}")

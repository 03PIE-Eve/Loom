include_guard(GLOBAL)

# The caller owns the archive-producing command. This target publishes its GitHub attachments.
function(plugin_runtime_add_extension_release target)
    cmake_parse_arguments(PARSE_ARGV 1 release "" "PACKAGE" "")
    if(release_UNPARSED_ARGUMENTS OR NOT IS_ABSOLUTE "${release_PACKAGE}")
        message(FATAL_ERROR "plugin_runtime_add_extension_release requires PACKAGE with an absolute archive path")
    endif()
    set(support "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    get_filename_component(directory "${release_PACKAGE}" DIRECTORY)
    set(metadata "${directory}/plugin-release.json")
    add_custom_command(OUTPUT "${metadata}"
        COMMAND "${CMAKE_COMMAND}" "-DPACKAGE=${release_PACKAGE}" -P "${support}/WriteExtensionRelease.cmake"
        DEPENDS "${release_PACKAGE}" "${support}/WriteExtensionRelease.cmake"
            "${support}/WorkbenchHostReleaseContract.cmake" "${support}/ModuleIdentity.cmake"
        VERBATIM)
    add_custom_target(${target} ALL DEPENDS "${release_PACKAGE}" "${metadata}")
endfunction()

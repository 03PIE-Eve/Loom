include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/QtPluginContract.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/PluginRuntimeExtensionRelease.cmake")

# Product services share the resident Qt factory ABI with the desktop and workspace plugins.
function(plugin_runtime_add_bundled_service target module_id plugin_id activation deployment_dir)
    cmake_parse_arguments(PARSE_ARGV 5 bundle "" "ICON;MESSAGES;README;CHANGELOG;LICENSE" "")
    set(support "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(metadata_dir "${CMAKE_CURRENT_BINARY_DIR}/${target}/$<CONFIG>")
    set(source "${CMAKE_CURRENT_BINARY_DIR}/${target}/service_factory.cpp")
    configure_file("${support}/BundledService.cpp.in" "${source}" @ONLY)
    set(PLUGIN_RUNTIME_SDK_VERSION "${PluginRuntime_VERSION}")
    plugin_runtime_qt_toolchain_json(toolchain)
    file(GENERATE OUTPUT "${metadata_dir}/service_metadata.json"
        CONTENT "{\"moduleId\":\"${module_id}\",\"moduleVersion\":\"${PROJECT_VERSION}\",\"plugins\":[\"${plugin_id}\"],\"toolchain\":${toolchain}}\n")
    set(moc "${metadata_dir}/service_factory.moc")
    get_target_property(sdk_include_dirs PluginRuntime::Core INTERFACE_INCLUDE_DIRECTORIES)
    set(moc_includes "-I${metadata_dir}")
    foreach(directory IN LISTS sdk_include_dirs Qt5Core_INCLUDE_DIRS)
        list(APPEND moc_includes "-I${directory}")
    endforeach()
    add_custom_command(OUTPUT "${moc}"
        COMMAND Qt5::moc ${moc_includes} --output-dep-file "${source}" -o "${moc}"
        DEPENDS "${source}" "${metadata_dir}/service_metadata.json" DEPFILE "${moc}.d" VERBATIM)

    set(directory "${CMAKE_BINARY_DIR}/bin/system/${deployment_dir}")
    add_library(${target} MODULE "${source}" "${moc}")
    set_target_properties(${target} PROPERTIES PREFIX "" AUTOMOC OFF
        LIBRARY_OUTPUT_DIRECTORY "${directory}" RUNTIME_OUTPUT_DIRECTORY "${directory}")
    target_include_directories(${target} PRIVATE "${metadata_dir}")
    target_link_libraries(${target} PRIVATE PluginRuntime::QtPluginSdk)
    _plugin_runtime_qt_plugin_compile_options(${target})

    set(manifest_writer "${support}/WriteModuleManifest.cmake")
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${manifest_writer}")
    add_custom_command(TARGET ${target} POST_BUILD BYPRODUCTS "${directory}/module.json"
        COMMAND "${CMAKE_COMMAND}" "-DLIBRARY=$<TARGET_FILE:${target}>" "-DMODULE_ID=${module_id}"
            "-DPLUGIN_ID=${plugin_id}" "-DMODULE_VERSION=${PROJECT_VERSION}" -DLOADER=qt-ui -DUNLOAD_POLICY=resident
            -P "${manifest_writer}" VERBATIM)

    set(package_writer "${support}/WriteExtensionPackage.cmake")
    set(descriptor "${CMAKE_CURRENT_SOURCE_DIR}/package.json")
    set(package "${CMAKE_BINARY_DIR}/bin/system/packages/${target}.pluginpkg")
    set(package_arguments)
    set(package_dependencies ${target} "${descriptor}" "${package_writer}")
    # 清单改变时重建依赖图。归档只依赖清单实际引用的翻译。
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${descriptor}")
    file(READ "${descriptor}" package_json)
    string(JSON locales ERROR_VARIABLE localization_error LENGTH "${package_json}" localizations)
    if(NOT localization_error AND locales GREATER 0)
        math(EXPR last "${locales} - 1")
        foreach(index RANGE ${last})
            string(JSON locale MEMBER "${package_json}" localizations ${index})
            string(JSON file GET "${package_json}" localizations "${locale}")
            list(APPEND package_dependencies "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
        endforeach()
    endif()
    foreach(asset IN ITEMS ICON MESSAGES README CHANGELOG LICENSE)
        if(bundle_${asset})
            list(APPEND package_arguments "-D${asset}=${bundle_${asset}}")
            list(APPEND package_dependencies "${bundle_${asset}}")
        endif()
    endforeach()
    add_custom_command(OUTPUT "${package}"
        COMMAND "${CMAKE_COMMAND}" "-DLIBRARY=$<TARGET_FILE:${target}>" "-DPACKAGE_JSON=${descriptor}"
            ${package_arguments} "-DWORKBENCH_VERSION=${WorkbenchHost_VERSION}"
            "-DWORKBENCH_CONTRACT=${WorkbenchHost_BUNDLE_CONTRACT}" "-DOUTPUT=${package}" -P "${package_writer}"
        DEPENDS ${package_dependencies} VERBATIM)
    plugin_runtime_add_extension_release(${target}_package PACKAGE "${package}")

    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
        install(TARGETS ${target} LIBRARY DESTINATION "system/${deployment_dir}" RUNTIME DESTINATION "system/${deployment_dir}")
        install(FILES "${directory}/module.json" DESTINATION "system/${deployment_dir}")
        if(bundle_MESSAGES)
            install(FILES "${bundle_MESSAGES}" DESTINATION "system/${deployment_dir}" RENAME messages.en.json)
        endif()
        install(FILES "${package}" DESTINATION system/packages)
    endif()
endfunction()

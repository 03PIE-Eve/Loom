# Build inside the current SDK source tree, using the same manifest and package writers as external plugins.
function(plugin_runtime_mk_fixture major)
    set(target "plugin_runtime_mk_fixture_${major}")
    set(id "org.loom.test.lifecycle")
    set(version "${major}.0.0")
    set(directory "${CMAKE_CURRENT_BINARY_DIR}/mk-fixtures/$<CONFIG>/${major}")
    set(source "${PROJECT_SOURCE_DIR}/tests/fixtures/mk_plugin.cpp")
    set(metadata "${directory}/plugin_runtime_plugin_metadata.json")
    plugin_runtime_qt_toolchain_json(toolchain)
    file(GENERATE OUTPUT "${metadata}"
        CONTENT "{\"moduleId\":\"${id}\",\"moduleVersion\":\"${version}\",\"plugins\":[\"${id}\"],\"toolchain\":${toolchain}}\n")
    add_custom_command(OUTPUT "${directory}/mk_plugin.moc"
        COMMAND Qt5::moc "-I${directory}" ${qt_business_moc_includes} "${source}" -o "${directory}/mk_plugin.moc"
        DEPENDS "${source}" "${metadata}" "${PROJECT_SOURCE_DIR}/sdk/include/plugin_runtime/module/qt_plugin.hpp"
        VERBATIM)
    add_library(${target} MODULE "${source}" "${directory}/mk_plugin.moc")
    target_include_directories(${target} PRIVATE "${directory}")
    target_compile_definitions(${target} PRIVATE MK_VERSION=${major} PLUGIN_RUNTIME_QT_UI_PLUGIN_ID="${id}")
    target_link_libraries(${target} PRIVATE PluginRuntime::QtPluginSdk)
    set_target_properties(${target} PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY "${directory}"
        LIBRARY_OUTPUT_DIRECTORY "${directory}")
    plugin_runtime_target_defaults(${target})

    set(package "${directory}/${target}.pluginpkg")
    set(descriptor "${directory}/package.json")
    set(manifest "${directory}/module.json")
    set(writers "${PROJECT_SOURCE_DIR}/cmake")
    file(GENERATE OUTPUT "${descriptor}" CONTENT
        [[{"formatVersion":2,"kind":"business","name":"Lifecycle fixture","publisher":"Loom Tests"}]])
    add_custom_command(OUTPUT "${manifest}" "${package}"
        COMMAND "${CMAKE_COMMAND}" "-DLIBRARY=$<TARGET_FILE:${target}>" "-DMODULE_ID=${id}" "-DPLUGIN_ID=${id}"
            "-DMODULE_VERSION=${version}" -DLOADER=qt-ui -DUNLOAD_POLICY=resident -P "${writers}/WriteModuleManifest.cmake"
        COMMAND "${CMAKE_COMMAND}" "-DLIBRARY=$<TARGET_FILE:${target}>" "-DPACKAGE_JSON=${descriptor}"
            "-DWORKBENCH_VERSION=${PROJECT_VERSION}" "-DWORKBENCH_CONTRACT=${PLUGIN_RUNTIME_BUNDLE_CONTRACT}"
            "-DOUTPUT=${package}" -P "${writers}/WriteExtensionPackage.cmake"
        DEPENDS ${target} "${descriptor}" "${writers}/WriteModuleManifest.cmake" "${writers}/ModuleIdentity.cmake"
            "${writers}/WriteExtensionPackage.cmake" VERBATIM)
    set(mk_packages ${mk_packages} "${package}" PARENT_SCOPE)
endfunction()

set(mk_packages)
foreach(major RANGE 1 3)
    plugin_runtime_mk_fixture(${major})
endforeach()
add_custom_target(plugin_runtime_mk_fixtures DEPENDS ${mk_packages})

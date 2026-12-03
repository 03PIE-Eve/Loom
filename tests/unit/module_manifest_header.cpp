/** @file module_manifest_header.cpp
 * @brief 即使关闭 Qt 构建，模块预检的公开头仍可独立包含。
 */
#include <plugin_runtime/module/qt_manifest.hpp>
static_assert(sizeof(plugin_runtime::module::PreflightLimits) > 0, "module headers must remain independent of Qt");

#include <plugin_runtime/module/install.hpp>
#include <plugin_runtime/module/qt_module.hpp>
#include <type_traits>
static_assert(std::is_copy_constructible_v<plugin_runtime::module::InstalledArtifact>, "installation guards are shareable");
static_assert(std::is_nothrow_move_constructible_v<plugin_runtime::module::InstalledArtifact>,
              "guards transfer without allocation");

/** @file profile.cpp
 * @brief 使用正式 2.2.6 的目录实现写入随机测试档案，并在升级后用原版本回读。
 */
#include <plugin_runtime/extensions/catalog.hpp>
#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime;
using namespace plugin_runtime::extensions;

/** @brief 任一次目录操作失败均保留阶段与原始诊断。 */
template<class T> T require(Result<T> result)
{
    if (!result.hasValue()) throw std::runtime_error(result.error().phase + " " + result.error().message);
    return std::move(result).value();
}

/** @brief 不合成索引，以旧版事务同时写入两个真实原生包，并设置显示语言。 */
void verify(const QDir& samples, bool seed)
{
    Catalog catalog;
    require(catalog.recover());
    const auto entry = samples.filePath("suite/entry.pluginpkg");
    const auto member = samples.filePath("suite/member.pluginpkg");
    const auto language = samples.filePath(seed ? "language-old.pluginpkg" : "language-next.pluginpkg");
    const auto root = require(Catalog::preview(entry));
    const auto child = require(Catalog::preview(member));
    const auto locale = require(Catalog::preview(language));
    if (seed) {
        if (!require(catalog.installed()).isEmpty()) throw std::runtime_error("Expected empty profile");
        const auto staged = require(catalog.prepareLinkedInstall({
            {entry, root.packageHash, root.moduleId, QString{}, {}, {}, false},
            {member, child.packageHash, child.moduleId, QString{}, {}, {}, false}}));
        require(staged.commit());
        require(catalog.install(language, locale.packageHash, locale.moduleId, QString{}));
        require(catalog.selectLanguage(locale.moduleId, locale.packageHash, true));
    }
    const auto rows = require(catalog.installed());
    for (const auto& expected : {root, child, locale}) {
        if (std::count_if(rows.cbegin(), rows.cend(), [&](const auto& item) {
                return item.moduleId == expected.moduleId && item.version == expected.version &&
                       item.packageHash == expected.packageHash;
            }) != 1) throw std::runtime_error("Migration changed or duplicated an installed module");
    }
    const auto selected = require(catalog.selectedLanguage());
    if (selected.sha256 != locale.sha256 || selected.locale != locale.locale)
        throw std::runtime_error("Migration lost the selected language");
    std::cout << "MIGRATION PASS 2.2.6 " << (seed ? "seed" : "readback") << " language="
              << locale.version.toStdString() << " native=2" << std::endl;
}
} // namespace

/** @brief 只允许由同一跨进程验收脚本生成的隔离档案。 */
int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() != 4 || !QRegularExpression("^Single-[a-f0-9]{32}$").match(args[2]).hasMatch() ||
        (args[3] != "seed" && args[3] != "readback")) return EXIT_FAILURE;
    app.setOrganizationName("LoomTest");
    app.setApplicationName(args[2]);
    QStandardPaths::setTestModeEnabled(true);
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    if (data.dirName() != args[2] || (args[3] == "seed" && data.exists())) return EXIT_FAILURE;
    try {
        verify(QDir(args[1]), args[3] == "seed");
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "MIGRATION FAIL " << error.what() << std::endl;
        return EXIT_FAILURE;
    }
}

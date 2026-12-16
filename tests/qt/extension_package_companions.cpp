/** @file extension_package_companions.cpp
 * @brief 校验包声明、配套关系及本地原生包的工作台准入。
 */
#include "../../contracts/workbench/package_compatibility.hpp"
#include "package_p.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {
using namespace plugin_runtime::extensions;

/** @brief 在首次断言失败时报告具体的准入规则。 */
void expect(bool value, const char* reason)
{
    if (!value) throw std::runtime_error(reason);
}

/** @brief 构造带有明确仓库身份和版本范围的配套记录。 */
QJsonObject link(const QString& id, bool optional = false)
{
    return {{"moduleId", id}, {"repository", "https://github.com/Example/Companion"}, {"repositoryId", 42},
            {"minVersion", "1.0.0"}, {"maxVersion", "2.0.0"}, {"optional", optional}};
}

/** @brief 生成未填充工作台信息的包描述输入。 */
QJsonObject descriptor(const QJsonValue& companions)
{
    return {{"formatVersion", 2}, {"kind", "business"}, {"name", "Package fixture"}, {"publisher", "Example"},
            {"companions", companions}};
}

/** @brief 验证配套声明的格式、边界与被拒绝的身份组合。 */
void verifyDeclarations()
{
    const auto valid = [](const QJsonObject& metadata) {
        Package package;
        return detail::readPresentation(metadata, package).hasValue();
    };
    const auto accepts = [&](const QJsonValue& rows) { return valid(descriptor(rows)); };
    auto policy = descriptor(QJsonArray{});
    Package omitted;
    expect(detail::readPresentation(policy, omitted).hasValue() && omitted.lifecycle == "restartOnly" &&
           !omitted.stateTransfer, "missing policy must never opt in to native replacement");
    policy.insert("stateTransfer", true);
    expect(!valid(policy), "state transfer requires explicit replacement");
    policy.insert("lifecycle", "recreate");
    expect(!valid(policy), "recreate cannot transfer state between native versions");
    policy.insert("stateTransfer", false);
    expect(valid(policy), "permit same-image recreation");
    policy.insert("lifecycle", "always");
    expect(!valid(policy), "reject unknown lifecycle");
    policy.insert("lifecycle", "replaceWhenIdle");
    policy.insert("stateTransfer", "false");
    expect(!valid(policy), "require boolean state transfer");
    policy.insert("stateTransfer", true);
    Package transfer;
    expect(detail::readPresentation(policy, transfer).hasValue() && transfer.lifecycle == "replaceWhenIdle" &&
           transfer.stateTransfer, "preserve native transfer policy");
    policy.remove("companions");
    policy.insert("kind", "language");
    policy.insert("formatVersion", 1);
    expect(!valid(policy), "language resources cannot claim a native lifecycle");
    const auto first = link("org.example.one");
    expect(accepts(QJsonArray{}) && !accepts(QJsonValue::Null) && !accepts(first), "companions must be an array");
    expect(!accepts(QJsonArray{first, first}) && !accepts(QJsonArray{first, link("ORG.EXAMPLE.ONE", true)}),
           "duplicate companion modules must fail even with a different case or optionality");
    QJsonArray limit;
    for (int i = 0; i < 32; ++i) limit.append(link(QStringLiteral("org.example.p%1").arg(i)));
    expect(accepts(limit), "32 companion modules are allowed");
    limit.append(first);
    expect(!accepts(limit), "33 companion modules must fail");
    for (const auto& key : first.keys()) {
        auto row = first;
        row.remove(key);
        expect(!accepts(QJsonArray{row}), "all companion fields must be explicit");
    }
    const auto acceptsField = [&](const QString& field, QJsonValue value) {
        auto row = first;
        row.insert(field, value);
        return accepts(QJsonArray{row});
    };
    expect(!acceptsField("unknown", true) && !acceptsField("optional", 1) && !acceptsField("optional", "false"),
           "unknown fields and non-boolean optional values must fail");
    expect(!acceptsField("moduleId", "org..child") && !acceptsField("moduleId", "EXTENSION") &&
           !acceptsField("moduleId", "org.pluginruntime.startup"), "invalid or reserved module");
    expect(!acceptsField("repository", "https://github.com/example/child.git"), "repository URLs must omit .git");
    expect(!acceptsField("repository", "https://other.invalid/example/child"), "GitHub origin required");
    expect(!acceptsField("repositoryId", 0), "repository id must be positive");
    expect(!acceptsField("repositoryId", "42"), "repository id must be numeric");
    expect(!acceptsField("repositoryId", 1.25), "repository id must be an integer");
    expect(first == link("org.example.one"), "reading a shared JSON descriptor must not consume its fields");
    expect(acceptsField("repositoryId", 9007199254740991.0), "largest safe integer repository ID");
    expect(!acceptsField("repositoryId", 9007199254740992.0), "unsafe integer repository ID");
    expect(!acceptsField("minVersion", "01.2.3") && !acceptsField("minVersion", "1.2") &&
           !acceptsField("minVersion", "2.0.0") && !acceptsField("maxVersion", "0.9.9") &&
           !acceptsField("maxVersion", "2147483648.0.0") && acceptsField("maxVersion", "2147483647.0.0"),
           "canonical, representable, strictly ordered version endpoints");
    auto metadata = descriptor(QJsonArray{first});
    metadata.insert("formatVersion", 1);
    expect(!valid(metadata), "legacy native format must not cross the contract boundary");
    metadata.insert("kind", "language");
    expect(!valid(metadata), "language resources cannot request native modules");
    metadata.remove("companions");
    expect(valid(metadata), "language packages retain format 1");
}

/** @brief 对同一对包分别检查版本方向、身份冲突和默认的重启策略。 */
void verifyUpdateMode()
{
    using plugin_runtime::workbench::installedUpdateMode;
    using Mode = plugin_runtime::workbench::InstalledUpdateMode;
    Package current;
    current.moduleId = "example.module";
    current.pluginId = "example.service";
    current.kind = "service";
    current.workbenchContract = "8";
    current.lifecycle = "replaceWhenIdle";
    current.version = "1.0.0";
    current.packageHash = "archive-a";
    current.sha256 = "image-a";
    auto next = current;
    next.version = "2.0.0";
    next.packageHash = "archive-b";
    next.sha256 = "image-b";
    expect(installedUpdateMode(current, next, "8") == Mode::WhenIdle, "upgrade a compatible pair");
    expect(installedUpdateMode(next, current, "8") == Mode::OnRestart, "select an older version for restart");
    expect(installedUpdateMode(current, next, "7") == Mode::Conflict, "reject contract mismatch");
    next.version = current.version;
    expect(installedUpdateMode(current, next, "8") == Mode::Conflict, "reject changed image at the same version");
    next.version = "2.0.0";
    next.stateTransfer = true;
    expect(installedUpdateMode(current, next, "8") == Mode::Conflict, "reject transfer mismatch");
    next.stateTransfer = false;
    next.updateSource = UpdateSource{"https://github.com/example/other", 42};
    expect(installedUpdateMode(current, next, "8") == Mode::Conflict, "reject changed origin");
    next.updateSource.reset();
    next.lifecycle = "restartOnly";
    expect(installedUpdateMode(current, next, "8") == Mode::OnRestart, "both releases must opt in");
}

/** @brief 同时验证 SDK 写入的包与绕过 SDK 写入的归档。 */
void verifyLocalArchive(const QStringList& args)
{
    expect(args.size() == 6, "missing CMake or fixture path");
    QTemporaryDir directory;
    expect(directory.isValid(), "test directory");
    const auto metadata = directory.filePath("package.json");
    const auto archive = directory.filePath("fixture.pluginpkg");
    const auto run = [&](const QStringList& arguments, bool success) {
        QProcess cmake;
        cmake.setWorkingDirectory(directory.path());
        cmake.start(args.at(1), arguments);
        expect(cmake.waitForFinished(15000) && cmake.exitStatus() == QProcess::NormalExit, "CMake package writer timed out");
        if ((cmake.exitCode() == 0) != success)
            throw std::runtime_error("Unexpected package writer outcome: " + cmake.readAllStandardError().toStdString());
    };
    const auto write = [&](const QJsonObject& input) {
        QFile file(metadata);
        const auto bytes = QJsonDocument(input).toJson();
        expect(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "write fixture metadata");
    };
    const QStringList command{"-DLIBRARY=" + args[3], "-DPACKAGE_JSON=" + metadata, "-DOUTPUT=" + archive,
        "-DWORKBENCH_VERSION=" + args[4], "-DWORKBENCH_CONTRACT=" + args[5], "-P", args[2]};
    const auto first = link("org.example.one");
    write(descriptor(QJsonArray{first, link("org.example.two", true)}));
    run(command, true);
    const auto result = Catalog::preview(archive);
    if (!result.hasValue()) throw std::runtime_error(result.error().message);
    const auto& package = result.value();
    expect(package.moduleId == "org.example.root" && package.workbenchVersion == args[4] &&
        package.workbenchContract == args[5] && package.companions.size() == 2, "preview preserves the local native contract");
    using plugin_runtime::workbench::supportsWorkbenchContract;
    expect(supportsWorkbenchContract(package, args[5]), "accept a matched package");
    for (const auto* kind : {"business", "service", "desktop-layout", "desktop"}) {
        auto candidate = package;
        candidate.kind = QLatin1String(kind);
        candidate.workbenchContract = QStringLiteral("7");
        expect(!supportsWorkbenchContract(candidate, args[5]), "reject an old native contract");
        candidate.workbenchContract.clear();
        expect(!supportsWorkbenchContract(candidate, args[5]) && !supportsWorkbenchContract(candidate, {}),
               "a missing native contract cannot match the host");
    }
    Package language;
    language.kind = QStringLiteral("language");
    expect(supportsWorkbenchContract(language, args[5]), "language resources retain their independent format");
    const auto& required = package.companions.front();
    expect(required.moduleId == "org.example.one" && required.repository == "https://github.com/example/companion" &&
           required.repositoryId == 42 && required.minVersion == "1.0.0" && required.maxVersion == "2.0.0" &&
           !required.optional && package.companions.back().optional, "normalized companion declaration and order");
    const auto verifyIncompatible = [&](QStringList options) {
        run(options, true);
        const auto source = Catalog::preview(archive);
        expect(source.hasValue() && !supportsWorkbenchContract(source.value(), args[5]),
               "metadata is readable, but a nonmatching archive must not be installed");
    };
    auto legacy = command;
    legacy[4] = QStringLiteral("-DWORKBENCH_CONTRACT=7");
    verifyIncompatible(legacy);
    auto undeclared = command;
    undeclared.removeAt(4);
    undeclared.removeAt(3);
    verifyIncompatible(undeclared);
    auto update = descriptor(QJsonArray{});
    update.insert("lifecycle", "replaceWhenIdle");
    update.insert("stateTransfer", true);
    write(update);
    run(command, true);
    const auto ready = Catalog::preview(archive);
    expect(ready.hasValue() && ready.value().stateTransfer && ready.value().lifecycle == "replaceWhenIdle",
           "writer and host must agree on replacement metadata");
    update.insert("lifecycle", "restartOnly");
    write(update);
    run(command, false);
    write(descriptor(QJsonArray{first, first}));
    run(command, false);
    write(descriptor(QJsonArray{link("ORG.EXAMPLE.ROOT")}));
    run(command, false);
    // 外部工具可以绕开 SDK，读取时还需按实际模块清单检验配套关系。
    const QFileInfo module(args[3]);
    const auto manifest = module.absoluteDir().filePath("module.json");
    expect(QFile::copy(manifest, directory.filePath("module.json")) &&
           QFile::copy(args[3], directory.filePath(module.fileName())), "copy verified native fixture");
    run({"-E", "tar", "cf", "foreign.pluginpkg", "--format=zip", "package.json", "module.json", module.fileName()}, true);
    const auto rejected = Catalog::preview(directory.filePath("foreign.pluginpkg"));
    expect(!rejected.hasValue() && rejected.error().message.find("companion") != std::string::npos,
           "reader rejects a self-reference even when the package writer is bypassed");
}
}

/** @brief 执行包元数据和真实 Qt 制品组合测试。 */
int main(int argc, char** argv)
{
    QCoreApplication application(argc, argv);
    try {
        verifyDeclarations();
        verifyUpdateMode();
        verifyLocalArchive(application.arguments());
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}

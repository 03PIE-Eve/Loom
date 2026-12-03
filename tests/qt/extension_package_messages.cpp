#include "desktop_text.hpp"
#include <plugin_runtime/extensions/catalog.hpp>
#include <QTemporaryDir>
#include <cstdlib>

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    const QTemporaryDir workspace;
    if (!workspace.isValid()) return EXIT_FAILURE;

    const auto malformed = QDir(workspace.path()).filePath(QStringLiteral("malformed.pluginpkg"));
    const QByteArray data("bad archive");
    QFile file(malformed);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size()) return EXIT_FAILURE;
    file.close();
    const auto first = plugin_runtime::extensions::Catalog::preview(malformed);
    if (first.hasValue() || first.error().phase != "extensions.package" ||
        first.error().message != "Expected a ZIP archive with a package manifest and its declared resources.")
        return EXIT_FAILURE;

    const auto translated = QStringLiteral("The package is unavailable.");
    plugin_runtime::detail::DesktopMessageTranslator translator(QJsonObject{
        {plugin_runtime::detail::packageMessageTarget, QJsonObject{{"package.invalidArchive", translated}}}
    });
    application.installTranslator(&translator);
    const auto second = plugin_runtime::extensions::Catalog::preview(malformed);
    if (second.hasValue() || second.error().code != first.error().code ||
        second.error().message != translated.toStdString())
        return EXIT_FAILURE;

    return EXIT_SUCCESS;
}

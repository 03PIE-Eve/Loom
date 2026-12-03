#pragma once
#include "default_extensions.hpp"
#include <plugin_runtime/extensions/catalog.hpp>
#include <QDir>
#include <array>

namespace plugin_runtime::workbench {
enum class ProductRole { Logs, Extensions, Desktop };

struct ProductPlugin {
    QString role, moduleId, pluginId, archive, library, kind;
    extensions::UpdateSource source;

    QString manifest() const { return QStringLiteral("system/") + role + QStringLiteral("/module.json"); }
};
using ProductPlugins = std::array<ProductPlugin, 3>;

Result<ProductPlugins> readProductPlugins(const QDir& packages);

class ProductProfile final {
public:
    static Result<ProductProfile> read(const QString& applicationDirectory);
    Result<extensions::Package> package(ProductRole role) const;
    extensions::Package placeholder(ProductRole role) const;
    Result<extensions::Package> logs() const;
    Result<QVector<extensions::Package>> load(const extensions::Package& logs) const;
    Result<QVector<DefaultExtension>> defaultExtensions() const;
    const ProductPlugins& plugins() const { return plugins_; }
    const ProductPlugin& plugin(ProductRole role) const { return plugins_[static_cast<std::size_t>(role)]; }
    bool reserves(const QString& module, const QString& plugin) const;
private:
    struct Pin { QString version, digest; };
    explicit ProductProfile(QDir directory) : directory_(std::move(directory)) {}
    Result<extensions::Package> inspect(std::size_t index) const;
    QDir directory_;
    ProductPlugins plugins_;
    std::array<Pin, 3> pins_;
};
}

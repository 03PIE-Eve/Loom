#include "brand.hpp"
#include "distribution_identity.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QVariant>
#include <QtTest>

class BrandTest : public QObject {
    Q_OBJECT
private slots:
    void overridesAreIndependent()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        QDir local(temporary.path());
        const QDir defaults(QCoreApplication::applicationDirPath() + "/system/branding");
        QFile shipped(defaults.filePath("brand.json"));
        QVERIFY(shipped.open(QIODevice::ReadOnly));
        const auto brand = QJsonDocument::fromJson(shipped.readAll()).object();
        qApp->setApplicationName(QLatin1String(plugin_runtime::workbench::distribution::dataDirectory));
        const auto dataPath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        const auto apply = [&] { plugin_runtime::workbench::applyBrand(*qApp, defaults, local); };
        apply();
        QCOMPARE(qApp->applicationDisplayName(), brand.value("name").toString());
        QCOMPARE(qApp->property("workbench.brand.studio").toString(), brand.value("studio").toString());
        QVERIFY(!qApp->windowIcon().isNull());
        const auto dark = qApp->property("workbench.brand.dark").value<QIcon>().pixmap(128, 64).toImage();
        QVERIFY(!dark.isNull());
        QFile config(local.filePath("brand.json"));
        QVERIFY(config.open(QIODevice::WriteOnly));
        config.write(R"({"name":"Atlas","studio":"Studio 2"})");
        config.close();
        QImage image(16, 16, QImage::Format_ARGB32);
        image.fill(Qt::red);
        QVERIFY(image.save(local.filePath("mark-light.png")));
        apply();
        QCOMPARE(qApp->applicationDisplayName(), QString("Atlas"));
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation), dataPath);
        QCOMPARE(qApp->property("workbench.brand.studio").toString(), QString("Studio 2"));
        QCOMPARE(qApp->property("workbench.brand.light").value<QIcon>().pixmap(16, 16).toImage().pixelColor(8, 8), QColor(Qt::red));
        QCOMPARE(qApp->property("workbench.brand.dark").value<QIcon>().pixmap(128, 64).toImage(), dark);
        QVERIFY(config.open(QIODevice::WriteOnly | QIODevice::Truncate));
        config.write("{");
        config.close();
        apply();
        QCOMPARE(qApp->applicationDisplayName(), brand.value("name").toString());
    }
};
QTEST_MAIN(BrandTest)
#include "brand.moc"

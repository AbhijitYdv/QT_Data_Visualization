
#include <QApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>
#include "exporter.h"
#include "graphcontroller.h"
#include "pluginmanager.h"

#include "autogen/environment.h"

int main(int argc, char *argv[])
{
    set_qt_environment();
    QApplication app(argc, argv);
    // Names used by QSettings (window size, last session) and the About dialog.
    QApplication::setOrganizationName("DataScope");
    QApplication::setApplicationName("DataScope");
    QApplication::setApplicationVersion(DATASCOPE_VERSION);
    QApplication::setWindowIcon(QIcon(":/App/icons/datascope.png"));

    // Created before the engine so it is destroyed after it:
    // QML keeps reading from it until the engine has shut down.
    GraphController graphController;
    graphController.setRememberSession(true);

    // Chart plugins: from the app's plugin folder (see datascope_add_plugin
    // in cmake/DataScopePlugin.cmake). A broken plugin is skipped with a
    // warning, never a crash.
    PluginManager pluginManager;
    pluginManager.loadStatic();
    pluginManager.loadFrom(PluginManager::defaultPluginDir());
    qInfo().noquote() << "Chart plugins loaded:" << pluginManager.count()
                      << "from" << PluginManager::defaultPluginDir();

    // Writes the export files: per-chart PNGs (zipped) and the PDF report.
    Exporter exporter;

    QQmlApplicationEngine engine;
    QQmlContext *context = engine.rootContext();
    context->setContextProperty("graphController", &graphController);
    context->setContextProperty("exporter", &exporter);
    context->setContextProperty("pluginManager", &pluginManager);
    context->setContextProperty("qtVersion", QString::fromLatin1(qVersion()));

    const QUrl url(mainQmlFile);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreated, &app,
        [url](QObject *obj, const QUrl &objUrl) {
            if (!obj && url == objUrl)
                QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);

    engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    engine.addImportPath(":/");

    engine.load(url);

    if (engine.rootObjects().isEmpty())
        return -1;

    // Reopen the file (and X / Y / filter) from last time, if it still exists.
    graphController.reopenLastSession();

    return app.exec();
}

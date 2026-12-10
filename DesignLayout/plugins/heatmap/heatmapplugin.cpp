#include "ivisualizationplugin.h"
#include "heatmapbackend.h"

class HeatmapPlugin : public QObject, public IVisualizationPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID IVisualizationPlugin_iid)
    Q_INTERFACES(IVisualizationPlugin)

public:
    PluginMetadata metadata() const override
    {
        return {QStringLiteral("core.viz.heatmap"),
                tr("Heatmap"),
                tr("Where points cluster: X against Y, coloured by density"),
                QUrl(QStringLiteral("qrc:/plugins/heatmap_plugin/icon.svg")),
                QStringLiteral("1.0")};
    }

    bool canVisualize(QAbstractItemModel *model) const override
    {
        return model && model->columnCount() > 0;
    }

    QUrl qmlSource() const override
    {
        return QUrl(QStringLiteral("qrc:/plugins/heatmap_plugin/Heatmap.qml"));
    }

    QObject *createBackend(QAbstractItemModel *model, QObject *parent) override
    {
        auto *backend = new HeatmapBackend(model, parent);
        backend->setMaxPoints(defaultConfig().value(QStringLiteral("maxPoints")).toInt());
        return backend;
    }

    QVariantMap defaultConfig() const override
    {
        return {{QStringLiteral("maxPoints"), 5000}};
    }
};

#include "heatmapplugin.moc"

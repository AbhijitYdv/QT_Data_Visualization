import QtQuick

// Shows one chart plugin inside a DashboardCard.
//   PluginView { pluginId: "core.viz.bar" }
//
// Loads the plugin's own QML (qrc:/plugins/...), creates its backend on
// graphController.tableModel (the filtered rows), and hands it to the view
// as `backend`. Backends that have xColumn / yColumn follow the sidebar's
// column pickers; allRowsModel / filterColumn / filterValue are filled in
// too when a backend has them. If the plugin isn't installed, says so instead.
// Views that declare `exporting` get exporter.capturing, so they can hide
// their controls (sliders, pickers) while a chart is captured for an export.
// Views with a filterRequested(column, value) signal (pie, map) set the
// dashboard filter on click; the same click again clears it.
Item {
    id: root
    property string pluginId
    property QtObject backend: null
    // True once the plugin's view is loaded and has its backend (used by ExportStage).
    readonly property bool ready: loader.status === Loader.Ready && backend !== null
    // Light colours for PDF exports (ExportStage sets it; views that declare
    // `printTheme` follow it).
    property bool printTheme: false

    // Reading `count` makes this re-check whenever plugins are (re)loaded.
    readonly property bool available: pluginManager.count >= 0 && pluginManager.has(pluginId)

    anchors.fill: parent

    Loader {
        id: loader
        anchors.fill: parent
        active: root.available
        visible: !graphController.loading
        source: root.available ? pluginManager.qmlSource(root.pluginId) : ""

        onLoaded: {
            const b = pluginManager.createBackend(root.pluginId, graphController.tableModel, item)
            if (b) {
                if ("xColumn" in b)
                    b.xColumn = Qt.binding(() => graphController.xColumnName)
                if ("yColumn" in b)
                    b.yColumn = Qt.binding(() => graphController.yColumnName)
                // Optional extras, for plugins that want them (the pie):
                if ("allRowsModel" in b)
                    b.allRowsModel = graphController.allRowsModel
                if ("filterColumn" in b)
                    b.filterColumn = Qt.binding(() => graphController.filterColumnName)
                if ("filterValue" in b)
                    b.filterValue = Qt.binding(() => graphController.filterValue)
            }
            // View options (log scale, sort, reference lines...) live in
            // pluginManager per plugin id; the view reads `options` and asks
            // for changes with its optionChanged(key, value) signal.
            if ("options" in item) {
                item.options = Qt.binding(() => pluginManager.viewOptions[root.pluginId] || ({}))
                item.optionChanged.connect((key, value) => pluginManager.setViewOption(root.pluginId, key, value))
            }
            // Click to filter.
            if ("filterRequested" in item)
                item.filterRequested.connect((column, value) => graphController.toggleFilter(column, value))
            // Theme first, so the view's first draw already uses the right colours.
            if ("printTheme" in item)
                item.printTheme = Qt.binding(() => root.printTheme)
            root.backend = b
            item.backend = b
            if ("exporting" in item)
                item.exporting = Qt.binding(() => exporter.capturing)
        }
        onStatusChanged: {
            if (status === Loader.Error)
                console.warn("PluginView: could not load the view of", root.pluginId)
        }
    }

    Text {
        anchors.centerIn: parent
        visible: !root.available || loader.status === Loader.Error || graphController.loading
        text: graphController.loading ? qsTr("Loading…")
              : qsTr("Plugin \"%1\" is not installed").arg(root.pluginId)
        color: "#5a6369"
        font.pixelSize: 13
    }
}

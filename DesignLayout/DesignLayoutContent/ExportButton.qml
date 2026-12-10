import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

// Header button with an export menu (files written by `exporter`):
//   Current dashboard > PNG images (.zip) / PDF report
//       the chart cards shown (hidden ones are skipped)
//   Choose charts…
//       any installed charts, on the dashboard or not, no limit
//       (ExportChartsDialog picks them, ExportStage renders them off-screen)
// PNG: each chart its own PNG at 2x, in one zip holding DataScope_<dataset>_<time>/.
// PDF: header, summary tiles and charts (4 a page), then the five-number summary.
// While charts are captured, exporter.capturing hides their controls.
//   ExportButton { cards: [lineCard, barCard, ...]; summaryItem: summaryCards }
// With `directKind: "pdf"` (or "zip") it skips the menu: one click goes straight
// to the save dialog for the current dashboard in that format. Add
// `allCharts: true` to export every installed chart instead (charts whose
// backend says `applicable: false`, like the map without coordinates, are left out).
Rectangle {
    id: root
    property string text: qsTr("Export snapshot")
    property list<Item> cards
    property Item summaryItem: null
    property real scale2x: 2
    // "" = show the menu; "pdf" / "zip" = export the current dashboard in one click.
    property string directKind: ""
    // With directKind: every installed chart, not just the ones on the dashboard.
    property bool allCharts: false
    // Only the button that started an export shows its result (there can be two).
    property bool started: false
    // Keyboard shortcut ("" = none) and what the button does, for the tooltip.
    property string shortcut: ""
    property string hint: ""

    readonly property bool canExport: !exporter.busy && !graphController.loading
                                      && graphController.rowCount > 0

    width: label.implicitWidth + 28
    height: 34
    radius: 4
    color: mouse.pressed || exportMenu.visible ? "#22292d"
                                                : (mouse.containsMouse ? "#20262a" : "#1b2023")
    border.color: (mouse.containsMouse || exportMenu.visible) && canExport ? "#4f9a86" : "#3a4348"
    opacity: canExport ? 1.0 : 0.5

    Text {
        id: label
        anchors.centerIn: parent
        text: exporter.busy && root.started ? qsTr("Exporting…")
                                            : root.text + (root.directKind === "" ? "  ▾" : "")
        color: "#e6e8ea"
        font.pixelSize: 13
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.canExport
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.activate()
    }

    function activate() {
        if (root.directKind !== "" && root.allCharts)
            root.askWhereToSave(root.directKind, root.allApplicableCharts())
        else if (root.directKind === "pdf")
            root.askWhereToSave("pdf", root.activeCharts())
        else if (root.directKind !== "")
            root.askWhereToSave(root.directKind, null)
        else
            exportMenu.popup(root, 0, root.height + 4)
    }

    Shortcut {
        id: keys
        sequence: root.shortcut
        enabled: root.shortcut !== "" && root.canExport && !exportMenu.visible
        onActivated: root.activate()
    }

    ToolTip.visible: mouse.containsMouse && root.hint !== ""
    ToolTip.delay: 600
    ToolTip.text: root.shortcut !== "" ? qsTr("%1 (%2)").arg(root.hint).arg(keys.nativeText)
                                       : root.hint

    Menu {
        id: exportMenu
        Menu {
            title: qsTr("Current dashboard")
            MenuItem {
                text: qsTr("PNG images (.zip)")
                onTriggered: root.askWhereToSave("zip", null)
            }
            MenuItem {
                // Rendered off-screen in light colours (no flash on the dashboard).
                text: qsTr("PDF report")
                onTriggered: root.askWhereToSave("pdf", root.activeCharts())
            }
        }
        MenuItem {
            text: qsTr("Choose charts…")
            onTriggered: {
                chooser.activeIds = root.activeIds()
                chooser.open()
            }
        }
    }

    ExportChartsDialog {
        id: chooser
        onChosen: function (charts, kind) { root.askWhereToSave(kind, charts) }
    }

    // Renders the chosen charts one by one, outside the visible window area.
    ExportStage {
        id: stage
        x: -20000
        y: 0
    }

    FileDialog {
        id: saveDialog
        property string kind: "zip"
        property var chosen: null      // null = current dashboard, else [{ id, name }]
        title: kind === "pdf" ? qsTr("Save the PDF report") : qsTr("Save the chart images")
        fileMode: FileDialog.SaveFile
        defaultSuffix: kind
        nameFilters: kind === "pdf" ? [qsTr("PDF files (*.pdf)")] : [qsTr("Zip files (*.zip)")]
        onAccepted: {
            root.started = true
            if (chosen)
                root.exportChosen(chosen, kind, selectedFile)
            else if (kind === "pdf")
                root.exportPdf(selectedFile)
            else
                root.exportCards(selectedFile)
        }
    }

    function askWhereToSave(kind, chosen) {
        if (Qt.platform.os === "wasm") {
            const file = "file:///tmp/" + exporter.suggestedName(graphController.fileName, kind)
            root.started = true
            if (chosen)
                root.exportChosen(chosen, kind, file)
            else if (kind === "pdf")
                root.exportPdf(file)
            else
                root.exportCards(file)
            return
        }
        saveDialog.kind = kind
        saveDialog.chosen = chosen
        saveDialog.currentFolder = exporter.defaultFolder()
        saveDialog.selectedFile = exporter.defaultFolder() + "/"
                + exporter.suggestedName(graphController.fileName, kind)
        saveDialog.open()
    }

    // Grabs every chart card shown at 2x and hands the images to `exporter`;
    // calls `finished` once all of them are in. Returns false if none are shown.
    function grabCards(finished, extraGrabs) {
        const shown = []
        for (let i = 0; i < root.cards.length; ++i) {
            const c = root.cards[i]
            if (c && c.visible && c.width > 0 && c.height > 0)
                shown.push(c)
        }
        exporter.beginCardExport(shown.length)
        if (shown.length === 0)
            return false   // exporter already reported "no charts shown"

        let pending = shown.length + extraGrabs.length
        const done = function () {
            if (--pending === 0)
                finished()
        }
        const grab = function (item, onImage) {
            const size = Qt.size(Math.round(item.width * root.scale2x),
                                 Math.round(item.height * root.scale2x))
            const started = item.grabToImage(function (result) {
                onImage(result.image)
                done()
            }, size)
            if (!started) {            // e.g. the window isn't exposed yet
                onImage(null)
                done()
            }
        }
        // Hide chart controls first, give the charts a moment to redraw, then grab.
        exporter.capturing = true
        afterRedraw.run(function () {
            shown.forEach(function (card, index) {
                grab(card, function (image) { exporter.addCardImage(index, card.title, image) })
            })
            extraGrabs.forEach(function (extra) { grab(extra.item, extra.onImage) })
        })
        return true
    }

    function exportCards(zipFile) {
        grabCards(function () { exporter.finishCardExport(zipFile) }, [])
    }

    function summaryGrab() {
        if (root.summaryItem && root.summaryItem.visible && root.summaryItem.width > 0
                && root.summaryItem.height > 0) {
            return [{ item: root.summaryItem,
                      onImage: function (image) { exporter.setSummaryImage(image) } }]
        }
        return []
    }

    function pdfInfo() {
        const noFilter = graphController.filterColumnOptions[0]
        const filtered = graphController.filterColumnName !== noFilter
                         && graphController.filterColumnName.length > 0
        return {
            dataset: graphController.fileName,
            filter: filtered ? graphController.filterColumnName + " = " + graphController.filterValue
                             : "",
            rows: graphController.tableModel.count,
            xColumn: graphController.xColumnName,
            yColumn: graphController.yColumnName
        }
    }

    function exportPdf(pdfFile) {
        const info = pdfInfo()
        grabCards(function () {
            exporter.finishPdfExport(pdfFile, graphController.tableModel, info)
        }, summaryGrab())
    }

    // The dashboard's charts as [{ id, name }] (for PDFs, which are rendered off-screen).
    function activeCharts() {
        const ids = activeIds()
        const charts = []
        for (const plugin of pluginManager.plugins)
            if (ids.indexOf(plugin.id) >= 0)
                charts.push({ id: plugin.id, name: plugin.name })
        return charts
    }

    // Plugin ids of the chart cards on the dashboard (pre-ticked in the dialog).
    function activeIds() {
        const ids = []
        for (let i = 0; i < root.cards.length; ++i) {
            const c = root.cards[i]
            if (c && c.visible && c.content && c.content.length > 0 && c.content[0].pluginId)
                ids.push(c.content[0].pluginId)
        }
        return ids
    }

    // Same titles as the dashboard cards.
    function titleFor(chart) {
        if (chart.id === "core.viz.histogram" && graphController.yColumnName !== "")
            return chart.name + " · " + graphController.yColumnName
        return chart.name
    }

    // Every installed chart; ones that turn out not to fit the data are left out.
    function allApplicableCharts() {
        const charts = []
        for (const plugin of pluginManager.plugins)
            charts.push({ id: plugin.id, name: plugin.name, skipIfNotApplicable: true })
        return charts
    }

    function exportChosen(charts, kind, file) {
        exporter.beginCardExport(charts.length)
        if (charts.length === 0)
            return
        const list = charts.map(function (c) {
            return { id: c.id, title: root.titleFor(c), tag: c.id.split(".").pop(),
                     skipIfNotApplicable: c.skipIfNotApplicable === true }
        })
        const info = pdfInfo()
        exporter.capturing = true
        stage.forPdf = kind === "pdf"
        stage.capture(list, function () {
            stage.forPdf = false
            if (kind === "pdf")
                exporter.finishPdfExport(file, graphController.tableModel, info)
            else
                exporter.finishCardExport(file)
        })
    }

    // Runs a function once the charts have had a few frames to redraw.
    Timer {
        id: afterRedraw
        property var job: null
        interval: 150
        function run(f) { job = f; restart() }
        onTriggered: { const f = job; job = null; if (f) f() }
    }

    // Short message under the button after each export.
    Rectangle {
        id: toast
        property bool failed: false
        anchors.top: parent.bottom
        anchors.topMargin: 10
        anchors.right: parent.right
        z: 100
        width: Math.min(toastText.implicitWidth + 24, 420)
        height: toastText.implicitHeight + 16
        radius: 4
        color: failed ? "#3a2224" : "#1f2d29"
        border.color: failed ? "#a35a5f" : "#4f9a86"
        visible: false

        Text {
            id: toastText
            anchors.fill: parent
            anchors.margins: 8
            color: "#e6e8ea"
            font.pixelSize: 12
            wrapMode: Text.Wrap
        }

        Timer {
            id: toastTimer
            interval: 5000
            onTriggered: toast.visible = false
        }

        function show(message, isError) {
            toastText.text = message
            failed = isError
            visible = true
            toastTimer.restart()
        }
    }

    Connections {
        target: exporter
        function onExportFinished(path) {
            if (!root.started)
                return
            root.started = false
            const note = exporter.lastError.length > 0 ? "\n" + exporter.lastError : ""
            toast.show(qsTr("Saved to %1").arg(path) + note, false)
        }
        function onExportFailed(message) {
            if (!root.started)
                return
            root.started = false
            toast.show(qsTr("Export failed: %1").arg(message), true)
        }
    }
}

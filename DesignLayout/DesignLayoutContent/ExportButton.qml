import QtQuick
import QtQuick.Dialogs

// Header button that exports every chart card on screen as its own PNG (2x),
// into a new folder DataScope_<dataset>_<time>/ (files written by `exporter`).
//   ExportButton { cards: [lineCard, barCard, ...] }
// Hidden cards are skipped. Next steps turn this into a zip and add a PDF menu.
Rectangle {
    id: root
    property string text: qsTr("Export snapshot")
    property list<Item> cards
    property real scale2x: 2

    readonly property bool canExport: !exporter.busy && !graphController.loading
                                      && graphController.rowCount > 0

    width: label.implicitWidth + 28
    height: 34
    radius: 4
    color: mouse.pressed ? "#22292d" : (mouse.containsMouse ? "#20262a" : "#1b2023")
    border.color: mouse.containsMouse && canExport ? "#4f9a86" : "#3a4348"
    opacity: canExport ? 1.0 : 0.5

    Text {
        id: label
        anchors.centerIn: parent
        text: exporter.busy ? qsTr("Exporting…") : root.text
        color: "#e6e8ea"
        font.pixelSize: 13
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: root.canExport
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: folderDialog.open()
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("Choose where to save the chart images")
        currentFolder: exporter.defaultFolder()
        onAccepted: root.exportCards(selectedFolder)
    }

    function exportCards(folder) {
        const shown = []
        for (let i = 0; i < root.cards.length; ++i) {
            const c = root.cards[i]
            if (c && c.visible && c.width > 0 && c.height > 0)
                shown.push(c)
        }
        exporter.beginCardExport(shown.length)
        if (shown.length === 0)
            return   // exporter already reported "no charts shown"

        let pending = shown.length
        const done = function () {
            if (--pending === 0)
                exporter.finishCardExport(folder, graphController.fileName)
        }
        shown.forEach(function (card, index) {
            const size = Qt.size(Math.round(card.width * root.scale2x),
                                 Math.round(card.height * root.scale2x))
            const started = card.grabToImage(function (result) {
                exporter.addCardImage(index, card.title, result.image)
                done()
            }, size)
            if (!started) {           // e.g. the window isn't exposed yet
                exporter.addCardImage(index, card.title, null)
                done()
            }
        })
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
            const note = exporter.lastError.length > 0 ? "\n" + exporter.lastError : ""
            toast.show(qsTr("Saved to %1").arg(path) + note, false)
        }
        function onExportFailed(message) {
            toast.show(qsTr("Export failed: %1").arg(message), true)
        }
    }
}

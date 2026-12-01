import QtQuick
import QtQuick.Controls

// "Choose charts…" dialog: pick any installed chart plugins (not only the ones
// on the dashboard, and no 2 / 4 limit) and a format.
//   ExportChartsDialog { activeIds: [...]; onChosen: (charts, kind) => ... }
// `charts` is [{ id, name }] in plugin order; `kind` is "zip" or "pdf".
// The list comes from pluginManager.plugins, so new plugins show up by themselves.
Popup {
    id: dialog
    property var activeIds: []      // pre-ticked: the charts on the dashboard
    property string kind: "zip"
    property var picked: ({})       // id -> true
    readonly property int pickedCount: Object.keys(picked).length
    signal chosen(var charts, string kind)

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 420
    modal: true
    focus: true
    padding: 0
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onAboutToShow: {
        const p = {}
        for (const id of activeIds)
            if (pluginManager.has(id))
                p[id] = true
        picked = p
    }

    function toggle(id) {
        const p = Object.assign({}, picked)
        if (p[id])
            delete p[id]
        else
            p[id] = true
        picked = p
    }
    function setAll(on) {
        const p = {}
        if (on)
            for (const plugin of pluginManager.plugins)
                p[plugin.id] = true
        picked = p
    }

    background: Rectangle {
        color: "#1b2023"
        border.color: "#3a4348"
        radius: 6
    }

    contentItem: Column {
        spacing: 0

        // Title
        Column {
            width: parent.width
            padding: 16
            spacing: 4
            Text {
                text: qsTr("Export charts")
                color: "#e6e8ea"
                font.pixelSize: 15
                font.bold: true
            }
            Text {
                width: dialog.width - 32
                text: qsTr("Pick any charts, including ones that aren't on the dashboard. They use the current data, filter and column choices.")
                color: "#8a9399"
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }
        }

        Rectangle { width: parent.width; height: 1; color: "#2a3034" }

        // Select all / none
        Row {
            x: 16
            height: 34
            spacing: 14
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("%1 of %2 selected").arg(dialog.pickedCount).arg(pluginManager.count)
                color: "#8a9399"
                font.pixelSize: 11
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Select all")
                color: "#4f9a86"
                font.pixelSize: 11
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: dialog.setAll(true) }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("None")
                color: "#4f9a86"
                font.pixelSize: 11
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: dialog.setAll(false) }
            }
        }

        // Chart list
        Repeater {
            model: pluginManager.plugins
            Rectangle {
                required property var modelData
                readonly property bool on: dialog.picked[modelData.id] === true
                width: dialog.width
                height: 44
                color: rowMouse.containsMouse ? "#20262a" : "transparent"

                Rectangle {
                    id: box
                    x: 16
                    anchors.verticalCenter: parent.verticalCenter
                    width: 16
                    height: 16
                    radius: 3
                    color: parent.on ? "#4f9a86" : "transparent"
                    border.color: parent.on ? "#4f9a86" : "#5a6369"
                    Text {
                        anchors.centerIn: parent
                        visible: parent.parent.on
                        text: "✓"
                        color: "#0f1315"
                        font.pixelSize: 11
                        font.bold: true
                    }
                }
                Column {
                    anchors.left: box.right
                    anchors.leftMargin: 12
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        text: modelData.name
                        color: "#e6e8ea"
                        font.pixelSize: 13
                    }
                    Text {
                        width: parent.width
                        text: modelData.description
                        color: "#6b747a"
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }
                }
                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: dialog.toggle(modelData.id)
                }
            }
        }

        Rectangle { width: parent.width; height: 1; color: "#2a3034" }

        // Format
        Row {
            x: 16
            height: 48
            spacing: 8
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Format")
                color: "#8a9399"
                font.pixelSize: 11
                rightPadding: 6
            }
            Repeater {
                model: [{ kind: "zip", label: qsTr("PNG images (.zip)") },
                        { kind: "pdf", label: qsTr("PDF report") }]
                Rectangle {
                    required property var modelData
                    readonly property bool on: dialog.kind === modelData.kind
                    anchors.verticalCenter: parent.verticalCenter
                    width: chipText.implicitWidth + 20
                    height: 26
                    radius: 13
                    color: on ? "#1f2d29" : "transparent"
                    border.color: on ? "#4f9a86" : "#3a4348"
                    Text {
                        id: chipText
                        anchors.centerIn: parent
                        text: modelData.label
                        color: "#e6e8ea"
                        font.pixelSize: 11
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: dialog.kind = modelData.kind
                    }
                }
            }
        }

        Rectangle { width: parent.width; height: 1; color: "#2a3034" }

        // Buttons
        Item {
            width: parent.width
            height: 56
            Row {
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                Rectangle {
                    width: cancelText.implicitWidth + 28
                    height: 32
                    radius: 4
                    color: cancelMouse.containsMouse ? "#20262a" : "transparent"
                    border.color: "#3a4348"
                    Text { id: cancelText; anchors.centerIn: parent; text: qsTr("Cancel"); color: "#c9ced2"; font.pixelSize: 13 }
                    MouseArea { id: cancelMouse; anchors.fill: parent; hoverEnabled: true; onClicked: dialog.close() }
                }

                Rectangle {
                    readonly property bool enabledNow: dialog.pickedCount > 0
                    width: exportText.implicitWidth + 28
                    height: 32
                    radius: 4
                    color: enabledNow ? (exportMouse.containsMouse ? "#5aaa95" : "#4f9a86") : "#2a3034"
                    Text {
                        id: exportText
                        anchors.centerIn: parent
                        text: dialog.pickedCount === 1 ? qsTr("Export 1 chart")
                                                       : qsTr("Export %1 charts").arg(dialog.pickedCount)
                        color: parent.enabledNow ? "#0f1315" : "#6b747a"
                        font.pixelSize: 13
                    }
                    MouseArea {
                        id: exportMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: parent.enabledNow
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            const charts = []
                            for (const plugin of pluginManager.plugins)
                                if (dialog.picked[plugin.id])
                                    charts.push({ id: plugin.id, name: plugin.name })
                            dialog.close()
                            dialog.chosen(charts, dialog.kind)
                        }
                    }
                }
            }
        }
    }
}

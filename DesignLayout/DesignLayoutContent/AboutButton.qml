import QtQuick
import QtQuick.Controls

// Round "i" header button that opens the About dialog (also F1).
Rectangle {
    id: root

    width: 34
    height: 34
    radius: 17
    color: mouse.pressed ? "#22292d" : (mouse.containsMouse ? "#20262a" : "#1b2023")
    border.color: mouse.containsMouse ? "#4f9a86" : "#3a4348"

    Text {
        anchors.centerIn: parent
        text: "i"
        color: "#e6e8ea"
        font.pixelSize: 15
        font.bold: true
        font.italic: true
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: about.open()
    }

    ToolTip.visible: mouse.containsMouse
    ToolTip.delay: 600
    ToolTip.text: qsTr("About DataScope (F1)")

    Shortcut {
        sequence: "F1"
        onActivated: about.open()
    }

    Popup {
        id: about
        parent: Overlay.overlay
        anchors.centerIn: parent
        width: 440
        modal: true
        focus: true
        padding: 24
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: "#1b2023"
            radius: 8
            border.color: "#3a4348"
        }

        Column {
            width: parent.width
            spacing: 14

            Row {
                spacing: 14
                Image {
                    source: "qrc:/App/icons/datascope.png"
                    width: 56
                    height: 56
                    smooth: true
                    mipmap: true
                }
                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        text: "DataScope"
                        color: "#e6e8ea"
                        font.pixelSize: 20
                        font.bold: true
                    }
                    Text {
                        text: qsTr("Version %1 · Qt %2").arg(Qt.application.version).arg(qtVersion)
                        color: "#8a9399"
                        font.pixelSize: 12
                    }
                }
            }

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("A plugin-based C++/Qt dashboard: import CSV, Excel, JSON, GeoJSON, SQLite or XML "
                           + "data, explore it in charts, and export PNGs or a PDF report.")
                color: "#c4c9cc"
                font.pixelSize: 13
                lineHeight: 1.2
            }

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Chart plugins loaded (%1): %2")
                      .arg(pluginManager.count)
                      .arg(pluginManager.plugins.map(p => p.name).join(", "))
                color: "#8a9399"
                font.pixelSize: 12
            }

            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: qsTr("Shortcuts: %1 load · %2 export menu · %3 PDF report · Esc clear filter · F1 about")
                      .arg(nativeOpen.nativeText).arg(nativeE.nativeText).arg(nativeP.nativeText)
                color: "#8a9399"
                font.pixelSize: 12
            }

            Text {
                text: "<a href=\"https://github.com/AbhijitYdv/QT_Data_Visualization\">github.com/AbhijitYdv/QT_Data_Visualization</a>"
                textFormat: Text.StyledText
                linkColor: "#4f9a86"
                font.pixelSize: 12
                onLinkActivated: link => Qt.openUrlExternally(link)
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.NoButton
                    cursorShape: Qt.PointingHandCursor
                }
            }

            Rectangle {
                anchors.right: parent.right
                width: closeLabel.implicitWidth + 28
                height: 32
                radius: 4
                color: closeMouse.containsMouse ? "#20262a" : "#1b2023"
                border.color: closeMouse.containsMouse ? "#4f9a86" : "#3a4348"
                Text {
                    id: closeLabel
                    anchors.centerIn: parent
                    text: qsTr("Close")
                    color: "#e6e8ea"
                    font.pixelSize: 13
                }
                MouseArea {
                    id: closeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: about.close()
                }
            }
        }
    }

    // Only used to print the shortcuts the platform's way (Ctrl+O vs ⌘O).
    Shortcut { id: nativeOpen; sequence: StandardKey.Open; enabled: false }
    Shortcut { id: nativeE; sequence: "Ctrl+E"; enabled: false }
    Shortcut { id: nativeP; sequence: "Ctrl+P"; enabled: false }
}

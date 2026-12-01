import QtQuick

// Dark card with a title row (name on the left, plugin tag on the right).
// Anything placed inside the card fills the area below the title row.
// For PDF exports (ExportStage): `printTheme` makes it light, and
// `showHeader: false` drops the title row (the PDF prints a caption instead).
Rectangle {
    id: card
    property string title
    property string tag
    property bool printTheme: false
    property bool showHeader: true
    default property alias content: body.data

    color: printTheme ? "#ffffff" : "#1b2023"
    border.color: printTheme ? "#ffffff" : "#2a3034"
    border.width: 1
    radius: 4

    Item {
        id: headerRow
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: card.showHeader ? 40 : 0
        visible: card.showHeader

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: card.title
            color: card.printTheme ? "#1b2023" : "#e6e8ea"
            font.pixelSize: 13
        }

        Text {
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            text: card.tag
            color: card.printTheme ? "#5a6369" : "#8a9399"
            font.pixelSize: 11
            font.family: Qt.platform.os === "osx" ? "Menlo"
                       : Qt.platform.os === "windows" ? "Consolas"
                       : "DejaVu Sans Mono"
        }
    }

    Rectangle {
        id: divider
        anchors.top: headerRow.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        height: card.showHeader ? 1 : 0
        visible: card.showHeader
        color: card.printTheme ? "#d5dadd" : "#2a3034"
    }

    Item {
        id: body
        anchors.top: divider.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 6
        clip: true
    }
}

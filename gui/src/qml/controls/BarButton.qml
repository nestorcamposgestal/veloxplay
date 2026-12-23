import QtQuick
import QtQuick.Controls

// Button of the bar at the top of the home screen
AbstractButton {
    id: button
    property string picture
    property bool active: false

    activeFocusOnTab: true
    implicitWidth: row.implicitWidth + 28 * root.unit
    implicitHeight: 44 * root.unit
    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()

    background: Rectangle {
        radius: height / 2
        color: button.activeFocus ? root.theme.accent : (button.hovered ? root.theme.surfaceFocused : root.theme.surface)
        border.width: 1
        border.color: button.active ? root.theme.on : root.theme.outline
    }

    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8 * root.unit

            Image {
                anchors.verticalCenter: parent.verticalCenter
                visible: button.picture
                width: 22 * root.unit
                height: width
                sourceSize: Qt.size(width, height)
                source: button.picture
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: text
                text: button.text
                color: root.theme.text
                font.pixelSize: 16 * root.unit
            }
        }
    }
}

import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

// What a button does: its picture and a text. It can also be clicked.
AbstractButton {
    id: hint
    // Name of the button for root.controllerButton(), or icon with the source of another picture
    property string button
    property string picture
    // Shown instead of the picture when there is no controller
    property string key

    focusPolicy: Qt.NoFocus
    implicitWidth: row.implicitWidth + 20 * root.unit
    implicitHeight: 40 * root.unit

    background: Rectangle {
        radius: height / 2
        color: root.theme.surfaceFocused
        opacity: hint.hovered || hint.pressed ? 1.0 : 0.0
    }

    contentItem: Item {
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8 * root.unit

            Image {
                anchors.verticalCenter: parent.verticalCenter
                visible: Chiaki.controllers.length > 0
                width: 26 * root.unit
                height: width
                sourceSize: Qt.size(width, height)
                source: hint.picture ? hint.picture : root.controllerButton(hint.button)
            }

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                visible: !Chiaki.controllers.length && hint.key
                width: Math.max(height, keyLabel.implicitWidth + 14 * root.unit)
                height: 26 * root.unit
                radius: 6 * root.unit
                color: "transparent"
                border.color: root.theme.textDim

                Text {
                    id: keyLabel
                    anchors.centerIn: parent
                    text: hint.key
                    color: root.theme.textDim
                    font.pixelSize: 14 * root.unit
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: hint.text
                color: root.theme.text
                font.pixelSize: 17 * root.unit
            }
        }
    }
}

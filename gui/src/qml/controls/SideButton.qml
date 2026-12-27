import QtQuick
import QtQuick.Controls

// Round button at one side of the picture of a stream. Its name shows beside it with the mouse
// over it. It never takes the keyboard, which stays with the console.
AbstractButton {
    id: button
    property string picture
    // The name goes at the left of the button, for the ones at the right side
    property bool nameAtLeft: false
    // Something is switched off, or it ends the session
    property bool warn: false
    property bool lit: false

    signal turned(int steps)

    focusPolicy: Qt.NoFocus
    hoverEnabled: true
    implicitWidth: 46 * root.unit
    implicitHeight: implicitWidth

    background: Rectangle {
        radius: height / 2
        color: button.pressed ? Qt.darker(root.theme.accent, 1.3) : (button.hovered ? root.theme.accent : "#c0101620")
        border.width: Math.max(1, root.unit)
        border.color: button.warn ? root.theme.warning : (button.lit ? root.theme.on : "#40ffffff")
    }

    contentItem: Item {
        Image {
            anchors.centerIn: parent
            width: 22 * root.unit
            height: width
            sourceSize: Qt.size(width, height)
            source: button.picture ? "qrc:/icons/stream/" + button.picture + ".svg" : ""
        }
    }

    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: (event) => button.turned(event.angleDelta.y > 0 ? 1 : -1)
    }

    Rectangle {
        visible: button.hovered
        anchors.verticalCenter: parent.verticalCenter
        x: button.nameAtLeft ? -width - 8 * root.unit : parent.width + 8 * root.unit
        width: name.implicitWidth + 22 * root.unit
        height: 32 * root.unit
        radius: height / 2
        color: "#e0101620"

        Text {
            id: name
            anchors.centerIn: parent
            text: button.text
            color: root.theme.text
            font.pixelSize: 15 * root.unit
        }
    }
}

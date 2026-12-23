import QtQuick

import "controls" as C

// What is shown between choosing a console and its first picture, and when that fails.
// Its ring moves only while busy is set, so it stops before the first picture.
Item {
    id: screen
    property string consoleName
    property string message
    property string detail
    property string errorTitle
    property string errorText
    property bool busy: true
    property bool cancellable: false
    readonly property bool failed: errorTitle || errorText

    signal cancelled()

    C.Backdrop { anchors.fill: parent }

    Item {
        id: picture
        anchors {
            horizontalCenter: parent.horizontalCenter
            verticalCenter: parent.verticalCenter
            verticalCenterOffset: -90 * root.unit
        }
        width: 190 * root.unit
        height: width

        Rectangle {
            id: ring
            anchors.centerIn: parent
            width: parent.width
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 3 * root.unit
            border.color: root.theme.accent
            visible: screen.busy && !screen.failed

            ParallelAnimation {
                running: ring.visible && screen.visible
                loops: Animation.Infinite
                ScaleAnimator { target: ring; from: 0.75; to: 1.35; duration: 1600; easing.type: Easing.OutCubic }
                OpacityAnimator { target: ring; from: 0.9; to: 0.0; duration: 1600; easing.type: Easing.OutCubic }
            }
        }

        C.ConsoleArt {
            anchors.centerIn: parent
            width: 130 * root.unit
            height: width
            light: screen.failed ? root.theme.warning : root.theme.accent
        }
    }

    Column {
        anchors {
            top: picture.bottom
            topMargin: 26 * root.unit
            horizontalCenter: parent.horizontalCenter
        }
        width: parent.width - 80 * root.unit
        spacing: 12 * root.unit

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            visible: text
            text: screen.consoleName
            elide: Text.ElideRight
            color: root.theme.text
            font.pixelSize: 32 * root.unit
            font.weight: Font.DemiBold
        }

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: text
            text: screen.failed ? screen.errorTitle : screen.message
            color: screen.failed ? root.theme.warning : root.theme.text
            font.pixelSize: 21 * root.unit
        }

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: text
            text: screen.failed ? screen.errorText : screen.detail
            color: root.theme.textDim
            font.pixelSize: 17 * root.unit
            lineHeight: 1.25
        }
    }

    C.PadHint {
        anchors {
            horizontalCenter: parent.horizontalCenter
            bottom: parent.bottom
            bottomMargin: 26 * root.unit
        }
        visible: screen.cancellable || screen.failed
        button: "moon"
        key: "Esc"
        text: screen.failed ? qsTr("Back") : qsTr("Cancel")
        onClicked: screen.cancelled()
    }
}

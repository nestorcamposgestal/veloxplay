import QtQuick

// A line of the menu during a stream: up and down go to another line, left and right change
// its value. With the mouse only its arrows do, and a click anywhere else just goes to the line:
// settings are kept, and changing one by accident is hard to notice. Nothing in it is animated.
FocusScope {
    id: row
    property string label
    property string valueText
    // 0 to 1 draws a bar under the text; negative draws none
    property real fraction: -1
    // Whether left and right change the value; if not, it is an action
    property bool adjustable: true
    property bool danger: false
    // Title of the rows below it, that can't be chosen
    property bool heading: false
    // What it does, for the menu to show it while this is the current row
    property string help

    signal decreased()
    signal increased()
    signal activated()
    // Click on the bar, 0 to 1
    signal fractionPicked(real picked)

    readonly property bool menuRow: !heading

    width: parent ? parent.width : 0
    height: visible ? (fraction >= 0 ? 50 : 41) * root.unit : 0
    activeFocusOnTab: !heading

    Keys.onPressed: (event) => {
        switch (event.key) {
        case Qt.Key_Left:
            if (adjustable) row.decreased();
            event.accepted = true;
            break;
        case Qt.Key_Right:
            if (adjustable) row.increased();
            event.accepted = true;
            break;
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space:
            if (adjustable && fraction < 0) row.increased();
            else row.activated();
            event.accepted = true;
            break;
        }
    }

    Rectangle {
        anchors.fill: parent
        anchors.margins: 2 * root.unit
        radius: 10 * root.unit
        color: row.activeFocus ? root.theme.accent : (mouse.containsMouse ? root.theme.surfaceFocused : "transparent")
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        enabled: !row.heading
        hoverEnabled: true
        onClicked: {
            row.forceActiveFocus(Qt.MouseFocusReason);
            if (!row.adjustable)
                row.activated();
        }
    }

    component Arrow: Rectangle {
        id: arrow
        property alias text: arrowText.text
        signal clicked()
        visible: row.adjustable && !row.heading && row.fraction < 0
        width: 28 * root.unit
        height: width
        radius: 8 * root.unit
        color: arrowMouse.pressed ? "#60ffffff" : (arrowMouse.containsMouse ? "#40ffffff" : (row.activeFocus || mouse.containsMouse ? "#1cffffff" : "transparent"))

        Text {
            id: arrowText
            anchors.centerIn: parent
            color: row.activeFocus || arrowMouse.containsMouse ? root.theme.text : root.theme.textDim
            font.pixelSize: 20 * root.unit
        }

        MouseArea {
            id: arrowMouse
            anchors.fill: parent
            anchors.margins: -5 * root.unit
            hoverEnabled: true
            onClicked: {
                row.forceActiveFocus(Qt.MouseFocusReason);
                arrow.clicked();
            }
        }
    }

    Text {
        id: labelText
        anchors {
            left: parent.left
            leftMargin: 16 * root.unit
            right: value.left
            rightMargin: 8 * root.unit
            verticalCenter: parent.verticalCenter
            verticalCenterOffset: row.heading ? 8 * root.unit : row.fraction >= 0 ? -8 * root.unit : 0
        }
        elide: Text.ElideRight
        text: row.label
        color: row.heading ? root.theme.textDim : row.danger && !row.activeFocus ? root.theme.warning : root.theme.text
        font.pixelSize: (row.heading ? 14 : 17) * root.unit
        font.weight: row.heading ? Font.DemiBold : Font.Normal
    }

    Row {
        id: value
        anchors {
            right: parent.right
            rightMargin: (next.visible ? 8 : 16) * root.unit
            verticalCenter: labelText.verticalCenter
        }
        spacing: 6 * root.unit

        Arrow {
            text: "‹"
            onClicked: row.decreased()
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            // So that the left arrow stays under the mouse with most of the values
            width: next.visible ? Math.max(implicitWidth, 96 * root.unit) : implicitWidth
            horizontalAlignment: Text.AlignHCenter
            text: row.valueText
            color: row.activeFocus ? root.theme.text : root.theme.textDim
            font.pixelSize: 17 * root.unit
        }

        Arrow {
            id: next
            text: "›"
            onClicked: row.increased()
        }
    }

    Rectangle {
        id: bar
        visible: row.fraction >= 0
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            leftMargin: 16 * root.unit
            rightMargin: 16 * root.unit
            bottomMargin: 12 * root.unit
        }
        height: 6 * root.unit
        radius: height / 2
        color: row.activeFocus ? "#40ffffff" : root.theme.outline

        Rectangle {
            width: parent.width * Math.max(0, Math.min(1, row.fraction))
            height: parent.height
            radius: height / 2
            color: row.activeFocus ? root.theme.text : root.theme.accent
        }

        MouseArea {
            anchors.fill: parent
            anchors.margins: -8 * root.unit
            onPressed: row.forceActiveFocus(Qt.MouseFocusReason)
            onPositionChanged: (event) => row.fractionPicked(Math.max(0, Math.min(1, (event.x - 8 * root.unit) / bar.width)))
            onClicked: (event) => row.fractionPicked(Math.max(0, Math.min(1, (event.x - 8 * root.unit) / bar.width)))
        }
    }
}

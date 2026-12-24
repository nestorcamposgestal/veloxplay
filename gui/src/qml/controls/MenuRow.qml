import QtQuick

// A line of the menu during a stream: up and down go to another line, left and right change
// its value. Nothing in it is animated.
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
        onClicked: (event) => {
            row.forceActiveFocus(Qt.MouseFocusReason);
            const onLeftArrow = event.x > value.x - 10 * root.unit && event.x < value.x + 18 * root.unit;
            if (!row.adjustable)
                row.activated();
            else if (row.fraction < 0)
                onLeftArrow ? row.decreased() : row.increased();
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

    Text {
        id: value
        anchors {
            right: parent.right
            rightMargin: 16 * root.unit
            verticalCenter: labelText.verticalCenter
        }
        text: row.adjustable && !row.heading && row.fraction < 0 ? "‹  " + row.valueText + "  ›" : row.valueText
        color: row.activeFocus ? root.theme.text : root.theme.textDim
        font.pixelSize: 17 * root.unit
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

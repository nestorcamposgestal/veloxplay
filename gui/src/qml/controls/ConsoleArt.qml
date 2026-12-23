import QtQuick

// A generic console with a light that shows its state
Item {
    id: art
    property bool upright: true
    property color light: root.theme.off
    readonly property real side: Math.min(width, height)

    Item {
        anchors.centerIn: parent
        width: art.upright ? art.side * 0.42 : art.side * 0.92
        height: art.upright ? art.side * 0.92 : art.side * 0.30

        Rectangle {
            anchors.fill: parent
            radius: art.side * 0.07
            border.width: Math.max(1, art.side * 0.008)
            border.color: "#4a5b70"
            gradient: Gradient {
                orientation: art.upright ? Gradient.Horizontal : Gradient.Vertical
                GradientStop { position: 0.0; color: "#3b4a5e" }
                GradientStop { position: 1.0; color: "#1f2935" }
            }
        }

        // Light
        Rectangle {
            x: art.upright ? parent.width * 0.68 : parent.width * 0.08
            y: art.upright ? parent.height * 0.08 : parent.height * 0.62
            width: art.upright ? art.side * 0.022 : parent.width * 0.84
            height: art.upright ? parent.height * 0.84 : art.side * 0.022
            radius: art.side * 0.011
            color: art.light
        }

        // Disc slot
        Rectangle {
            x: art.upright ? parent.width * 0.34 : parent.width * 0.08
            y: art.upright ? parent.height * 0.18 : parent.height * 0.30
            width: art.upright ? art.side * 0.012 : parent.width * 0.42
            height: art.upright ? parent.height * 0.40 : art.side * 0.012
            color: "#0f151c"
        }
    }
}

import QtQuick

// Background of the full-screen views. It does not move, so it is drawn once.
Rectangle {
    id: backdrop
    clip: true
    gradient: Gradient {
        GradientStop { position: 0.0; color: root.theme.backgroundTop }
        GradientStop { position: 1.0; color: root.theme.background }
    }

    Repeater {
        model: [ { x: 0.62, w: 0.10, o: 0.05 }, { x: 0.76, w: 0.04, o: 0.08 }, { x: 0.83, w: 0.16, o: 0.04 } ]

        Rectangle {
            required property var modelData
            x: backdrop.width * modelData.x
            y: -backdrop.height * 0.25
            width: backdrop.width * modelData.w
            height: backdrop.height * 1.5
            rotation: 24
            antialiasing: true
            color: root.theme.accent
            opacity: modelData.o
        }
    }
}

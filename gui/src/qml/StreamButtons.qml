import QtQuick
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// Buttons at both sides of the picture while the mouse moves: the ones of the console at the left
// and the ones of the app at the right. They stay in the middle of each side because games put
// their own information in the corners, and only the borders get darker. Nothing is animated.
Item {
    id: buttons
    property bool shown: false

    signal menuRequested()
    signal disconnectRequested()

    readonly property real sideMargin: 14 * root.unit
    readonly property bool fullscreen: Chiaki.window.visibility === Window.FullScreen
    readonly property var session: Chiaki.session

    visible: shown

    // The mouse belongs to the console everywhere else
    function updateAreas() {
        const areas = [];
        if (shown) {
            for (const column of [consoleColumn, appColumn]) {
                const left = column === consoleColumn ? 0 : column.x - sideMargin;
                areas.push(Qt.rect(left, column.y - sideMargin, column.width + 2 * sideMargin, column.height + 2 * sideMargin));
            }
        }
        Chiaki.window.setPointerAreas(areas);
        Chiaki.window.setStatsOverlayInset(shown ? Math.round(appColumn.width + sideMargin) : 0);
    }

    onShownChanged: updateAreas()
    onWidthChanged: updateAreas()
    onHeightChanged: updateAreas()
    Component.onDestruction: {
        if (Chiaki.window) {
            Chiaki.window.setPointerAreas([]);
            Chiaki.window.setStatsOverlayInset(0);
        }
    }

    component Shade: Rectangle {
        property bool atRight: false
        width: 150 * root.unit
        height: buttons.height
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: atRight ? "#00000000" : "#a0000000" }
            GradientStop { position: 0.5; color: "#38000000" }
            GradientStop { position: 1.0; color: atRight ? "#a0000000" : "#00000000" }
        }
    }

    // Holds the button of the console for as long as the one of the mouse is down
    component ConsoleButton: C.SideButton {
        property int button
        onPressedChanged: if (buttons.session) buttons.session.HoldButton(button, pressed)
    }

    Shade {}

    Shade {
        anchors.right: parent.right
        atRight: true
    }

    Column {
        id: consoleColumn
        anchors {
            left: parent.left
            leftMargin: buttons.sideMargin
            verticalCenter: parent.verticalCenter
        }
        spacing: 10 * root.unit
        onHeightChanged: buttons.updateAreas()

        ConsoleButton {
            text: qsTr("Home (hold it for the home screen)")
            picture: "home"
            button: ChiakiSession.ConsoleButton.Home
        }

        ConsoleButton {
            text: qsTr("Share")
            picture: "share"
            button: ChiakiSession.ConsoleButton.Share
        }

        ConsoleButton {
            text: qsTr("Options")
            picture: "options"
            button: ChiakiSession.ConsoleButton.Options
        }

        ConsoleButton {
            text: qsTr("Touchpad button")
            picture: "touchpad"
            button: ChiakiSession.ConsoleButton.Touchpad
        }
    }

    Column {
        id: appColumn
        anchors {
            right: parent.right
            rightMargin: buttons.sideMargin
            verticalCenter: parent.verticalCenter
        }
        spacing: 10 * root.unit
        onHeightChanged: buttons.updateAreas()

        C.SideButton {
            nameAtLeft: true
            text: buttons.fullscreen ? qsTr("Exit full screen") : qsTr("Full screen")
            picture: buttons.fullscreen ? "fullscreen-exit" : "fullscreen"
            onClicked: Chiaki.window.toggleFullscreen()
        }

        C.SideButton {
            readonly property bool off: buttons.session ? buttons.session.soundOff : false
            nameAtLeft: true
            text: off ? qsTr("Sound off") : qsTr("Sound %1 % (wheel to change)").arg(Math.round(Chiaki.settings.audioVolume / 1.28))
            picture: off ? "sound-off" : "sound"
            warn: off
            onClicked: if (buttons.session) buttons.session.soundOff = !off
            onTurned: (steps) => {
                if (buttons.session)
                    buttons.session.soundOff = false;
                Chiaki.settings.audioVolume = Math.max(0, Math.min(128, Math.round(Chiaki.settings.audioVolume + steps * 6.4)));
            }
        }

        C.SideButton {
            readonly property bool off: buttons.session ? buttons.session.muted : true
            visible: buttons.session ? buttons.session.connected : false
            nameAtLeft: true
            text: off ? qsTr("Microphone off") : qsTr("Microphone on")
            picture: off ? "mic-off" : "mic"
            lit: !off
            onClicked: buttons.session.muted = !off
        }

        C.SideButton {
            nameAtLeft: true
            text: Chiaki.settings.showStreamStats ? qsTr("Hide statistics") : qsTr("Show statistics")
            picture: "stats"
            lit: Chiaki.settings.showStreamStats
            onClicked: Chiaki.settings.showStreamStats = !Chiaki.settings.showStreamStats
        }

        C.SideButton {
            nameAtLeft: true
            text: qsTr("Menu: picture, profile and more")
            picture: "menu"
            onClicked: buttons.menuRequested()
        }

        C.SideButton {
            nameAtLeft: true
            text: qsTr("Disconnect")
            picture: "disconnect"
            warn: true
            onClicked: buttons.disconnectRequested()
        }
    }
}

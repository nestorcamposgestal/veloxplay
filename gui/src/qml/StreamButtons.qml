import QtQuick
import QtQuick.Window

import org.streetpea.chiaking

import "controls" as C

// Buttons at both sides of the picture while the mouse moves: the ones of the console at the left
// and the ones of the app at the right. They stay in the middle of each side because games put
// their own information in the corners, and only the borders get darker. The one of the statistics
// is where these are, at the top right. While it connects there are only the ones of the app.
// Nothing is animated.
Item {
    id: buttons
    property bool shown: false
    // The menu and the statistics belong to the session, which the first screens don't have yet
    readonly property var session: Chiaki.session
    readonly property bool connected: session ? session.connected : false

    signal menuRequested()
    signal disconnectRequested()

    readonly property real sideMargin: 14 * root.unit
    readonly property bool fullscreen: Chiaki.window.visibility === Window.FullScreen

    visible: shown

    // Where they are: the mouse belongs to the console everywhere else
    readonly property var areas: [consoleColumn, appColumn, statsButton].filter((item) => item.visible).map((item) => {
        const left = item === consoleColumn ? 0 : item.x - sideMargin;
        return Qt.rect(left, item.y - sideMargin, item.width + 2 * sideMargin, item.height + 2 * sideMargin);
    })

    onAreasChanged: Chiaki.window.setPointerAreas(buttons, areas)
    Component.onDestruction: if (Chiaki.window) Chiaki.window.setPointerAreas(buttons, [])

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

    Shade { visible: consoleColumn.visible }

    Shade {
        anchors.right: parent.right
        atRight: true
    }

    Column {
        id: consoleColumn
        visible: buttons.connected
        anchors {
            left: parent.left
            leftMargin: buttons.sideMargin
            verticalCenter: parent.verticalCenter
        }
        spacing: 10 * root.unit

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

        C.SideButton {
            nameAtLeft: true
            text: buttons.fullscreen ? qsTr("Exit full screen") : qsTr("Full screen")
            picture: buttons.fullscreen ? "fullscreen-exit" : "fullscreen"
            onClicked: Chiaki.window.toggleFullscreen()
        }

        C.SideButton {
            readonly property bool off: buttons.session ? buttons.session.soundOff : false
            visible: buttons.session ? true : false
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
            visible: buttons.connected
            nameAtLeft: true
            text: off ? qsTr("Microphone off") : qsTr("Microphone on")
            picture: off ? "mic-off" : "mic"
            lit: !off
            onClicked: buttons.session.muted = !off
        }

        C.SideButton {
            visible: buttons.session ? true : false
            nameAtLeft: true
            text: qsTr("Menu: picture, profile and more")
            picture: "menu"
            onClicked: buttons.menuRequested()
        }

        C.SideButton {
            nameAtLeft: true
            text: buttons.connected ? qsTr("Disconnect") : qsTr("Cancel the connection")
            picture: "disconnect"
            warn: true
            onClicked: buttons.disconnectRequested()
        }
    }
    C.SideButton {
        id: statsButton
        visible: buttons.session ? true : false
        anchors {
            top: parent.top
            right: parent.right
            // Under the line of the statistics, which stays where it is
            topMargin: 46 * root.unit
            rightMargin: buttons.sideMargin
        }
        nameAtLeft: true
        text: Chiaki.settings.showStreamStats ? qsTr("Hide statistics") : qsTr("Show statistics")
        picture: "stats"
        lit: Chiaki.settings.showStreamStats
        onClicked: Chiaki.settings.showStreamStats = !Chiaki.settings.showStreamStats
    }
}

import QtQuick
import QtQuick.Window

import org.streetpea.chiaking

// The same menu in a window of its own, for the OpenGL renderer, which draws no interface
// over the video
Window {
    id: streamMenuWindow

    property bool open: false

    signal closeRequested()
    signal displaySettingsRequested()
    signal rendererSettingsRequested()
    signal disconnectRequested()

    visible: open
    flags: Qt.Tool | Qt.FramelessWindowHint
    color: "transparent"
    modality: Qt.NonModal

    onVisibleChanged: if (visible) focusTimer.restart()
    onActiveChanged: if (active && visible) focusTimer.restart()

    Shortcut {
        sequence: "Ctrl+O"
        onActivated: {
            if (streamMenuWindow.open)
                streamMenuWindow.closeRequested();
        }
    }

    Timer {
        id: focusTimer
        interval: 0
        onTriggered: {
            if (!streamMenuWindow.visible)
                return;
            streamMenuWindow.requestActivate();
            menu.focusFirst();
        }
    }

    StreamMenu {
        id: menu
        anchors.fill: parent
        focus: true
        active: streamMenuWindow.open
        onCloseRequested: streamMenuWindow.closeRequested()
        onDisplaySettingsRequested: streamMenuWindow.displaySettingsRequested()
        onRendererSettingsRequested: streamMenuWindow.rendererSettingsRequested()
        onDisconnectRequested: streamMenuWindow.disconnectRequested()
    }
}

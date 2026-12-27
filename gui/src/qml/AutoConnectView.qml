import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

// Shown while a console wakes up, before the session starts
ConnectionScreen {
    id: view
    property bool stopping: false

    message: qsTr("Waiting for the console")
    detail: qsTr("Waking it up can take up to a minute")
    busy: visible && !stopping

    function stop() {
        Chiaki.stopAutoConnect();
        root.showMainView();
    }

    function cancel() {
        if (!cancellable)
            return;
        cancellable = false;
        stopping = true;
        message = qsTr("Cancelling the connection");
        detail = "";
        failTimer.start();
    }

    onCancelled: cancel()
    StackView.onActivated: forceActiveFocus(Qt.TabFocusReason)
    Keys.onEscapePressed: cancel()

    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: view.cancel()
    }

    MouseArea {
        anchors.fill: parent
        enabled: view.cancellable
        acceptedButtons: Qt.RightButton
        onClicked: view.cancel()
    }

    // Over the area for the right button, so it goes last
    StreamButtons {
        anchors.fill: parent
        shown: Chiaki.window.pointerActive && !view.failed && view.StackView.status === StackView.Active
        onDisconnectRequested: view.cancel()
    }

    Timer {
        interval: 1500
        running: true
        onTriggered: view.cancellable = !view.stopping
    }

    Timer {
        id: failTimer
        interval: 2000
        onTriggered: view.stop()
    }

    Connections {
        target: Chiaki

        function onWakeupStartFailed() {
            view.cancellable = false;
            view.stopping = true;
            view.errorTitle = qsTr("The console did not answer");
            failTimer.start();
        }
    }
}

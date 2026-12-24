import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

import org.streetpea.chiaking

// Shown while a console is reached, or registered, over the internet
ConnectionScreen {
    id: view
    property bool allowClose: false
    property bool cancelling: false
    property bool registOnly: false
    property list<Item> restoreFocusItems

    message: qsTr("Reaching the console over the internet")
    detail: qsTr("If it is in rest mode, waking it up can take up to a minute")
    busy: visible && !failTimer.running
    cancellable: allowClose && !cancelling

    function stop() {
        if (!allowClose)
            return;
        allowClose = false;
        cancelling = true;
        message = qsTr("Cancelling the connection");
        detail = "";
        Chiaki.psnCancel(false);
    }

    function grabInput(item) {
        Chiaki.window.grabInput();
        restoreFocusItems.push(Window.window.activeFocusItem);
        if (item)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    function releaseInput() {
        Chiaki.window.releaseInput();
        let item = restoreFocusItems.pop();
        if (item && item.visible)
            item.forceActiveFocus(Qt.TabFocusReason);
    }

    StackView.onActivated: forceActiveFocus(Qt.TabFocusReason)
    onCancelled: stop()
    onFailedChanged: {
        if (failed) {
            allowClose = false;
            grabInput(view);
        }
    }
    Keys.onReturnPressed: if (failed) root.showMainView()
    Keys.onEscapePressed: {
        if (failed)
            root.showMainView();
        else
            stop();
    }

    Shortcut {
        sequence: "Ctrl+Q"
        onActivated: view.stop()
    }

    MouseArea {
        anchors.fill: parent
        enabled: view.allowClose
        acceptedButtons: Qt.RightButton
        onClicked: view.stop()
    }

    // Over the area for the right button, so it goes last
    StreamButtons {
        anchors.fill: parent
        shown: Chiaki.window.pointerActive && !view.failed && view.StackView.status === StackView.Active
        onDisconnectRequested: view.stop()
    }

    Timer {
        id: closeTimer
        interval: 1500
        running: true
        onTriggered: view.allowClose = !view.failed
    }

    Timer {
        id: failTimer
        interval: 2000
        running: false
        onTriggered: root.showMainView()
    }

    Dialog {
        id: sessionPinDialog
        parent: Overlay.overlay
        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - height) / 2)
        title: qsTr("Console Login PIN")
        modal: true
        closePolicy: Popup.NoAutoClose
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAboutToShow: {
            standardButton(Dialog.Ok).enabled = Qt.binding(function() {
                return pinField.acceptableInput;
            });
            view.grabInput(pinField);
        }
        onClosed: view.releaseInput()
        onAccepted: Chiaki.enterPin(pinField.text)
        onRejected: Chiaki.stopSession(false)
        Material.roundedScale: Material.MediumScale

        TextField {
            id: pinField
            echoMode: Chiaki.settings.streamerMode ? TextInput.Password : TextInput.Normal
            implicitWidth: 200
            validator: RegularExpressionValidator { regularExpression: /[0-9]{4}/ }
            Keys.onReturnPressed: {
                if(sessionPinDialog.standardButton(Dialog.Ok).enabled)
                    sessionPinDialog.standardButton(Dialog.Ok).clicked()
            }
        }
    }

    Connections {
        target: Chiaki

        function onConnectStateChanged() 
        {
            switch(Chiaki.connectState)
            {
                case Chiaki.PsnConnectState.LinkingConsole:
                    view.message = registOnly ? qsTr("Registering the console") : qsTr("Linking with the console")
                    view.detail = ""
                    view.allowClose = false
                    break
                case Chiaki.PsnConnectState.Retrying:
                    view.message = qsTr("No connection yet. Trying again")
                    view.detail = qsTr("A console that was in rest mode can need more than one try")
                    break
                case Chiaki.PsnConnectState.RegisteringConsole:
                    view.registOnly = true;
                    break
                case Chiaki.PsnConnectState.RegistrationFinished:
                    view.message = qsTr("The console is registered")
                    failTimer.restart()
                    break
                case Chiaki.PsnConnectState.DataConnectionStart:
                    view.message = qsTr("Linked. Opening the data connection")
                    view.allowClose = true
                    break
                case Chiaki.PsnConnectState.DataConnectionFinished:
                    view.allowClose = false
                    break
                case Chiaki.PsnConnectState.ConnectFailed:
                    view.detail = ""
                    if(!cancelling)
                        view.message = qsTr("The remote connection failed")
                    failTimer.running = true
                    break
                case Chiaki.PsnConnectState.ConnectFailedStart:
                    view.detail = ""
                    if(!cancelling)
                        view.message = qsTr("The service could not reach the console. Please try again")
                    failTimer.running = true
                    break
                case Chiaki.PsnConnectState.ConnectFailedConsoleUnreachable:
                    view.detail = ""
                    if(!cancelling)
                        view.message = qsTr("The console did not answer over the connection. This kind of network may not be supported")
                    failTimer.running = true
                    break
                case Chiaki.PsnConnectState.WaitingForInternet:
                    view.message = qsTr("Connecting to the remote service")
                    break
            }
        }

        function onSessionChanged() 
        {
            // Between two tries there is no session, but this screen stays
            if (!Chiaki.session && Chiaki.connectState != Chiaki.PsnConnectState.Retrying) {
                if (view.failed)
                    failTimer.start();
                else if(!failTimer.running)
                    root.showMainView();
            }
        }

        function onSessionError(title, text)
        {
            view.errorTitle = title;
            view.errorText = text;
            closeTimer.start();
        }

        function onSessionPinDialogRequested() 
        {
            if (sessionPinDialog.opened)
                return;
            sessionPinDialog.open();
        }
    }
}

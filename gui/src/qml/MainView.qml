import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

import "controls" as C

// Home: a row of consoles to pick from, and what can be done with the picked one
Item {
    id: home

    // Consoles to show. hostIndex is the position in Chiaki.hosts, which the backend expects.
    property var cards: []
    property string cardsKey
    property int current: 0
    property bool cardChosen: false
    readonly property var currentHost: current < cards.length ? cards[current] : null
    // The card after the last console adds one by address
    readonly property bool addSelected: current >= cards.length

    function hostId(host) {
        return host.mac ? host.mac : (host.duid ? host.duid : host.address);
    }

    // The backend reports the consoles again each time it hears from one. The cards are made
    // anew only when something in them changed, and the picked console stays picked.
    function updateCards() {
        const list = [];
        const hosts = Chiaki.hosts;
        for (let i = 0; i < hosts.length; i++) {
            if (hosts[i].display)
                list.push(Object.assign({ hostIndex: i }, hosts[i]));
        }
        // The registered ones first, which are the ones that can be played on
        list.sort((a, b) => (b.registered ? 1 : 0) - (a.registered ? 1 : 0));
        const key = JSON.stringify(list);
        if (key === cardsKey)
            return;
        // Until a card is chosen by hand the first one stays selected, whichever console answers first
        const picked = cardChosen && currentHost ? hostId(currentHost) : "";
        const hadCards = cards.length > 0;
        cardsKey = key;
        cards = list;
        let index = list.findIndex((host) => picked && hostId(host) === picked);
        if (index < 0)
            index = cardChosen && hadCards ? Math.min(current, list.length) : 0;
        current = index;
    }

    function moveCard(by) {
        cardChosen = true;
        current = Math.max(0, Math.min(cards.length, current + by));
    }

    function stateOf(host) {
        if (host.duid && !host.discovered)
            return { text: qsTr("Remote connection"), color: root.theme.on };
        if (!host.registered)
            return { text: qsTr("Not registered"), color: root.theme.off };
        if (host.state === "ready")
            return { text: qsTr("On"), color: root.theme.on };
        if (host.state === "standby")
            return { text: qsTr("Rest mode"), color: root.theme.standby };
        return { text: qsTr("Not found on this network"), color: root.theme.off };
    }

    function detailOf(host) {
        if (host.app)
            return host.app;
        if (host.duid)
            return host.discovered ? qsTr("Can be registered automatically") : "";
        if (!host.address || (host.manual && host.name === host.address))
            return host.manual ? qsTr("Added by address") : "";
        return Chiaki.settings.streamerMode ? "" : host.address;
    }

    function canWake(host) { return host && host.registered && !host.duid && !host.discovered; }
    function canDelete(host) { return host && host.manual; }
    function canHide(host) { return host && !host.manual && host.discovered && !host.registered; }

    function activate() {
        const host = currentHost;
        if (!host) {
            root.showManualHostDialog();
            return;
        }
        if (host.discovered)
            Chiaki.connectToHost(host.hostIndex, host.name);
        else
            Chiaki.connectToHost(host.hostIndex);
    }

    function wake() {
        if (canWake(currentHost))
            Chiaki.wakeUpHost(currentHost.hostIndex);
    }

    function remove() {
        const host = currentHost;
        if (canDelete(host))
            root.showConfirmDialog(qsTr("Delete Console"), qsTr("Are you sure you want to delete this console?"), () => {
                // Its place in the list can change while the question is open
                const found = cards.find((card) => card.manual && hostId(card) === hostId(host));
                if (found)
                    Chiaki.deleteHost(found.hostIndex);
            });
        else if (canHide(host))
            root.showConfirmDialog(qsTr("Hide Console"), qsTr("Are you sure you want to hide this console?") + "\n\n" + qsTr("Note: You can unhide from the Consoles section of the Settings under Hidden Consoles"), () => Chiaki.hideHost(host.mac, host.name));
    }

    function setPin() {
        if (currentHost && currentHost.registered)
            root.showConsolePinDialog(currentHost.hostIndex);
    }

    function quit() {
        root.showConfirmDialog(qsTr("Quit"), qsTr("Are you sure you want to quit?"), () => Qt.quit());
    }

    StackView.onActivated: {
        updateCards();
        cardRow.forceActiveFocus(Qt.TabFocusReason);
        if(!Chiaki.autoConnect && !root.initialAsk && !Chiaki.window.directStream)
        {
            root.initialAsk = true;
            if(Chiaki.settings.addSteamShortcutAsk && (typeof Chiaki.createSteamShortcut === "function"))
                root.showRemindDialog(qsTr("Official Steam artwork + controller layout"), qsTr("Would you like to either create a new non-Steam game for VeloxPlay\nor update an existing non-Steam game with the official artwork and controller layout?") + "\n\n" + qsTr("(Note: If you select no now and want to do this later, click the button or press R3 from the main menu.)"), false, () => root.showSteamShortcutDialog(true));
            else if(Chiaki.settings.remotePlayAsk)
            {
                if(!Chiaki.settings.psnRefreshToken || !Chiaki.settings.psnAuthToken || !Chiaki.settings.psnAuthTokenExpiry || !Chiaki.settings.psnAccountId)
                    root.showRemindDialog(qsTr("Remote Play via PSN"), qsTr("Would you like to connect to PSN?\nThis enables:\n- Automatic registration\n- Playing outside of your home network without port forwarding?") + "\n\n" + qsTr("(Note: If you select no now and want to do this later, go to the Config section of the settings.)"), true, () => root.showPSNTokenDialog(false));
                else
                    Chiaki.settings.remotePlayAsk = false;
            }
        }
        if (!Chiaki.autoConnect && !Chiaki.session)
            root.askBitrate();
    }
    Component.onCompleted: updateCards()

    Connections {
        target: Chiaki
        function onHostsChanged() { home.updateCards() }
    }

    Keys.onMenuPressed: root.showSettingsDialog()
    Keys.onYesPressed: wake()
    Keys.onNoPressed: remove()
    Keys.onEscapePressed: quit()
    Keys.onPressed: (event) => {
        if (event.modifiers)
            return;
        switch (event.key) {
        case Qt.Key_PageUp:
        case Qt.Key_P:
            setPin();
            event.accepted = true;
            break;
        case Qt.Key_PageDown:
            if (Chiaki.settings.psnAuthToken) Chiaki.refreshPsnToken();
            event.accepted = true;
            break;
        case Qt.Key_F1:
            if (typeof Chiaki.createSteamShortcut === "function") root.showSteamShortcutDialog(false);
            event.accepted = true;
            break;
        case Qt.Key_F2:
            root.showManualHostDialog();
            event.accepted = true;
            break;
        case Qt.Key_W:
            wake();
            event.accepted = true;
            break;
        case Qt.Key_Delete:
            remove();
            event.accepted = true;
            break;
        }
    }

    C.Backdrop { anchors.fill: parent }

    // Top bar
    Row {
        anchors {
            left: parent.left
            leftMargin: 40 * root.unit
            verticalCenter: bar.verticalCenter
        }
        spacing: 12 * root.unit

        Image {
            width: 38 * root.unit
            height: width
            sourceSize: Qt.size(width, height)
            source: "qrc:/icons/veloxplay.svg"
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "VeloxPlay"
            color: root.theme.text
            font.pixelSize: 24 * root.unit
            font.weight: Font.DemiBold
        }
    }

    Row {
        id: bar
        anchors {
            top: parent.top
            right: parent.right
            topMargin: 28 * root.unit
            rightMargin: 40 * root.unit
        }
        spacing: 10 * root.unit

        function move(from, step) {
            for (let i = from + step; i >= 0 && i < children.length; i += step) {
                if (children[i].visible && children[i].activeFocusOnTab) {
                    children[i].forceActiveFocus(Qt.TabFocusReason);
                    return;
                }
            }
        }

        Keys.onPressed: (event) => {
            let index = -1;
            for (let i = 0; i < children.length; i++) {
                if (children[i].activeFocus)
                    index = i;
            }
            switch (event.key) {
            case Qt.Key_Left: move(index, -1); event.accepted = true; break;
            case Qt.Key_Right: move(index, 1); event.accepted = true; break;
            case Qt.Key_Up: event.accepted = true; break;
            case Qt.Key_Down:
                cardRow.forceActiveFocus(Qt.TabFocusReason);
                event.accepted = true;
                break;
            }
        }

        C.BarButton {
            text: qsTr("Steam Shortcut")
            visible: typeof Chiaki.createSteamShortcut === "function"
            onClicked: root.showSteamShortcutDialog(false)
        }

        C.BarButton {
            text: qsTr("Refresh remote consoles")
            visible: Chiaki.settings.psnAuthToken
            onClicked: Chiaki.refreshPsnToken()
        }

        C.BarButton {
            text: Chiaki.discoveryEnabled ? qsTr("Searching") : qsTr("Search off")
            picture: "qrc:/icons/discover-" + (Chiaki.discoveryEnabled ? "" : "off-") + "24px.svg"
            active: Chiaki.discoveryEnabled
            onClicked: Chiaki.discoveryEnabled = !Chiaki.discoveryEnabled
        }

        C.BarButton {
            id: settingsButton
            text: qsTr("Settings")
            picture: "qrc:/icons/settings-20px.svg"
            onClicked: root.showSettingsDialog()
        }

        C.BarButton {
            text: qsTr("Quit")
            onClicked: home.quit()
        }
    }

    // Consoles
    Item {
        id: cardRow
        readonly property real cardWidth: 270 * root.unit
        readonly property real gap: 26 * root.unit

        anchors {
            left: parent.left
            right: parent.right
            verticalCenter: parent.verticalCenter
            verticalCenterOffset: 8 * root.unit
        }
        height: 390 * root.unit
        focus: true

        Keys.onLeftPressed: home.moveCard(-1)
        Keys.onRightPressed: home.moveCard(1)
        Keys.onUpPressed: settingsButton.forceActiveFocus(Qt.TabFocusReason)
        Keys.onReturnPressed: home.activate()
        Keys.onEnterPressed: home.activate()

        Row {
            id: strip
            spacing: cardRow.gap
            anchors.verticalCenter: parent.verticalCenter
            // The picked card stays in the middle
            x: Math.round(cardRow.width / 2 - cardRow.cardWidth / 2 - home.current * (cardRow.cardWidth + cardRow.gap))
            Behavior on x { XAnimator { duration: 180; easing.type: Easing.OutCubic } }

            Repeater {
                model: home.cards.length + 1

                Item {
                    id: card
                    required property int index
                    readonly property bool isAdd: index >= home.cards.length
                    readonly property var host: isAdd ? null : home.cards[index]
                    readonly property var hostState: host ? home.stateOf(host) : null
                    readonly property bool picked: index === home.current

                    width: cardRow.cardWidth
                    height: 330 * root.unit
                    scale: picked ? 1.08 : 0.94
                    opacity: picked ? 1.0 : 0.6
                    Behavior on scale { ScaleAnimator { duration: 180; easing.type: Easing.OutCubic } }
                    Behavior on opacity { OpacityAnimator { duration: 180 } }

                    Rectangle {
                        anchors.fill: parent
                        radius: 22 * root.unit
                        color: card.picked ? root.theme.surfaceFocused : root.theme.surface
                        border.width: (card.picked && cardRow.activeFocus ? 3 : 1) * root.unit
                        border.color: card.picked && cardRow.activeFocus ? root.theme.accent : root.theme.outline
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            const wasPicked = card.picked;
                            home.cardChosen = true;
                            home.current = card.index;
                            cardRow.forceActiveFocus(Qt.MouseFocusReason);
                            if (wasPicked)
                                home.activate();
                        }
                    }

                    C.ConsoleArt {
                        visible: !card.isAdd
                        anchors {
                            horizontalCenter: parent.horizontalCenter
                            top: parent.top
                            topMargin: 26 * root.unit
                        }
                        width: 150 * root.unit
                        height: width
                        upright: card.host?.ps5 ?? true
                        light: card.hostState ? card.hostState.color : root.theme.off
                    }

                    Text {
                        visible: card.isAdd
                        anchors {
                            horizontalCenter: parent.horizontalCenter
                            top: parent.top
                            topMargin: 34 * root.unit
                        }
                        text: "+"
                        color: root.theme.textDim
                        font.pixelSize: 110 * root.unit
                        font.weight: Font.Light
                    }

                    Column {
                        anchors {
                            left: parent.left
                            right: parent.right
                            bottom: parent.bottom
                            margins: 20 * root.unit
                        }
                        spacing: 8 * root.unit

                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: card.isAdd ? qsTr("Add a console") : card.host.name
                            textFormat: Text.PlainText
                            color: root.theme.text
                            font.pixelSize: 22 * root.unit
                            font.weight: Font.DemiBold
                        }

                        Row {
                            anchors.horizontalCenter: parent.horizontalCenter
                            visible: !card.isAdd
                            spacing: 8 * root.unit

                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 10 * root.unit
                                height: width
                                radius: width / 2
                                color: card.hostState ? card.hostState.color : "transparent"
                            }

                            Text {
                                text: card.hostState ? card.hostState.text : ""
                                color: root.theme.text
                                font.pixelSize: 16 * root.unit
                            }
                        }

                        Text {
                            width: parent.width
                            height: 40 * root.unit
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                            text: card.isAdd ? qsTr("By its address on the network") : home.detailOf(card.host)
                            textFormat: Text.PlainText
                            color: root.theme.textDim
                            font.pixelSize: 15 * root.unit
                        }
                    }
                }
            }
        }
    }

    Text {
        anchors {
            horizontalCenter: parent.horizontalCenter
            top: cardRow.bottom
            topMargin: 6 * root.unit
        }
        visible: !home.cards.length
        text: Chiaki.discoveryEnabled ? qsTr("Looking for consoles on this network") : qsTr("The search for consoles on this network is off")
        color: root.theme.textDim
        font.pixelSize: 17 * root.unit
    }

    // What the buttons do now
    Row {
        anchors {
            left: parent.left
            bottom: parent.bottom
            leftMargin: 32 * root.unit
            bottomMargin: 22 * root.unit
        }
        spacing: 6 * root.unit

        C.PadHint {
            button: "cross"
            key: qsTr("Enter")
            text: {
                const host = home.currentHost;
                if (!host)
                    return qsTr("Add");
                if (!host.registered && !(host.duid && !host.discovered))
                    return qsTr("Register");
                return host.state === "standby" && host.discovered ? qsTr("Wake up and connect") : qsTr("Connect");
            }
            onClicked: home.activate()
        }

        C.PadHint {
            visible: home.canWake(home.currentHost) || false
            button: "pyramid"
            key: "W"
            text: qsTr("Wake up")
            onClicked: home.wake()
        }

        C.PadHint {
            visible: home.canDelete(home.currentHost) || home.canHide(home.currentHost) || false
            button: "box"
            key: qsTr("Del")
            text: home.canDelete(home.currentHost) ? qsTr("Delete") : qsTr("Hide")
            onClicked: home.remove()
        }

        C.PadHint {
            visible: home.currentHost ? home.currentHost.registered : false
            picture: "qrc:/icons/l1.svg"
            key: "P"
            text: qsTr("Console PIN")
            onClicked: home.setPin()
        }
    }

    Text {
        anchors {
            right: parent.right
            bottom: parent.bottom
            rightMargin: 40 * root.unit
            bottomMargin: 32 * root.unit
        }
        text: Qt.application.version
        color: root.theme.textDim
        font.pixelSize: 14 * root.unit
    }
}

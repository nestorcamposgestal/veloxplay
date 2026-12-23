import QtQuick
import QtQuick.Controls

import org.streetpea.chiaking

import "controls" as C

// Menu during a stream, at the left edge so that the picture stays visible while its settings
// change. It opens and closes at once: nothing here is animated, because each change of the
// interface is drawn over the video.
FocusScope {
    id: menu
    property bool active: false
    property var stats: ({})

    signal closeRequested()
    signal displaySettingsRequested()
    signal rendererSettingsRequested()
    signal disconnectRequested()

    readonly property var profileNames: [qsTr("Competitive"), qsTr("Balanced"), qsTr("Quality"), qsTr("Custom")]
    readonly property var presets: [
        { value: ChiakiWindow.VideoPreset.Default, name: qsTr("Default") },
        { value: ChiakiWindow.VideoPreset.HighQuality, name: qsTr("High quality") },
        { value: ChiakiWindow.VideoPreset.HighQualitySpatial, name: qsTr("HQ + spatial") },
        { value: ChiakiWindow.VideoPreset.HighQualityAdvancedSpatial, name: qsTr("HQ + adv. spatial") },
        { value: ChiakiWindow.VideoPreset.Custom, name: qsTr("Custom") }
    ]
    readonly property var videoModes: [
        { value: ChiakiWindow.VideoMode.Normal, name: qsTr("Fit") },
        { value: ChiakiWindow.VideoMode.Zoom, name: qsTr("Zoom") },
        { value: ChiakiWindow.VideoMode.Stretch, name: qsTr("Stretch") }
    ]

    function step(list, value, by) {
        let index = Math.max(0, list.findIndex((entry) => entry.value === value));
        return list[(index + by + list.length) % list.length].value;
    }

    function nameOf(list, value) {
        const entry = list.find((candidate) => candidate.value === value);
        return entry ? entry.name : "";
    }

    function focusFirst() {
        profileRow.forceActiveFocus(Qt.TabFocusReason);
        flick.contentY = 0;
    }

    function moveFocus(by) {
        const rows = [];
        let index = 0;
        for (let i = 0; i < list.children.length; i++) {
            const item = list.children[i];
            if (!item.menuRow || !item.visible)
                continue;
            if (item.activeFocus)
                index = rows.length;
            rows.push(item);
        }
        const target = rows[(index + by + rows.length) % rows.length];
        target.forceActiveFocus(Qt.TabFocusReason);
        if (target.y < flick.contentY)
            flick.contentY = target.y;
        else if (target.y + target.height > flick.contentY + flick.height)
            flick.contentY = target.y + target.height - flick.height;
    }

    function setPreset(preset) {
        Chiaki.window.videoPreset = preset;
        Chiaki.settings.videoPreset = preset;
    }

    function setZoom(value) {
        const zoom = Math.max(-1, Math.min(4, Math.round(value * 100) / 100));
        Chiaki.window.ZoomFactor = zoom;
        Chiaki.settings.sZoomFactor = zoom;
    }

    function setSharpness(value) {
        Chiaki.settings.sharpness = Math.max(-1, Math.min(100, Math.round(value)));
    }

    function milliseconds(value) {
        return value > 0 ? value.toFixed(1) : "–";
    }

    // All the numbers are read together once a second, instead of following the counters: these
    // can change with every frame, and each change draws the interface again over the video
    function refreshStats() {
        const s = Chiaki.window.liveStats();
        s.bitrate = Chiaki.session ? Chiaki.session.measuredBitrate : 0;
        s.loss = Chiaki.session && isFinite(Chiaki.session.averagePacketLoss) ? Chiaki.session.averagePacketLoss * 100 : 0;
        s.dropped = Chiaki.window.droppedFrames;
        stats = s;
    }

    onActiveChanged: if (active) refreshStats()

    Timer {
        interval: 1000
        repeat: true
        running: menu.active
        onTriggered: menu.refreshStats()
    }

    component StatTile: Rectangle {
        property alias name: nameText.text
        property alias unit: unitText.text
        property alias value: valueText.text
        property bool warn: false
        width: (menu.width - 56 * root.unit) / 3
        height: 58 * root.unit
        radius: 10 * root.unit
        color: root.theme.surface

        Text {
            id: nameText
            anchors {
                top: parent.top
                left: parent.left
                topMargin: 7 * root.unit
                leftMargin: 10 * root.unit
            }
            color: root.theme.textDim
            font.pixelSize: 12 * root.unit
        }

        Text {
            id: valueText
            anchors {
                bottom: parent.bottom
                left: parent.left
                bottomMargin: 6 * root.unit
                leftMargin: 10 * root.unit
            }
            color: parent.warn ? root.theme.warning : root.theme.text
            font.pixelSize: 21 * root.unit
            font.weight: Font.DemiBold
        }

        Text {
            id: unitText
            anchors {
                left: valueText.right
                leftMargin: 4 * root.unit
                baseline: valueText.baseline
            }
            color: root.theme.textDim
            font.pixelSize: 12 * root.unit
        }
    }

    Keys.onUpPressed: moveFocus(-1)
    Keys.onDownPressed: moveFocus(1)
    Keys.onMenuPressed: closeRequested()
    Keys.onEscapePressed: closeRequested()

    Rectangle {
        anchors.fill: parent
        color: "#f0101620"

        Rectangle {
            anchors {
                top: parent.top
                bottom: parent.bottom
                right: parent.right
            }
            width: 1
            color: root.theme.outline
        }
    }

    Column {
        id: top
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            margins: 20 * root.unit
        }
        spacing: 12 * root.unit

        Text {
            width: parent.width
            elide: Text.ElideRight
            text: {
                if (!Chiaki.session)
                    return "";
                const host = Chiaki.settings.streamerMode ? qsTr("console") : Chiaki.session.host;
                return Chiaki.session.connected ? qsTr("Connected to %1").arg(host) : qsTr("Connecting to %1").arg(host);
            }
            textFormat: Text.PlainText
            color: root.theme.text
            font.pixelSize: 19 * root.unit
            font.weight: Font.DemiBold
        }

        Grid {
            width: parent.width
            columns: 3
            columnSpacing: 8 * root.unit
            rowSpacing: 8 * root.unit

            StatTile {
                name: qsTr("Latency here")
                unit: "ms"
                value: menu.milliseconds(menu.stats.latency)
            }

            StatTile {
                name: qsTr("Network")
                unit: "ms"
                value: menu.milliseconds(menu.stats.network)
            }

            StatTile {
                name: qsTr("Graphics")
                unit: "ms"
                value: menu.milliseconds(menu.stats.gpu)
            }

            StatTile {
                name: qsTr("Bitrate")
                unit: "Mbps"
                value: (menu.stats.bitrate ?? 0).toFixed(1)
            }

            StatTile {
                name: qsTr("Packet loss")
                unit: "%"
                value: (menu.stats.loss ?? 0).toFixed(1)
                warn: menu.stats.loss > 1
            }

            StatTile {
                name: qsTr("Dropped frames")
                value: menu.stats.dropped ?? 0
                warn: menu.stats.dropped > 0
            }
        }

        Text {
            width: parent.width
            elide: Text.ElideRight
            text: {
                const s = menu.stats;
                if (!s.sourceHeight)
                    return " ";
                const size = qsTr("Picture %1p shown at %2p").arg(s.sourceHeight).arg(s.outputHeight);
                return s.upscaler && s.upscaler !== "none" ? size + " · " + s.upscaler : size;
            }
            color: root.theme.textDim
            font.pixelSize: 13 * root.unit
        }
    }

    Flickable {
        id: flick
        anchors {
            top: top.bottom
            left: parent.left
            right: parent.right
            bottom: hints.top
            topMargin: 10 * root.unit
            leftMargin: 8 * root.unit
            rightMargin: 8 * root.unit
        }
        clip: true
        contentWidth: width
        contentHeight: list.height
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: list
            width: flick.width

            C.MenuRow {
                id: profileRow
                focus: true
                label: qsTr("Profile")
                valueText: menu.profileNames[Chiaki.settings.streamProfile]
                onDecreased: Chiaki.settings.streamProfile = (Chiaki.settings.streamProfile + 3) % 4
                onIncreased: Chiaki.settings.streamProfile = (Chiaki.settings.streamProfile + 1) % 4
            }

            C.MenuRow {
                visible: Chiaki.settings.streamProfile === 3
                label: qsTr("Picture preset")
                valueText: menu.nameOf(menu.presets, Chiaki.window.videoPreset)
                onDecreased: menu.setPreset(menu.step(menu.presets, Chiaki.window.videoPreset, -1))
                onIncreased: menu.setPreset(menu.step(menu.presets, Chiaki.window.videoPreset, 1))
            }

            C.MenuRow {
                label: qsTr("Sharpness")
                valueText: Chiaki.settings.sharpness < 0 ? qsTr("Automatic") : Chiaki.settings.sharpness + " %"
                fraction: Math.max(0, Chiaki.settings.sharpness) / 100
                onDecreased: menu.setSharpness(Chiaki.settings.sharpness <= 0 ? -1 : Chiaki.settings.sharpness - 5)
                onIncreased: menu.setSharpness(Chiaki.settings.sharpness < 0 ? 0 : Chiaki.settings.sharpness + 5)
                onActivated: menu.setSharpness(-1)
                onFractionPicked: (picked) => menu.setSharpness(Math.round(picked * 20) * 5)
            }

            C.MenuRow {
                label: qsTr("Volume")
                valueText: Math.round(Chiaki.settings.audioVolume / 1.28) + " %"
                fraction: Chiaki.settings.audioVolume / 128
                onDecreased: Chiaki.settings.audioVolume = Math.max(0, Chiaki.settings.audioVolume - 4)
                onIncreased: Chiaki.settings.audioVolume = Math.min(128, Chiaki.settings.audioVolume + 4)
                onFractionPicked: (picked) => Chiaki.settings.audioVolume = Math.round(picked * 128)
            }

            C.MenuRow {
                visible: Chiaki.session ? Chiaki.session.connected : false
                label: qsTr("Microphone")
                valueText: Chiaki.session && !Chiaki.session.muted ? qsTr("On") : qsTr("Off")
                onDecreased: Chiaki.session.muted = !Chiaki.session.muted
                onIncreased: Chiaki.session.muted = !Chiaki.session.muted
            }

            C.MenuRow {
                label: qsTr("Picture size")
                valueText: menu.nameOf(menu.videoModes, Chiaki.window.videoMode)
                onDecreased: Chiaki.window.videoMode = menu.step(menu.videoModes, Chiaki.window.videoMode, -1)
                onIncreased: Chiaki.window.videoMode = menu.step(menu.videoModes, Chiaki.window.videoMode, 1)
            }

            C.MenuRow {
                visible: Chiaki.window.videoMode === ChiakiWindow.VideoMode.Zoom
                label: qsTr("Zoom")
                valueText: {
                    const zoom = Chiaki.window.ZoomFactor;
                    return zoom <= -1 ? qsTr("No black bars") : (zoom >= 0 ? zoom + 1 : zoom).toFixed(2) + " x";
                }
                fraction: (Chiaki.window.ZoomFactor + 1) / 5
                onDecreased: menu.setZoom(Chiaki.window.ZoomFactor - 0.05)
                onIncreased: menu.setZoom(Chiaki.window.ZoomFactor + 0.05)
                onFractionPicked: (picked) => menu.setZoom(picked * 5 - 1)
            }

            C.MenuRow {
                label: qsTr("Statistics on screen")
                valueText: Chiaki.settings.showStreamStats ? qsTr("On") : qsTr("Off")
                onDecreased: Chiaki.settings.showStreamStats = !Chiaki.settings.showStreamStats
                onIncreased: Chiaki.settings.showStreamStats = !Chiaki.settings.showStreamStats
            }

            C.MenuRow {
                label: qsTr("Display settings")
                adjustable: false
                onActivated: menu.displaySettingsRequested()
            }

            C.MenuRow {
                visible: Chiaki.settings.streamProfile === 3 && Chiaki.window.videoPreset === ChiakiWindow.VideoPreset.Custom
                label: qsTr("Renderer settings")
                adjustable: false
                onActivated: menu.rendererSettingsRequested()
            }

            C.MenuRow {
                label: qsTr("Disconnect")
                adjustable: false
                danger: true
                onActivated: menu.disconnectRequested()
            }
        }
    }

    Row {
        id: hints
        anchors {
            left: parent.left
            bottom: parent.bottom
            leftMargin: 10 * root.unit
            bottomMargin: 12 * root.unit
        }

        C.PadHint {
            button: "moon"
            key: "Esc"
            text: qsTr("Back to the game")
            onClicked: menu.closeRequested()
        }
    }
}

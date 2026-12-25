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
    // Empty for the first page, or one of the lists of PictureOptions.qml
    property string page: ""
    readonly property var stats: live.stats
    readonly property C.MenuList currentList: page ? optionList : mainList

    signal closeRequested()
    signal disconnectRequested()

    readonly property var profileNames: [qsTr("Competitive"), qsTr("Balanced"), qsTr("Quality"), qsTr("Custom")]
    readonly property var hdrModes: [qsTr("Automatic"), qsTr("On"), qsTr("Off")]
    readonly property var pageNames: ({
        display: qsTr("Display settings"),
        renderer: qsTr("Renderer settings"),
        colorMapping: qsTr("Color mapping")
    })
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
        page = "";
        mainList.focusFirst();
    }

    function openPage(name) {
        page = name;
        optionList.focusFirst();
    }

    function back() {
        switch (page) {
        case "":
            closeRequested();
            break;
        case "colorMapping":
            openPage("renderer");
            break;
        default: {
            const row = page === "renderer" ? rendererRow : displayRow;
            page = "";
            (row.visible ? row : displayRow).forceActiveFocus(Qt.TabFocusReason);
        }
        }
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

    // What to tell about the graphics card; empty if it keeps up
    function graphicsNotice() {
        const profile = Chiaki.settings.streamProfile;
        // Quality is about to use a lighter picture by itself, until there is none
        if (stats.gpuTooMuch && !(profile === 2 && stats.qualityLowered < 2)) {
            return qsTr("Too heavy for your graphics card: each frame takes it %1 ms of the %2 there are, and some are skipped.")
                    .arg(stats.gpu.toFixed(1)).arg(stats.frame.toFixed(1)) + " "
                + (profile === 3 ? qsTr("Choose a lighter picture preset, or the Balanced profile.")
                 : profile === 1 ? qsTr("Choose the Competitive profile.")
                                 : qsTr("Make the window smaller, or close other apps that use it."));
        }
        if (stats.qualityLowered)
            return qsTr("Your graphics card can't keep up with all of Quality, so the picture is the one of %1. To try again, choose the profile again.")
                .arg(profileNames[stats.qualityLowered === 1 ? 1 : 0]);
        return "";
    }

    function hdrHelp() {
        const mode = Chiaki.settings.hdrMode;
        if (mode === 2)
            return stats.sourceHdr ? qsTr("Shown without HDR now. The console stops sending it the next time you connect.")
                                   : qsTr("The console doesn't send HDR.");
        if (mode === 1 && !stats.sourceHdr)
            return qsTr("The console sends HDR the next time you connect.");
        if (stats.sourceHdr)
            return stats.outputHdr ? qsTr("The console sends HDR and the display shows it.")
                                   : qsTr("The console sends HDR, but the display has it off, so it is converted.");
        return Chiaki.settings.streamProfile === 3 ? qsTr("As in the codec of the settings.")
             : Chiaki.settings.streamProfile === 0 ? qsTr("This profile doesn't use HDR.")
                                                   : qsTr("This profile uses HDR if it is on in the display. It changes when you connect.");
    }

    LiveStats {
        id: live
        active: menu.active
    }

    PictureOptions {
        id: pictureOptions
        onColorMappingRequested: menu.openPage("colorMapping")
    }

    component StatTile: Rectangle {
        property alias name: nameText.text
        property alias unit: unitText.text
        property alias value: valueText.text
        property bool warn: false
        width: (menu.width - 56 * root.unit) / 3
        height: 52 * root.unit
        radius: 10 * root.unit
        color: root.theme.surface

        Text {
            id: nameText
            anchors {
                top: parent.top
                left: parent.left
                topMargin: 6 * root.unit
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
                bottomMargin: 4 * root.unit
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

    Keys.onMenuPressed: closeRequested()
    Keys.onEscapePressed: back()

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
            topMargin: 16 * root.unit
        }
        spacing: 10 * root.unit

        Text {
            width: parent.width
            elide: Text.ElideRight
            text: {
                if (menu.page)
                    return menu.pageNames[menu.page];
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
            visible: !menu.page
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
                name: qsTr("Network at start")
                unit: "ms"
                value: menu.milliseconds(menu.stats.network)
            }

            StatTile {
                name: qsTr("Graphics")
                unit: "ms"
                value: menu.milliseconds(menu.stats.gpu)
                warn: menu.stats.gpuTooMuch ?? false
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
                name: qsTr("Skipped frames")
                value: menu.stats.dropped ?? 0
                warn: menu.stats.dropped > 0
            }
        }

        Text {
            visible: !menu.page
            width: parent.width
            elide: Text.ElideRight
            text: {
                const s = menu.stats;
                if (!s.sourceHeight || !Chiaki.session || !Chiaki.session.connected)
                    return " ";
                const parts = [qsTr("Picture %1p shown at %2p").arg(s.sourceHeight).arg(s.outputHeight)];
                if (s.fps > 0)
                    parts.push(Math.round(s.fps) + " fps");
                if (s.sourceHdr)
                    parts.push(s.outputHdr ? "HDR" : qsTr("HDR converted"));
                if (s.upscaler && s.upscaler !== "none")
                    parts.push(s.upscaler);
                return parts.join(" · ");
            }
            color: root.theme.textDim
            font.pixelSize: 13 * root.unit
        }
    }

    Item {
        id: lists
        anchors {
            top: top.bottom
            left: parent.left
            right: parent.right
            bottom: noticeText.top
            topMargin: 8 * root.unit
            bottomMargin: helpText.text || noticeText.text ? 8 * root.unit : 0
            leftMargin: 8 * root.unit
            rightMargin: 8 * root.unit
        }

        C.MenuList {
            id: optionList
            anchors.fill: parent
            visible: menu.page
            focus: menu.page

            C.OptionRows {
                options: menu.page ? pictureOptions[menu.page] : []
            }
        }

        C.MenuList {
            id: mainList
            anchors.fill: parent
            visible: !menu.page
            focus: !menu.page

            C.MenuRow {
                label: qsTr("Profile")
                valueText: menu.profileNames[Chiaki.settings.streamProfile]
                onDecreased: Chiaki.settings.streamProfile = (Chiaki.settings.streamProfile + 3) % 4
                onIncreased: Chiaki.settings.streamProfile = (Chiaki.settings.streamProfile + 1) % 4
            }

            C.MenuRow {
                visible: Chiaki.window.runtimeRendererBackend !== 1
                label: "HDR"
                valueText: menu.hdrModes[Chiaki.settings.hdrMode]
                help: menu.hdrHelp()
                onDecreased: Chiaki.settings.hdrMode = (Chiaki.settings.hdrMode + 2) % 3
                onIncreased: Chiaki.settings.hdrMode = (Chiaki.settings.hdrMode + 1) % 3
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
                id: displayRow
                label: qsTr("Display settings")
                adjustable: false
                onActivated: menu.openPage("display")
            }

            C.MenuRow {
                id: rendererRow
                visible: Chiaki.settings.streamProfile === 3 && Chiaki.window.videoPreset === ChiakiWindow.VideoPreset.Custom
                label: qsTr("Renderer settings")
                adjustable: false
                onActivated: menu.openPage("renderer")
            }

            C.MenuRow {
                label: qsTr("Disconnect")
                adjustable: false
                danger: true
                onActivated: menu.disconnectRequested()
            }
        }
    }

    // At the bottom, so that the rows don't move under the mouse when it appears
    Text {
        id: noticeText
        anchors {
            left: parent.left
            right: parent.right
            bottom: helpText.top
            leftMargin: 24 * root.unit
            rightMargin: 20 * root.unit
            bottomMargin: text && helpText.text ? 8 * root.unit : 0
        }
        height: text ? implicitHeight : 0
        wrapMode: Text.Wrap
        text: menu.graphicsNotice()
        color: menu.stats.gpuTooMuch ? root.theme.warning : root.theme.text
        font.pixelSize: 14 * root.unit
    }

    // What the current row does; it takes its place from the list only when there is something to say
    Text {
        id: helpText
        anchors {
            left: parent.left
            right: parent.right
            bottom: hints.top
            leftMargin: 24 * root.unit
            rightMargin: 20 * root.unit
            bottomMargin: 6 * root.unit
        }
        height: text ? implicitHeight : 0
        wrapMode: Text.Wrap
        text: menu.currentList.current ? menu.currentList.current.help : ""
        color: root.theme.textDim
        font.pixelSize: 14 * root.unit
    }

    Row {
        id: hints
        anchors {
            left: parent.left
            bottom: parent.bottom
            leftMargin: 10 * root.unit
            bottomMargin: 8 * root.unit
        }

        C.PadHint {
            button: "moon"
            key: "Esc"
            text: menu.page ? qsTr("Back") : qsTr("Back to the game")
            onClicked: menu.back()
        }
    }
}

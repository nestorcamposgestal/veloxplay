import QtQuick

// The numbers of the stream in one line at the top right of the picture, small because the game is
// what matters. What is going wrong is only there while it does. Nothing in it is animated.
Rectangle {
    id: line
    property bool active: false

    visible: active && live.ready
    width: metrics.width + 24 * root.unit
    height: 26 * root.unit
    radius: height / 2
    color: "#90000000"

    component Metric: Row {
        id: metric
        property string value
        property string unit
        property string name
        // Keeps its width, so that the line doesn't move with each digit
        property string widest: value
        property bool warn: false
        spacing: 3 * root.unit

        Text {
            visible: metric.name
            anchors.baseline: number.baseline
            text: metric.name
            color: "#c8d0d8"
            font.pixelSize: 12 * root.unit
        }

        TextMetrics {
            id: room
            text: metric.widest
            font: number.font
        }

        Text {
            id: number
            width: Math.max(implicitWidth, Math.ceil(room.advanceWidth))
            horizontalAlignment: Text.AlignRight
            text: metric.value
            color: metric.warn ? root.theme.warning : root.theme.text
            font.pixelSize: 14 * root.unit
            font.weight: Font.DemiBold
        }

        Text {
            anchors.baseline: number.baseline
            text: metric.unit
            color: metric.warn ? root.theme.warning : "#c8d0d8"
            font.pixelSize: 12 * root.unit
        }
    }

    LiveStats {
        id: live
        active: line.active
    }

    Row {
        id: metrics
        anchors.centerIn: parent
        spacing: 14 * root.unit

        Metric {
            visible: live.stats.loss >= 0.1
            value: (live.stats.loss ?? 0).toFixed(1)
            unit: qsTr("% lost")
            warn: true
        }

        Metric {
            visible: live.stats.dropped > 0
            value: live.stats.dropped ?? 0
            unit: qsTr("skipped")
            warn: true
        }

        Metric {
            value: live.stats.fps > 0 ? Math.round(live.stats.fps) : "–"
            unit: "fps"
            widest: "000"
        }

        Metric {
            // From the packet of the network to the display: what this computer adds
            name: qsTr("PC")
            value: live.stats.latency > 0 ? live.stats.latency.toFixed(1) : "–"
            unit: "ms"
            widest: "00.0"
        }

        Metric {
            value: (live.stats.bitrate ?? 0).toFixed(1)
            unit: "Mbps"
            widest: "00.0"
        }
    }
}

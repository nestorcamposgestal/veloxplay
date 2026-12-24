import QtQuick

import org.streetpea.chiaking

// The numbers of the stream, for its menu and for the line over the picture. They are read
// together once a second, instead of following the counters: these can change with every frame,
// and each change draws the interface again over the video.
Item {
    id: live
    property bool active: false
    property var stats: ({})
    readonly property bool ready: stats.fps !== undefined

    function refresh() {
        stats = Chiaki.window.liveStats();
    }

    onActiveChanged: {
        // The averages are since the last time, which can be long ago
        Chiaki.window.liveStats();
        timer.interval = 500;
        stats = {};
    }

    Timer {
        id: timer
        repeat: true
        running: live.active
        onTriggered: {
            live.refresh();
            interval = 1000;
        }
    }
}

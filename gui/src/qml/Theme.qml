import QtQuick

// Colours of the interface. Use them through root.theme.
QtObject {
    readonly property color background: "#0b0f15"
    readonly property color backgroundTop: "#18202c"
    readonly property color surface: "#18212c"
    readonly property color surfaceFocused: "#26324a"
    readonly property color outline: "#2c3948"
    readonly property color text: "#f2f5f8"
    readonly property color textDim: "#9aa8b6"
    readonly property color accent: "#6e56f8"
    // State of a console
    readonly property color on: "#3ddc97"
    readonly property color standby: "#ffb547"
    readonly property color off: "#5c6b7a"
    readonly property color warning: "#ff8a7a"
}

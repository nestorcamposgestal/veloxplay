import QtQuick

import org.streetpea.chiaking

import "controls" as C

// The pages of PictureOptions.qml, opened from the settings. During a stream they are pages of its menu.
DialogView {
    id: dialog
    // display, renderer or colorMapping
    property string page: "display"
    property PictureOptions options: PictureOptions {
        onColorMappingRequested: root.showOptionsDialog("colorMapping")
    }

    title: {
        switch (page) {
        case "renderer": return qsTr("Renderer settings");
        case "colorMapping": return qsTr("Color mapping");
        default: return qsTr("Display settings");
        }
    }
    header: ""
    buttonVisible: false

    Item {
        C.MenuList {
            id: list
            anchors {
                top: parent.top
                bottom: footer.top
                horizontalCenter: parent.horizontalCenter
                topMargin: 14 * root.unit
                bottomMargin: 10 * root.unit
            }
            width: Math.min(parent.width - 40 * root.unit, 720 * root.unit)
            focus: true

            C.OptionRows {
                options: dialog.options[dialog.page]
            }

            C.OptionRows {
                options: dialog.page !== "renderer" ? [] : [
                    { title: qsTr("File") },
                    { name: qsTr("Save these settings to a file"), run: () => Chiaki.settings.exportPlaceboSettings() },
                    { name: qsTr("Load them from a file"), run: () => Chiaki.settings.importPlaceboSettings() },
                    { name: qsTr("What each one does (web page)"), run: () => Chiaki.openPlaceboOptionsLink() }
                ]
            }
        }

        Text {
            id: footer
            anchors {
                left: list.left
                right: list.right
                bottom: parent.bottom
                leftMargin: 16 * root.unit
                bottomMargin: 12 * root.unit
            }
            height: 42 * root.unit
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
            text: list.current ? list.current.help : ""
            color: root.theme.textDim
            font.pixelSize: 15 * root.unit
        }
    }
}

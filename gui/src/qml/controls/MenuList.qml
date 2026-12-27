import QtQuick

// A list of MenuRow with its own scrolling. Up and down go from one row to another, and the buttons
// at the back of the gamepad (Page Up and Page Down) from one heading to another.
FocusScope {
    id: menuList
    default property alias rows: list.data
    readonly property alias contentHeight: list.height
    // The row with the keyboard, or null
    readonly property Item current: {
        const item = Window.activeFocusItem;
        return activeFocus && item && item.menuRow === true ? item : null;
    }

    // In the order they are seen, which is the one of the list. Their positions can't tell it: they
    // are not known until the first time that the list is drawn.
    function visibleRows(headings) {
        const found = [];
        for (let i = 0; i < list.children.length; i++) {
            const item = list.children[i];
            if (item.visible && (item.menuRow === true || (headings && item.heading === true)))
                found.push(item);
        }
        return found;
    }

    function show(item, above) {
        const top = Math.max(0, item.y - above);
        if (top < flick.contentY)
            flick.contentY = top;
        else if (item.y + item.height > flick.contentY + flick.height)
            flick.contentY = item.y + item.height - flick.height;
    }

    function focusFirst() {
        const found = visibleRows(false);
        if (found.length)
            found[0].forceActiveFocus(Qt.TabFocusReason);
        flick.contentY = 0;
    }

    function moveFocus(by) {
        const found = visibleRows(false);
        if (!found.length)
            return;
        const index = Math.max(0, found.indexOf(current));
        const target = found[(index + by + found.length) % found.length];
        target.forceActiveFocus(Qt.TabFocusReason);
        // The heading above the first one has to be seen too
        show(target, target === found[0] ? target.y : 0);
    }

    function moveSection(by) {
        const found = visibleRows(true);
        const starts = found.filter((item, i) => item.menuRow === true && (i === 0 || found[i - 1].heading === true));
        if (!starts.length)
            return;
        const y = current ? current.y : 0;
        const target = by > 0 ? starts.find((item) => item.y > y) : starts.filter((item) => item.y < y).pop();
        if (!target)
            return;
        target.forceActiveFocus(Qt.TabFocusReason);
        flick.contentY = Math.max(0, Math.min(list.height - flick.height, target.y - 40 * root.unit));
    }

    Keys.onUpPressed: moveFocus(-1)
    Keys.onDownPressed: moveFocus(1)
    Keys.onPressed: (event) => {
        if (event.key !== Qt.Key_PageUp && event.key !== Qt.Key_PageDown)
            return;
        moveSection(event.key === Qt.Key_PageUp ? -1 : 1);
        event.accepted = true;
    }

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: list.height
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: list
            width: flick.width
        }
    }

    // Tells that there is more to see
    Rectangle {
        visible: flick.contentHeight > flick.height + 1
        x: parent.width - width
        y: flick.visibleArea.yPosition * flick.height
        width: 3 * root.unit
        height: flick.visibleArea.heightRatio * flick.height
        radius: width / 2
        color: root.theme.outline
    }
}

import QtQuick

import org.streetpea.chiaking

// One MenuRow, or heading, for each option of a list of PictureOptions.qml. Put it in a MenuList.
Repeater {
    id: rows
    property var options: []

    model: options.length

    delegate: MenuRow {
        id: row
        required property int index
        readonly property var option: rows.options[index]
        readonly property var value: option.key ? Chiaki.settings[option.key] : undefined
        readonly property int digits: option.step ? (String(option.step).split(".")[1] ?? "").length : 0
        property real lastChange: 0
        property int streak: 0

        // Position in option.steps; between two of them if the value is not in the list
        function stepIndex() {
            const steps = option.steps;
            const exact = steps.findIndex((step) => step.value === value);
            return exact >= 0 ? exact : steps.filter((step) => step.value < value).length - 0.5;
        }

        function format(value) {
            if (option.toggle)
                return value ? qsTr("On") : qsTr("Off");
            if (option.names)
                return option.names[value] ?? "";
            if (option.steps) {
                const step = option.steps.find((candidate) => candidate.value === value);
                return step && step.name ? step.name : value + " " + (option.unit ?? "");
            }
            return value.toFixed(digits);
        }

        // A button that is held goes faster and faster, as some options have thousands of values
        function speed() {
            const now = Date.now();
            streak = now - lastChange < 200 ? streak + 1 : 0;
            lastChange = now;
            const steps = (option.to - option.from) / option.step;
            return streak < 8 ? 1 : Math.max(1, Math.round(steps / (streak < 24 ? 200 : 50)));
        }

        function change(by) {
            let next = value;
            if (option.toggle) {
                next = !value;
            } else if (option.names) {
                next = (value + by + option.names.length) % option.names.length;
            } else if (option.steps) {
                const index = by > 0 ? Math.floor(stepIndex() + 1) : Math.ceil(stepIndex() - 1);
                next = option.steps[Math.max(0, Math.min(option.steps.length - 1, index))].value;
            } else {
                next = value + by * speed() * option.step;
            }
            set(next);
        }

        function set(next) {
            if (option.step)
                next = Number(Math.max(option.from, Math.min(option.to, next)).toFixed(digits));
            if (next !== value)
                Chiaki.settings[option.key] = next;
        }

        visible: !option.shown || option.shown()
        heading: option.title !== undefined
        label: option.title ?? option.name
        adjustable: option.key !== undefined
        valueText: adjustable ? format(value) : ""
        fraction: {
            if (option.steps)
                return stepIndex() / (option.steps.length - 1);
            return option.step ? (value - option.from) / (option.to - option.from) : -1;
        }
        help: {
            const normal = adjustable ? qsTr("Default: %1").arg(format(option.initial)) : "";
            return option.help ? option.help + (normal ? "\n" + normal : "") : normal;
        }

        onDecreased: change(-1)
        onIncreased: change(1)
        onActivated: {
            if (adjustable)
                set(option.initial);
            else
                option.run();
        }
        onFractionPicked: (picked) => {
            if (option.steps)
                set(option.steps[Math.round(picked * (option.steps.length - 1))].value);
            else
                set(option.from + Math.round(picked * (option.to - option.from) / option.step) * option.step);
        }
    }
}

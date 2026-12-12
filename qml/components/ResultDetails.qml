pragma ComponentBehavior: Bound
import QtQuick
import Hunch

// Launch details and per-ranker score breakdown shown when a result is expanded
Column {
    id: details
    property string execPath
    property string args
    property string icon
    property bool terminal: false
    property var breakdown: []
    // Fused score, which the ranker contributions below add up to
    property real score: 0
    // Extra launch flags the user added, saved by the engine
    property string flags
    // The app's own arguments as [{ arg, removed }]; clicking one leaves it out of the launch command or puts it back
    property var defaultArgs: []
    readonly property bool editingFlags: flagsInput.activeFocus

    // The edited flags, sent on Enter or when the field loses focus
    signal flagsEdited(string flags)
    signal argToggled(string arg, bool removed)
    // Keyboard focus should go back to the search bar
    signal refocusRequested()

    function commitFlags() {
        if (flagsInput.text.trim() !== details.flags) details.flagsEdited(flagsInput.text)
    }

    onFlagsChanged: if (!flagsInput.activeFocus) flagsInput.text = details.flags

    spacing: 4

    Divider {}

    Item { width: 1; height: 2 }

    Repeater {
        model: [
            { label: "Launch", value: details.execPath + (details.args.length > 0 ? " " + details.args : "") },
            { label: "Mode", value: details.terminal ? "Terminal" : "Direct" },
            { label: "Icon", value: details.icon.length > 0 ? details.icon : "—" }
        ]

        delegate: Row {
            id: infoRow
            required property var modelData
            width: details.width
            spacing: 8

            Text {
                width: 56
                text: infoRow.modelData.label
                color: Theme.textDim
                font.pixelSize: 12
            }

            Text {
                width: parent.width - 64
                text: infoRow.modelData.value
                color: Theme.textSecondary
                font.pixelSize: 12
                font.family: "monospace"
                elide: Text.ElideMiddle
            }
        }
    }

    // The app's own arguments, each toggled off or on by a click
    Row {
        width: details.width
        spacing: 8
        visible: details.defaultArgs.length > 0

        Text {
            width: 56
            text: "Args"
            color: Theme.textDim
            font.pixelSize: 12
            topPadding: 3
        }

        Flow {
            width: parent.width - 64
            spacing: 6

            Repeater {
                model: details.defaultArgs

                delegate: Rectangle {
                    id: chip
                    required property var modelData
                    readonly property bool removed: chip.modelData.removed

                    width: argText.implicitWidth + 12
                    height: argText.implicitHeight + 6
                    radius: 6
                    color: chipArea.containsMouse ? Theme.hover : "transparent"
                    border.width: 1
                    border.color: chip.removed ? Theme.border : Theme.borderHover

                    Text {
                        id: argText
                        anchors.centerIn: parent
                        text: chip.modelData.arg.length > 0 ? chip.modelData.arg : '""'
                        color: chip.removed ? Theme.textDim : Theme.textSecondary
                        font.pixelSize: 12
                        font.family: "monospace"
                        font.strikeout: chip.removed
                    }

                    MouseArea {
                        id: chipArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: details.argToggled(chip.modelData.arg, !chip.removed)
                    }
                }
            }
        }
    }

    // Editable extra flags, appended to the launch command and kept across restarts
    Row {
        width: details.width
        spacing: 8

        Text {
            width: 56
            anchors.verticalCenter: parent.verticalCenter
            text: "Flags"
            color: Theme.textDim
            font.pixelSize: 12
        }

        Rectangle {
            width: parent.width - 64
            height: flagsInput.implicitHeight + 8
            radius: 6
            color: flagsInput.activeFocus ? Theme.background : "transparent"
            border.width: 1
            border.color: flagsInput.activeFocus ? Theme.accent : Theme.border

            TextInput {
                id: flagsInput
                anchors.fill: parent
                anchors.leftMargin: 6
                anchors.rightMargin: 6
                verticalAlignment: TextInput.AlignVCenter
                text: details.flags
                color: Theme.textSecondary
                selectionColor: Theme.accent
                font.pixelSize: 12
                font.family: "monospace"
                clip: true
                selectByMouse: true

                Text {
                    anchors.fill: parent
                    verticalAlignment: Text.AlignVCenter
                    visible: flagsInput.text.length === 0 && !flagsInput.activeFocus
                    text: "Click to add flags, e.g. --incognito"
                    color: Theme.textDim
                    font: flagsInput.font
                }

                onActiveFocusChanged: if (!activeFocus) details.commitFlags()
                Keys.onReturnPressed: details.refocusRequested() // Losing focus commits
                Keys.onEnterPressed: details.refocusRequested()
                Keys.onEscapePressed: {
                    flagsInput.text = details.flags
                    details.refocusRequested()
                }
            }
        }
    }

    Item { width: 1; height: 4 }

    Text {
        text: "Ranker breakdown, score " + (details.score * 100).toFixed(1) + "%"
        color: Theme.textDim
        font.pixelSize: 12
    }

    Repeater {
        model: details.breakdown

        delegate: Row {
            id: rankerRow
            required property var modelData
            readonly property real contribution: Math.max(0, Math.min(1, rankerRow.modelData.contribution))

            width: details.width
            spacing: 8
            opacity: rankerRow.modelData.enabled && rankerRow.modelData.matched ? 1 : 0.5

            Text {
                width: 150
                text: rankerRow.modelData.ranker
                color: Theme.textSecondary
                font.pixelSize: 12
            }

            Text {
                width: 70
                text: "w " + Number(rankerRow.modelData.weight).toFixed(2)
                color: Theme.textMuted
                font.pixelSize: 12
                font.family: "monospace"
            }

            Text {
                width: 110
                text: !rankerRow.modelData.enabled ? "disabled"
                      : !rankerRow.modelData.matched ? "no match"
                      : "raw " + Math.round(rankerRow.modelData.score * 100) + "%"
                color: Theme.textMuted
                font.pixelSize: 12
                font.family: "monospace"
            }

            // Bar showing this ranker's share of the fused score
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 120
                height: 6
                radius: 3
                color: Theme.border

                Rectangle {
                    width: parent.width * rankerRow.contribution
                    height: parent.height
                    radius: 3
                    color: Theme.accentLight
                }
            }

            Text {
                text: rankerRow.modelData.matched ? "+" + Math.round(rankerRow.modelData.contribution * 100) + "%" : ""
                color: Theme.textSecondary
                font.pixelSize: 12
                font.family: "monospace"
            }
        }
    }
}

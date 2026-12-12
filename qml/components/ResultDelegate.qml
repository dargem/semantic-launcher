import QtQuick
import Hunch

// One search result row. Hovering the info sign expands it to show ResultDetails; it stays
// expanded until the cursor leaves the row, so the details can be read and the list scrolled
// to them without the info sign sliding out from under the cursor.
Rectangle {
    id: row

    // Model roles
    required property int index
    required property string name
    required property string icon
    required property string execPath
    required property real score
    required property string description
    required property bool isTerminal
    required property string args
    required property var breakdown
    required property bool isCalculator
    required property string flags
    required property var defaultArgs

    property bool current: false
    property bool expanded: false
    signal activated()
    // Keyboard focus should go back to the search bar (after editing flags)
    signal refocusRequested()

    // Collapsing while the flags field has focus saves them and hands the keyboard back to the search bar
    onExpandedChanged: if (!expanded && details.editingFlags) refocusRequested()

    readonly property real targetHeight: header.height + (expanded ? details.implicitHeight + 12 : 0)
    property real animatedHeight: targetHeight
    Behavior on animatedHeight {
        NumberAnimation { duration: Theme.fastDuration; easing.type: Easing.OutCubic }
    }

    // Rounded so rows below never land on fractional pixels while this one animates
    height: Math.round(animatedHeight)
    clip: true
    radius: 14
    border.width: 1
    border.color: current ? Theme.accent : (hoverArea.containsMouse ? Theme.borderHover : Theme.border)
    color: current ? Theme.selected : (hoverArea.containsMouse ? Theme.hover : "transparent")

    MouseArea {
        id: hoverArea
        anchors.fill: parent
        hoverEnabled: true
        onClicked: row.activated()
    }

    // Passive, so it sees the cursor over child MouseAreas (the info sign) too
    HoverHandler {
        id: rowHover
        onHoveredChanged: if (!hovered) row.expanded = false
    }

    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 64

        AppIcon {
            id: appIcon
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            icon: row.icon
            terminal: row.isTerminal
            calculator: row.isCalculator
        }

        Column {
            anchors.left: appIcon.right
            anchors.leftMargin: 12
            anchors.right: badges.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4

            Text {
                width: parent.width
                text: row.name
                color: Theme.textPrimary
                font.pixelSize: 18
                font.weight: Font.Medium
                elide: Text.ElideRight
            }

            Text {
                width: parent.width
                text: row.description.length > 0 ? row.description : "No description available"
                color: Theme.textMuted
                font.pixelSize: 12
                elide: Text.ElideRight
            }
        }

        Row {
            id: badges
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            // A calculation has no ranking to show
            ScoreMeter {
                score: row.score
                visible: !row.isCalculator
            }

            // Info sign: hover to expand the row with launch + ranking details
            Rectangle {
                visible: !row.isCalculator
                width: 26
                height: 26
                radius: 13
                color: row.expanded ? Theme.accent : "transparent"
                border.color: row.expanded ? Theme.accentLight : Theme.borderHover
                border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: "i"
                    color: row.expanded ? Theme.textBright : Theme.textMuted
                    font.pixelSize: 14
                    font.weight: Font.Bold
                    font.italic: true
                    font.family: "serif"
                }

                MouseArea {
                    id: infoArea
                    anchors.fill: parent
                    hoverEnabled: true
                    onContainsMouseChanged: if (containsMouse) row.expanded = true
                    // Swallow clicks so the info sign doesn't launch the app
                    acceptedButtons: Qt.AllButtons
                }
            }
        }
    }

    ResultDetails {
        id: details
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        execPath: row.execPath
        args: row.args
        icon: row.icon
        terminal: row.isTerminal
        breakdown: row.breakdown
        score: row.score
        flags: row.flags
        defaultArgs: row.defaultArgs
        onArgToggled: function(arg, removed) { searchEngine.setArgRemoved(row.index, arg, removed) }
        onFlagsEdited: function(flags) { searchEngine.setFlags(row.index, flags) }
        onRefocusRequested: row.refocusRequested()
        opacity: row.expanded ? 1 : 0
        visible: opacity > 0

        Behavior on opacity { NumberAnimation { duration: Theme.fastDuration } }
    }
}

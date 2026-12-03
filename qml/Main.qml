import QtQuick
import QtQuick.Controls
import QtQuick.Window

Window {
    id: root
    width: 700
    visible: false
    color: "transparent"
    title: "semantic-launcher"
    flags: Qt.FramelessWindowHint

    height: contentColumn.implicitHeight + 28

    property bool settingsOpen: false

    // A labelled on/off switch row used by the settings panel
    component SettingToggle: Item {
        id: toggleRoot
        property string label
        property string detail
        property bool checked
        property bool interactive: true
        signal toggled(bool value)

        height: 30
        opacity: interactive ? 1 : 0.5

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            text: toggleRoot.label
            color: "#d1d5db"
            font.pixelSize: 14
        }

        Text {
            anchors.right: track.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            text: toggleRoot.detail
            color: "#6b7280"
            font.pixelSize: 12
            font.family: "monospace"
        }

        Rectangle {
            id: track
            anchors.right: parent.right
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 40
            height: 22
            radius: 11
            color: toggleRoot.checked ? "#5e81ac" : "#2e3440"
            border.width: 1
            border.color: toggleRoot.checked ? "#81a1c1" : "#4c566a"

            Behavior on color { ColorAnimation { duration: 120 } }

            Rectangle {
                width: 16
                height: 16
                radius: 8
                anchors.verticalCenter: parent.verticalCenter
                x: toggleRoot.checked ? parent.width - width - 3 : 3
                color: "#f4f4f5"

                Behavior on x { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
            }
        }

        MouseArea {
            anchors.fill: parent
            enabled: toggleRoot.interactive
            cursorShape: Qt.PointingHandCursor
            onClicked: toggleRoot.toggled(!toggleRoot.checked)
        }
    }

    Behavior on height {
        NumberAnimation {
            duration: 150
            easing.type: Easing.OutCubic
        }
    }

    x: Math.round((Screen.width - width) / 2)
    y: 24

    Shortcut {
        sequence: "Escape"
        onActivated: root.hide()
    }

    onActiveChanged: {
        if (active) {
            searchField.forceActiveFocus()
        }
    }

    onVisibleChanged: {
        if (visible) {
            searchField.text = ""
            searchEngine.search("")
            searchField.forceActiveFocus()
            resultsList.currentIndex = 0
        }
    }

    onClosing: function(close) {
        close.accepted = false
        root.hide()
    }

    Rectangle {
        anchors.fill: parent
        radius: 20
        color: "#1a1d24"
        border.color: "#2e3440"
        border.width: 1
        clip: true

        Column {
            id: contentColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 12

            Item {
                width: parent.width
                height: searchField.implicitHeight

                TextField {
                    id: searchField
                    anchors.left: parent.left
                    anchors.right: gearButton.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    placeholderText: "Search apps..."
                    font.pixelSize: 20
                    color: "#f4f4f5"
                    background: null
                    focus: true

                    onTextChanged: {
                        resultsList.currentIndex = 0
                        searchEngine.search(text)
                    }

                    Keys.onReturnPressed: {
                        if (resultsList.count > 0 && resultsList.currentIndex >= 0) {
                            searchEngine.launch(resultsList.currentIndex)
                            root.hide()
                        }
                    }
                    Keys.onEscapePressed: root.hide()
                    Keys.onDownPressed: resultsList.incrementCurrentIndex()
                    Keys.onUpPressed: resultsList.decrementCurrentIndex()
                }

                // Settings wheel: toggles the settings panel below
                Rectangle {
                    id: gearButton
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 34
                    height: 34
                    radius: 17
                    color: root.settingsOpen ? "#263040" : (gearArea.containsMouse ? "#212733" : "transparent")
                    border.width: 1
                    border.color: root.settingsOpen ? "#5e81ac" : (gearArea.containsMouse ? "#4c566a" : "transparent")

                    Text {
                        anchors.centerIn: parent
                        text: "\u2699"
                        color: root.settingsOpen ? "#f8fafc" : "#9ca3af"
                        font.pixelSize: 20
                        rotation: root.settingsOpen ? 90 : 0

                        Behavior on rotation {
                            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
                        }
                    }

                    MouseArea {
                        id: gearArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            root.settingsOpen = !root.settingsOpen
                            searchField.forceActiveFocus()
                        }
                    }
                }
            }

            Column {
                id: settingsPanel
                width: parent.width
                spacing: 6
                visible: root.settingsOpen

                Rectangle {
                    width: parent.width
                    height: 1
                    color: "#2e3440"
                }

                Text {
                    text: "Rankers"
                    color: "#6b7280"
                    font.pixelSize: 12
                }

                Repeater {
                    model: searchEngine.rankers

                    delegate: SettingToggle {
                        width: settingsPanel.width
                        label: modelData.name
                        detail: "w " + Number(modelData.weight).toFixed(2)
                        checked: modelData.enabled
                        interactive: !searchEngine.busy
                        onToggled: function(value) {
                            // Refocus first: the call below rebuilds this delegate, destroying its scope
                            searchField.forceActiveFocus()
                            searchEngine.setRankerEnabled(index, value)
                        }
                    }
                }

                Item { width: 1; height: 2 }

                Row {
                    spacing: 8

                    Text {
                        text: "Sources"
                        color: "#6b7280"
                        font.pixelSize: 12
                    }

                    Text {
                        text: searchEngine.busy ? "re-aggregating\u2026" : searchEngine.fileCount + " items indexed"
                        color: searchEngine.busy ? "#ebcb8b" : "#4c566a"
                        font.pixelSize: 12
                    }
                }

                Repeater {
                    model: searchEngine.aggregators

                    delegate: SettingToggle {
                        width: settingsPanel.width
                        label: modelData.name
                        detail: modelData.available ? "" : "not available"
                        checked: modelData.enabled
                        interactive: !searchEngine.busy
                        onToggled: function(value) {
                            // Refocus first: the call below rebuilds this delegate, destroying its scope
                            searchField.forceActiveFocus()
                            searchEngine.setAggregatorEnabled(index, value)
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: "#2e3440"
                }
            }

            // Shown while aggregators are re-running; results stay frozen until it finishes
            Row {
                visible: searchEngine.busy
                spacing: 10
                leftPadding: 4

                BusyIndicator {
                    width: 22
                    height: 22
                    running: searchEngine.busy
                    anchors.verticalCenter: parent.verticalCenter
                }

                Text {
                    text: "Re-aggregating sources, searches are paused\u2026"
                    color: "#ebcb8b"
                    font.pixelSize: 13
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            ListView {
                id: resultsList
                width: parent.width
                model: searchEngine.results
                clip: true
                opacity: searchEngine.busy ? 0.4 : 1
                currentIndex: 0
                implicitHeight: contentHeight
                height: contentHeight
                spacing: 8

                delegate: Rectangle {
                    id: delegateRoot
                    property bool expanded: infoArea.containsMouse

                    width: ListView.view.width
                    height: header.height + (expanded ? detailsColumn.implicitHeight + 12 : 0)
                    clip: true
                    radius: 14

                    Behavior on height {
                        NumberAnimation {
                            duration: 120
                            easing.type: Easing.OutCubic
                        }
                    }
                    border.width: 1
                    border.color: ListView.isCurrentItem ? "#5e81ac" : (hoverArea.containsMouse ? "#4c566a" : "#2e3440")
                    color: ListView.isCurrentItem ? "#263040" : (hoverArea.containsMouse ? "#212733" : "transparent")

                    MouseArea {
                        id: hoverArea
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            resultsList.currentIndex = index
                            searchEngine.launch(index)
                            root.hide()
                        }
                    }

                    Item {
                        id: header
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 64

                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.right: badgeColumn.left
                        anchors.rightMargin: 12
                        spacing: 12

                        Item {
                            width: 40
                            height: 40
                            anchors.verticalCenter: parent.verticalCenter

                            Button {
                                anchors.fill: parent
                                padding: 0
                                flat: true
                                enabled: true
                                // Prevent any mouse/keyboard interaction so it behaves like a static icon
                                focusPolicy: Qt.NoFocus
                                hoverEnabled: false
                                visible: Icon.length > 0
                                icon.source: {
                                    if (Icon.length === 0) return ""
                                    if (Icon.startsWith("/") || Icon.startsWith("file://")) {
                                        return Icon.startsWith("/") ? "file://" + Icon : Icon
                                    }
                                    return ""
                                }
                                icon.name: (!Icon.startsWith("/") && !Icon.startsWith("file://")) ? Icon : ""
                                icon.color: "transparent"
                                icon.width: 40
                                icon.height: 40

                                background: null

                                // Consume mouse events so clicking the icon doesn't trigger button states
                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.AllButtons
                                    onPressed: {}
                                }
                            }

                            Text {
                                anchors.centerIn: parent
                                text: IsTerminal ? ">_" : "🖵"
                                color: "#9ca3af"
                                font.pixelSize: 20
                                visible: Icon.length == 0
                            }
                        }

                        Column {
                            width: parent.width - 52
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4

                            Text {
                                id: nameText
                                text: Name
                                color: "#f4f4f5"
                                font.pixelSize: 18
                                font.weight: Font.Medium
                            }

                            Text {
                                width: parent.width
                                text: Description.length > 0 ? Description : "No description available"
                                color: "#9ca3af"
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                        }
                    }

                    Row {
                        id: badgeColumn
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        Rectangle {
                            width: 58
                            height: 26
                            radius: 13
                            color: {
                                var score = Math.max(0, Math.min(1, Number(Score)))

                                if (score < 0.5) {
                                    // Red → Yellow
                                    var t = score / 0.5

                                    return Qt.rgba(
                                        1.0,
                                        t,
                                        0.0,
                                        0.4 // lower alpha so not blinding with white text
                                    )
                                } else {
                                    // Yellow → Green
                                    var t = (score - 0.5) / 0.5

                                    return Qt.rgba(
                                        1.0 - t,
                                        1.0,
                                        0.0,
                                        0.4
                                    )
                                }
                            }
                            border.color: Qt.lighter(color, 1.2)

                            Text {
                                anchors.centerIn: parent
                                text: Math.round(Number(Score) * 100) + "%"
                                color: "#f8fafc"
                                font.pixelSize: 12
                                font.weight: Font.Bold
                            }
                        }

                        // Info sign: hover to expand the row with launch + ranking details
                        Rectangle {
                            width: 26
                            height: 26
                            radius: 13
                            anchors.verticalCenter: parent.verticalCenter
                            color: delegateRoot.expanded ? "#5e81ac" : "transparent"
                            border.color: delegateRoot.expanded ? "#81a1c1" : "#4c566a"
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                text: "i"
                                color: delegateRoot.expanded ? "#f8fafc" : "#9ca3af"
                                font.pixelSize: 14
                                font.weight: Font.Bold
                                font.italic: true
                                font.family: "serif"
                            }

                            MouseArea {
                                id: infoArea
                                anchors.fill: parent
                                hoverEnabled: true
                                // Swallow clicks so the info sign doesn't launch the app
                                acceptedButtons: Qt.AllButtons
                            }
                        }
                    }
                    }

                    Column {
                        id: detailsColumn
                        anchors.top: header.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 4
                        opacity: delegateRoot.expanded ? 1 : 0
                        visible: opacity > 0

                        Behavior on opacity {
                            NumberAnimation { duration: 120 }
                        }

                        Rectangle {
                            width: parent.width
                            height: 1
                            color: "#2e3440"
                        }

                        Item { width: 1; height: 2 }

                        Repeater {
                            model: [
                                { label: "Launch", value: execPath + (Args.length > 0 ? " " + Args : "") },
                                { label: "Mode", value: IsTerminal ? "Terminal" : "Direct" },
                                { label: "Icon", value: Icon.length > 0 ? Icon : "—" }
                            ]

                            delegate: Row {
                                width: detailsColumn.width
                                spacing: 8

                                Text {
                                    width: 56
                                    text: modelData.label
                                    color: "#6b7280"
                                    font.pixelSize: 12
                                }

                                Text {
                                    width: parent.width - 64
                                    text: modelData.value
                                    color: "#d1d5db"
                                    font.pixelSize: 12
                                    font.family: "monospace"
                                    elide: Text.ElideMiddle
                                }
                            }
                        }

                        Item { width: 1; height: 4 }

                        Text {
                            text: "Ranker breakdown"
                            color: "#6b7280"
                            font.pixelSize: 12
                        }

                        Repeater {
                            model: Breakdown

                            delegate: Row {
                                width: detailsColumn.width
                                spacing: 8
                                opacity: modelData.enabled && modelData.matched ? 1 : 0.5

                                Text {
                                    width: 150
                                    text: modelData.ranker
                                    color: "#d1d5db"
                                    font.pixelSize: 12
                                }

                                Text {
                                    width: 70
                                    text: "w " + Number(modelData.weight).toFixed(2)
                                    color: "#9ca3af"
                                    font.pixelSize: 12
                                    font.family: "monospace"
                                }

                                Text {
                                    width: 110
                                    text: !modelData.enabled ? "disabled"
                                          : !modelData.matched ? "no match"
                                          : "raw " + Math.round(modelData.score * 100) + "%"
                                    color: "#9ca3af"
                                    font.pixelSize: 12
                                    font.family: "monospace"
                                }

                                // Bar showing this ranker's share of the fused score
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 120
                                    height: 6
                                    radius: 3
                                    color: "#2e3440"

                                    Rectangle {
                                        width: parent.width * Math.max(0, Math.min(1, modelData.contribution))
                                        height: parent.height
                                        radius: 3
                                        color: "#81a1c1"
                                    }
                                }

                                Text {
                                    text: modelData.matched ? "+" + Math.round(modelData.contribution * 100) + "%" : ""
                                    color: "#d1d5db"
                                    font.pixelSize: 12
                                    font.family: "monospace"
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
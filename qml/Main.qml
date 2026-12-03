pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import SemanticLauncher

// The layer-shell surface is a fixed-size transparent window; only the panel inside it
// animates. Resizing a Wayland surface every animation frame needs a compositor round
// trip per frame, which is what made the old Behavior-on-Window-height jitter and
// occasionally settle on a stale size. Clicks outside the panel pass through via
// inputRegion, which main.cpp applies as the window mask.
Window {
    id: root
    width: 700
    // Tall enough for settings + every result expanded; content beyond this is clipped
    height: Math.max(480, Screen.height - 200)
    visible: false
    color: "transparent"
    title: "semantic-launcher"
    flags: Qt.FramelessWindowHint

    readonly property rect inputRegion: Qt.rect(panel.x, panel.y, panel.width, panel.height)

    property bool settingsOpen: false
    property int currentIndex: 0

    // Sections that change size (settings, busy banner, expanded rows) animate themselves, and
    // the panel follows them frame for frame. Only a change in result count resizes the content
    // in one jump, so that's the only time the panel runs its own animation; a second animation
    // chasing an already-animating target lags behind it and lets content slide out of view.
    property bool animatePanel: false

    Timer {
        id: panelAnimationWindow
        interval: Theme.normalDuration
        onTriggered: root.animatePanel = false
    }

    function launch(index) {
        if (index < 0 || index >= results.count) return
        searchEngine.launch(index)
        root.hide()
    }

    function moveSelection(delta) {
        if (results.count === 0) return
        currentIndex = Math.max(0, Math.min(results.count - 1, currentIndex + delta))
    }

    // Reset while hidden so the next show starts at the right size with no stale results
    function reset() {
        settingsOpen = false
        searchBar.clear()
        searchEngine.search("")
        currentIndex = 0
    }

    Shortcut {
        sequence: "Escape"
        onActivated: root.hide()
    }

    onActiveChanged: if (active) searchBar.focusField()

    onVisibleChanged: {
        if (visible) searchBar.focusField()
        else reset()
    }

    onClosing: function(close) {
        close.accepted = false
        root.hide()
    }

    Rectangle {
        id: panel
        width: parent.width
        radius: 20
        color: Theme.background
        border.color: Theme.border
        border.width: 1
        clip: true

        readonly property real targetHeight: Math.min(root.height, contentColumn.implicitHeight + 2 * contentColumn.anchors.margins)
        property real animatedHeight: targetHeight
        Behavior on animatedHeight {
            enabled: root.visible && root.animatePanel
            NumberAnimation { duration: Theme.normalDuration; easing.type: Easing.OutCubic }
        }
        height: Math.round(animatedHeight)

        Column {
            id: contentColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            spacing: 12

            SearchBar {
                id: searchBar
                width: parent.width
                settingsOpen: root.settingsOpen

                onTextChanged: {
                    root.currentIndex = 0
                    searchEngine.search(text)
                }
                onAccepted: root.launch(root.currentIndex)
                onEscaped: root.hide()
                onMoveSelection: function(delta) { root.moveSelection(delta) }
                onSettingsToggled: root.settingsOpen = !root.settingsOpen
            }

            SettingsPanel {
                width: parent.width
                open: root.settingsOpen
                onRefocusRequested: searchBar.focusField()
            }

            BusyBanner {
                width: parent.width
            }

            // At most maxResults rows and no scrolling, so a plain Column avoids ListView's
            // estimated contentHeight, which was another source of wrong sizes
            Column {
                width: parent.width
                spacing: 8
                opacity: searchEngine.busy ? 0.4 : 1

                Repeater {
                    id: results
                    model: searchEngine.results
                    // Fires before the Column re-lays out, so the flag is set before the height changes
                    onCountChanged: {
                        root.currentIndex = Math.max(0, Math.min(root.currentIndex, count - 1))
                        root.animatePanel = true
                        panelAnimationWindow.restart()
                    }

                    delegate: ResultDelegate {
                        width: parent ? parent.width : 0
                        current: index === root.currentIndex
                        onActivated: {
                            root.currentIndex = index
                            root.launch(index)
                        }
                    }
                }
            }
        }
    }
}

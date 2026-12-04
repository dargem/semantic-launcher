import QtQuick
import QtQuick.Controls
import SemanticLauncher

// Shown while indexing (at startup, or after a source is toggled); results stay frozen until it finishes
Collapsible {
    open: searchEngine.busy

    Row {
        spacing: 10
        leftPadding: 4

        BusyIndicator {
            width: 22
            height: 22
            running: searchEngine.busy
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            text: "Indexing sources, searches are paused…"
            color: Theme.warning
            font.pixelSize: 13
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}

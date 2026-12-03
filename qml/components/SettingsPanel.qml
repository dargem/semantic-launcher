pragma ComponentBehavior: Bound
import QtQuick
import SemanticLauncher

// Ranker and aggregator switches. Emits refocusRequested before every toggle because the
// backend call rebuilds the Repeater delegates, destroying the toggle that had focus.
Collapsible {
    id: panel
    signal refocusRequested()

    Divider {}

    Text {
        text: "Rankers"
        color: Theme.textDim
        font.pixelSize: 12
    }

    Repeater {
        model: searchEngine.rankers

        delegate: SettingToggle {
            id: rankerToggle
            required property var modelData
            required property int index
            width: panel.width
            label: rankerToggle.modelData.name
            detail: "w " + Number(rankerToggle.modelData.weight).toFixed(2)
            checked: rankerToggle.modelData.enabled
            interactive: !searchEngine.busy
            onToggled: function(value) {
                panel.refocusRequested()
                searchEngine.setRankerEnabled(rankerToggle.index, value)
            }
        }
    }

    Item { width: 1; height: 2 }

    Row {
        spacing: 8

        Text {
            text: "Sources"
            color: Theme.textDim
            font.pixelSize: 12
        }

        Text {
            text: searchEngine.busy ? "re-aggregating…" : searchEngine.fileCount + " items indexed"
            color: searchEngine.busy ? Theme.warning : Theme.borderHover
            font.pixelSize: 12
        }
    }

    Repeater {
        model: searchEngine.aggregators

        delegate: SettingToggle {
            id: sourceToggle
            required property var modelData
            required property int index
            width: panel.width
            label: sourceToggle.modelData.name
            detail: sourceToggle.modelData.available ? "" : "not available"
            checked: sourceToggle.modelData.enabled
            interactive: !searchEngine.busy
            onToggled: function(value) {
                panel.refocusRequested()
                searchEngine.setAggregatorEnabled(sourceToggle.index, value)
            }
        }
    }

    Divider {}
}

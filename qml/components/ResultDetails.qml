pragma ComponentBehavior: Bound
import QtQuick
import SemanticLauncher

// Launch details and per-ranker score breakdown shown when a result is expanded
Column {
    id: details
    property string execPath
    property string args
    property string icon
    property bool terminal: false
    property var breakdown: []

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

    Item { width: 1; height: 4 }

    Text {
        text: "Ranker breakdown"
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

import QtQuick
import SemanticLauncher

// Fused score pill, red (0) through yellow to green (1)
Rectangle {
    property real score: 0
    readonly property real clamped: Math.max(0, Math.min(1, score))

    width: 58
    height: 26
    radius: 13
    // Low alpha so the white text stays readable
    color: clamped < 0.5 ? Qt.rgba(1.0, clamped / 0.5, 0.0, 0.4) : Qt.rgba(1.0 - (clamped - 0.5) / 0.5, 1.0, 0.0, 0.4)
    border.color: Qt.lighter(color, 1.2)

    Text {
        anchors.centerIn: parent
        text: Math.round(parent.clamped * 100) + "%"
        color: Theme.textBright
        font.pixelSize: 12
        font.weight: Font.Bold
    }
}

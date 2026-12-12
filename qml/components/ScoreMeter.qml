import QtQuick
import Hunch

// How strongly a result matched, as a neutral bar with no number. The fused score is a ranking
// key, not a confidence: correct answers often score a few percent, so a percentage or a red-to-green
// scale made good results look wrong. The exact score is in the details panel's breakdown.
Item {
    id: meter
    property real score: 0
    // Fused scores of correct answers mostly fall between 0.02 and 0.5; this curve spreads them
    // over the bar (0.06 fills half, 0.2 nearly all) and keeps the order, so a fuller bar never ranks lower
    readonly property real strength: 1 - Math.exp(-12 * Math.max(0, score))

    implicitWidth: 58
    implicitHeight: 26

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 6
        radius: 3
        color: Theme.border

        Rectangle {
            width: Math.max(height, track.width * meter.strength)
            height: parent.height
            radius: 3
            color: Theme.accentLight
        }
    }
}

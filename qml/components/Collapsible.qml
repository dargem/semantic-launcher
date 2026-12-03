import QtQuick
import SemanticLauncher

// Animates its height between 0 and its content's implicit height.
// Heights are rounded so children never sit on fractional pixels mid-animation.
Item {
    id: collapsible
    property bool open: false
    default property alias content: inner.data

    property real animatedHeight: open ? inner.implicitHeight : 0
    Behavior on animatedHeight {
        NumberAnimation { duration: Theme.normalDuration; easing.type: Easing.OutCubic }
    }

    implicitHeight: Math.round(animatedHeight)
    visible: implicitHeight > 0
    clip: true

    Column {
        id: inner
        width: parent.width
        spacing: 6
    }
}

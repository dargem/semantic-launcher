import QtQuick
import SemanticLauncher

// A labelled on/off switch row used by the settings panel
Item {
    id: toggleRoot
    property string label
    property string detail
    property bool checked
    property bool interactive: true
    signal toggled(bool value)

    implicitHeight: 30
    opacity: interactive ? 1 : 0.5

    Text {
        anchors.left: parent.left
        anchors.leftMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        text: toggleRoot.label
        color: Theme.textSecondary
        font.pixelSize: 14
    }

    Text {
        anchors.right: track.left
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        text: toggleRoot.detail
        color: Theme.textDim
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
        color: toggleRoot.checked ? Theme.accent : Theme.border
        border.width: 1
        border.color: toggleRoot.checked ? Theme.accentLight : Theme.borderHover

        Behavior on color { ColorAnimation { duration: Theme.fastDuration } }

        Rectangle {
            width: 16
            height: 16
            radius: 8
            anchors.verticalCenter: parent.verticalCenter
            x: toggleRoot.checked ? parent.width - width - 3 : 3
            color: Theme.textPrimary

            Behavior on x { NumberAnimation { duration: Theme.fastDuration; easing.type: Easing.OutCubic } }
        }
    }

    MouseArea {
        anchors.fill: parent
        enabled: toggleRoot.interactive
        cursorShape: Qt.PointingHandCursor
        onClicked: toggleRoot.toggled(!toggleRoot.checked)
    }
}

import QtQuick
import QtQuick.Controls
import SemanticLauncher

// Query field plus the settings wheel
Item {
    id: bar
    property bool settingsOpen: false
    property alias text: field.text

    signal accepted()
    signal escaped()
    signal moveSelection(int delta)
    signal settingsToggled()

    function focusField() { field.forceActiveFocus() }
    function clear() { field.clear() }

    implicitHeight: field.implicitHeight

    TextField {
        id: field
        anchors.left: parent.left
        anchors.right: gearButton.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        placeholderText: "Search apps..."
        font.pixelSize: 20
        color: Theme.textPrimary
        background: null
        focus: true

        Keys.onReturnPressed: bar.accepted()
        Keys.onEnterPressed: bar.accepted()
        Keys.onEscapePressed: bar.escaped()
        Keys.onDownPressed: bar.moveSelection(1)
        Keys.onUpPressed: bar.moveSelection(-1)
    }

    Rectangle {
        id: gearButton
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: 34
        height: 34
        radius: 17
        color: bar.settingsOpen ? Theme.selected : (gearArea.containsMouse ? Theme.hover : "transparent")
        border.width: 1
        border.color: bar.settingsOpen ? Theme.accent : (gearArea.containsMouse ? Theme.borderHover : "transparent")

        Text {
            anchors.centerIn: parent
            text: "⚙"
            color: bar.settingsOpen ? Theme.textBright : Theme.textMuted
            font.pixelSize: 20
            rotation: bar.settingsOpen ? 90 : 0

            Behavior on rotation { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }
        }

        MouseArea {
            id: gearArea
            anchors.fill: parent
            hoverEnabled: true
            onClicked: {
                bar.settingsToggled()
                bar.focusField()
            }
        }
    }
}

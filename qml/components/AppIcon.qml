import QtQuick
import QtQuick.Controls.impl
import SemanticLauncher

// Icon from an absolute path or an icon-theme name, with a text fallback.
// IconImage is what Button uses internally; using it directly avoids a Button eating clicks.
Item {
    property string icon
    property bool terminal: false
    readonly property bool isPath: icon.startsWith("/") || icon.startsWith("file://")

    implicitWidth: 40
    implicitHeight: 40

    IconImage {
        anchors.fill: parent
        visible: parent.icon.length > 0 && status !== Image.Error
        sourceSize: Qt.size(width, height)
        source: parent.isPath ? (parent.icon.startsWith("/") ? "file://" + parent.icon : parent.icon) : ""
        name: parent.isPath ? "" : parent.icon
    }

    Text {
        anchors.centerIn: parent
        text: parent.terminal ? ">_" : "\u{1F5B5}"
        color: Theme.textMuted
        font.pixelSize: 20
        visible: parent.icon.length === 0
    }
}

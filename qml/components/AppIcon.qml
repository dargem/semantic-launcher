import QtQuick
import QtQuick.Controls.impl
import Hunch

// Icon from an absolute path or an icon-theme name, with a text fallback.
// IconImage is what Button uses internally; using it directly avoids a Button eating clicks.
Item {
    id: appIcon
    property string icon
    property bool terminal: false
    property bool calculator: false
    readonly property bool isPath: icon.startsWith("/") || icon.startsWith("file://")
    // Not status === Image.Ready: icons found by theme name are painted without a source, so their status stays Null.
    readonly property bool loaded: iconLoader.item !== null && iconLoader.item.paintedWidth > 0

    implicitWidth: 40
    implicitHeight: 40

    // Result rows are updated in place, and IconImage keeps showing its previous image when switched to a
    // theme name it can't find. Recreating the image on every icon change avoids showing another app's icon.
    onIconChanged: {
        iconLoader.active = false
        iconLoader.active = icon.length > 0
    }

    Loader {
        id: iconLoader
        anchors.fill: parent
        active: appIcon.icon.length > 0

        sourceComponent: IconImage {
            sourceSize: Qt.size(width, height)
            source: appIcon.isPath ? (appIcon.icon.startsWith("/") ? "file://" + appIcon.icon : appIcon.icon) : ""
            name: appIcon.isPath ? "" : appIcon.icon
        }
    }

    Text {
        anchors.centerIn: parent
        text: appIcon.calculator ? "=" : appIcon.terminal ? ">_" : "\u{1F5B5}"
        color: Theme.textMuted
        font.pixelSize: 20
        visible: !appIcon.loaded
    }
}

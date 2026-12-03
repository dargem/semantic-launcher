pragma Singleton
import QtQuick

// Shared palette and timings for every component
QtObject {
    readonly property color background: "#1a1d24"
    readonly property color border: "#2e3440"
    readonly property color borderHover: "#4c566a"
    readonly property color accent: "#5e81ac"
    readonly property color accentLight: "#81a1c1"
    readonly property color selected: "#263040"
    readonly property color hover: "#212733"
    readonly property color warning: "#ebcb8b"

    readonly property color textPrimary: "#f4f4f5"
    readonly property color textBright: "#f8fafc"
    readonly property color textSecondary: "#d1d5db"
    readonly property color textMuted: "#9ca3af"
    readonly property color textDim: "#6b7280"

    readonly property int fastDuration: 120
    readonly property int normalDuration: 180
}

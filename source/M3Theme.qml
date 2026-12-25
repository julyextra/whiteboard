import QtQuick
import "theme/Palette.mjs" as ColorPalette

QtObject {
    property bool dark: false
    property color seed: "#6750A4"
    readonly property var scheme: ColorPalette.palette("#"+String(seed).slice(-6),dark)
    readonly property color primary: scheme.primary
    readonly property color contentOnPrimary: scheme.contentOnPrimary
    readonly property color primaryContainer: scheme.primaryContainer
    readonly property color contentOnPrimaryContainer: scheme.contentOnPrimaryContainer
    readonly property color secondaryContainer: scheme.secondaryContainer
    readonly property color contentOnSecondaryContainer: scheme.contentOnSecondaryContainer
    readonly property color surface: scheme.surface
    readonly property color surfaceContainerLowest: scheme.surfaceContainerLowest
    readonly property color surfaceContainerLow: scheme.surfaceContainerLow
    readonly property color surfaceContainer: scheme.surfaceContainer
    readonly property color surfaceContainerHigh: scheme.surfaceContainerHigh
    readonly property color surfaceContainerHighest: scheme.surfaceContainerHighest
    readonly property color contentOnSurface: scheme.contentOnSurface
    readonly property color contentOnSurfaceVariant: scheme.contentOnSurfaceVariant
    readonly property color outline: scheme.outline
    readonly property color outlineVariant: scheme.outlineVariant
    readonly property color error: scheme.error
    readonly property color inverseSurface: scheme.inverseSurface
    readonly property color inverseOnSurface: scheme.inverseOnSurface
    readonly property int shapeSmall: 8
    readonly property int shapeMedium: 12
    readonly property int shapeLarge: 16
    readonly property int shapeExtraLarge: 28
    readonly property int durationShort: 120
    readonly property int durationMedium: 200
    function stateColor(color, opacity) {
        return Qt.rgba(color.r, color.g, color.b, opacity)
    }
}

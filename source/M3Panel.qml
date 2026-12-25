import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material.impl

Pane {
    id: panel
    required property M3Theme tokens
    property color surfaceColor: tokens.surfaceContainer
    property real cornerRadius: tokens.shapeExtraLarge
    property int elevation: 3
    padding: 8
    background: Rectangle {
        radius: panel.cornerRadius
        color: panel.surfaceColor
        layer.enabled: panel.elevation > 0
        layer.effect: RoundedElevationEffect {
            elevation: panel.elevation
            roundedScale: panel.cornerRadius
        }
    }
}

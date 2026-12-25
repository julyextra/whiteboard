import QtQuick
import QtQuick.Controls
import QtQuick.Controls.impl
import QtQuick.Controls.Material.impl

Button {
    id: control
    required property M3Theme tokens
    property string symbolName: ""
    property string appearance: "text"
    property color foreground: appearance === "filled" ? tokens.contentOnPrimary
        : appearance === "tonal" ? tokens.contentOnSecondaryContainer : tokens.primary
    font.pixelSize: 14
    font.weight: Font.Medium
    spacing: 8
    leftPadding: symbolName !== "" ? 16 : 24
    rightPadding: 24
    topPadding: 10
    bottomPadding: 10
    topInset: 4
    bottomInset: 4
    leftInset: 0
    rightInset: 0
    implicitHeight: 48
    implicitWidth: Math.max(64, implicitContentWidth + leftPadding + rightPadding)
    icon.source: symbolName === "" ? "" : "qrc:/icons/" + symbolName + ".svg"
    icon.width: 18
    icon.height: 18
    icon.color: foreground
    contentItem: IconLabel {
        icon: control.icon
        text: control.text
        font: control.font
        spacing: control.spacing
        display: control.display
        color: control.enabled ? control.foreground : control.tokens.stateColor(control.tokens.contentOnSurface, 0.38)
    }
    background: Rectangle {
        radius: height / 2
        color: !control.enabled && control.appearance !== "text" ? control.tokens.stateColor(control.tokens.contentOnSurface, 0.12)
             : control.appearance === "filled" ? control.tokens.primary
             : control.appearance === "tonal" ? control.tokens.secondaryContainer : "transparent"
        border.width: control.appearance === "outlined" ? 1 : 0
        border.color: control.tokens.outline
        Behavior on color { ColorAnimation { duration: control.tokens.durationShort } }
        Ripple {
            anchors.fill: parent
            clip: true
            clipRadius: parent.radius
            pressed: control.pressed
            anchor: control
            active: control.enabled && (control.down || control.hovered || control.visualFocus)
            color: control.tokens.stateColor(control.foreground, control.down || control.visualFocus ? 0.10 : 0.08)
        }
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material.impl

Button {
    id: control
    required property M3Theme tokens
    property string symbolName: ""
    property string tip: ""
    property bool selectedState: false
    property color foreground: selectedState ? tokens.contentOnSecondaryContainer : tokens.contentOnSurfaceVariant
    implicitWidth: 48
    implicitHeight: 48
    leftInset: 4
    rightInset: 4
    topInset: 4
    bottomInset: 4
    padding: 12
    display: AbstractButton.IconOnly
    icon.source: "qrc:/icons/" + symbolName + ".svg"
    icon.width: 24
    icon.height: 24
    icon.color: enabled ? foreground : tokens.stateColor(tokens.contentOnSurface, 0.38)
    Accessible.name: tip
    ToolTip.visible: hovered && tip !== ""
    ToolTip.delay: 450
    ToolTip.text: tip
    background: Rectangle {
        radius: height / 2
        color: control.selectedState ? control.tokens.secondaryContainer : "transparent"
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

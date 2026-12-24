import QtQuick
import QtQuick.Controls.impl
import QtQuick.Templates as T

import Player.Primitives

// directly inherited to avoid aot compiling issues
T.ToolButton {
    id: root

    property string iconName

    implicitWidth:  Math.max(implicitBackgroundWidth + leftInset + rightInset,
                             implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Theme.sizes.buttonPadding

    property bool magnify: true

    property real iconSize: magnify ? 24 : 18

    property bool filled: false // negative space

    property bool lightMode: false

    spacing: magnify ? 12 : 8

    hoverEnabled: true

    icon.name: root.iconName

    icon.width: root.iconSize
    icon.height: root.iconSize
    icon.color: root.filled ? "black" : (root.lightMode ? "black" : "white")

    text: root.text

    font.pointSize : magnify ? 13: 12

    contentItem: IconLabel {
        spacing: root.spacing
        mirrored: root.mirrored
        display: root.display

        icon: root.icon
        // defaultIconColor: root.visualFocus ? root.palette.highlight : root.palette.buttonText
        text: root.text
        font: root.font
        color: root.icon.color
    }

    font.weight: magnify ? Font.Light /*Yagami*/ : Font.Medium

    background: ElementBackground {
        anchors.fill: parent
        anchors.centerIn: parent

        hoverEnabled: root.hoverEnabled
        hovered: root.hovered

        clickable: true // this is a button
        clickEnabled: root.enabled
        down: root.down

        filled: root.filled

        lightMode: root.lightMode
    }
}

import QtQuick
import QtQuick.Layouts

import Player.Theater
import Player.Presenter
import Player.PlayQueue
import Player.Primitives

ColumnLayout {
    id: controls

    property PlayerPresenter stateModel: PlayerPresenter
    property PlayQueue queue: PlayQueue
    property Theme theme: Theme

    property bool lightMode: false

    readonly property alias basicControlsHeight: basicControls.height

    readonly property alias buttonPadding: volcontrol.buttonPadding

    property alias pollWhileNotVisible: duration.pollWhileNotVisible
    readonly property alias position_ms: duration.position_ms

    property int controlsMinimumSpacing: 10

    // basicControls is centered, so each side must fit the wider side group
    Layout.minimumWidth: basicControls.implicitWidth
        + 2 * Math.max(volcontrol.width, sideButtons.implicitWidth) + 2 * controlsMinimumSpacing

    // creators set this instead of Layout.maximumWidth
    property real widthCap: Number.POSITIVE_INFINITY
    Layout.maximumWidth: Math.max(Layout.minimumWidth, widthCap + 2 * controlsMinimumSpacing)

    DurationControl {
        id: duration

        // inset padding of the buttons right below
        Layout.leftMargin: controls.buttonPadding
        Layout.rightMargin: Layout.leftMargin

        Layout.alignment: Qt.AlignHCenter
        Layout.fillWidth: true

        stateModel: controls.stateModel

        accentColor: controls.lightMode ?
            controls.theme.light.slider.accentColor :
            controls.theme.dark.slider.accentColor

        backgroundColor: controls.lightMode ?
            controls.theme.light.slider.backgroundColor :
            controls.theme.dark.slider.backgroundColor
    }

    // Bottom bar: volume | playback | shuffle+repeat
    Item {
        id: controlsBar
        Layout.fillWidth: true
        Layout.preferredHeight: basicControls.height

        VolumeControl {
            id: volcontrol

            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter

            width: 100

            stateModel: controls.stateModel

            buttonLightMode: controls.lightMode

            accentColor: controls.lightMode ?
                controls.theme.light.slider.accentColor :
                controls.theme.dark.slider.accentColor

            backgroundColor: controls.lightMode ?
                controls.theme.light.slider.backgroundColor :
                controls.theme.dark.slider.backgroundColor
        }

        BasicControls {
            id: basicControls
            anchors.centerIn: parent

            lightMode: controls.lightMode
        }

        RowLayout {
            id: sideButtons

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5

            ShuffleButton {
                Layout.alignment: Qt.AlignVCenter

                lightMode: controls.lightMode
            }

            RepeatButton {
                Layout.alignment: Qt.AlignVCenter

                lightMode: controls.lightMode
            }
        }
    }
}

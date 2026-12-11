pragma ValueTypeBehavior: Addressable

import QtQuick
import QtQuick.Layouts

import Player.Primitives

Item {
    id: root

    property bool card: false
    property bool lightMode: false

    // for Row mode,ignored in Card mode
    property bool leftLightMode:  lightMode // metadata
    property bool rightLightMode: lightMode // duration

    // Any Types:: media value. It fills the four properties below, so a parent that holds
    // the value stops describing it by hand. A parent can still set any of them itself.
    property var item

    property string title:    item ? MediaPresentation.title(item) : qsTr("Untitled Track")
    property string metadata: item ? MediaPresentation.metadata(item) : "" // the second line
    property string duration: item ? item.duration_mmss : ""
    property url    cover:    item ? item.cover : ""

    property int coverWidth:  root.card ? Theme.sizes.cardCoverWidth     : Theme.sizes.rowTrackCoverWidth
    property int coverHeight: root.card ? Theme.sizes.cardCoverHeight    : Theme.sizes.rowTrackCoverHeight

    property int innerSpacing: coverWidth / 8

    property bool hideAlbum
    property bool hideDuration
    property bool showSeparator

    required property bool selected // governed by its container list

    property int lateralPadding: card ? 0 : Theme.sizes.rowTrackLateralPadding
    property int fadePadding:    card ? 0 : Theme.sizes.rowTrackFadePadding

    property int maxFirstLineLines:  root.card ? 2 : 1
    property int maxSecondLineLines: root.card ? 2 : 1

    implicitWidth: content.implicitWidth
    implicitHeight: content.implicitHeight

    signal clicked ();
    signal ctrlClicked ();
    signal rightClicked ();

    MediaDelegateBackground {
        anchors.fill: parent

        hovered: hover.hovered
        selected: root.selected

        inner_leftstop:   root.fadePadding               / Math.max(1, root.width)
        inner_rightstop: (root.width - root.fadePadding) / Math.max(1, root.width)

        lightMode: root.lightMode
    }

    HoverHandler {
        id: hover
    }

    // normal left click
    TapHandler {
        acceptedButtons: Qt.LeftButton
        acceptedModifiers: Qt.NoModifier
        onTapped: root.clicked()
    }

    // ctrl + left click
    TapHandler {
        acceptedButtons: Qt.LeftButton
        acceptedModifiers: Qt.ControlModifier
        onTapped: root.ctrlClicked()
    }

    // right click
    TapHandler {
        acceptedButtons: Qt.RightButton
        acceptedModifiers: Qt.NoModifier
        onTapped: root.rightClicked()
    }

    FlexboxLayout {
        id: content
        anchors.fill: parent

        anchors.leftMargin: root.lateralPadding
        anchors.rightMargin: root.lateralPadding

        rowGap: root.innerSpacing
        columnGap: root.innerSpacing

        direction: root.card ? FlexboxLayout.Column : FlexboxLayout.Row

        alignItems: root.card ? FlexboxLayout.AlignStart : FlexboxLayout.AlignCenter

        Cover {
            source: root.cover

            Layout.preferredWidth:  root.coverWidth
            Layout.preferredHeight: root.coverHeight

            sourceSize: Qt.size(root.coverWidth, root.coverHeight)
        }

        Column {
            Layout.fillWidth: true

            Label {
                id: firstLine

                text: root.title

                width: parent.width

                maximumLineCount: root.maxFirstLineLines
                elide: Text.ElideRight
                wrapMode: Text.WordWrap

                font.pointSize: root.card ? 14 : -1
                font.weight: Font.Medium

                color: (!root.card ? root.leftLightMode : root.lightMode) ? Theme.light.texts.secondaryText: Theme.dark.texts.secondaryText
            }

            Label {
                id: secondLine

                text: root.metadata

                width: parent.width

                maximumLineCount: root.maxSecondLineLines
                elide: Text.ElideRight
                wrapMode: Text.WordWrap

                visible: root.metadata !== ""

                color: (!root.card ? root.leftLightMode : root.lightMode) ? Theme.light.texts.tertiaryText: Theme.dark.texts.tertiaryText
            }
        }

        Label {
            id: durationLabel

            text: root.duration

            visible: !root.hideDuration

            color: (!root.card ? root.rightLightMode : root.lightMode) ? Theme.light.texts.tertiaryText: Theme.dark.texts.tertiaryText

            Layout.alignment: Qt.AlignBottom
        }
    }
}

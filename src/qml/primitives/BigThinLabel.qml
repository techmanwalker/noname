import QtQuick

import Player.Primitives

Label {
    font.pointSize: 32
    font.weight: Font.Light

    opacity: 0.4

    horizontalAlignment: Text.AlignHCenter
    verticalAlignment:   Text.AlignVCenter

    color: Theme.dark.texts.unhighlightedLyric

    renderType: Text.CurveRendering
}

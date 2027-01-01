import QtQuick
import Vergos.UI as UI

// A page's name, 25px, or with `section` the smaller one over a group of rows.
UI.Label {
    property bool section: false

    width: parent.width
    size: section ? 16 : 25
    font.weight: section ? UI.Style.weightSemiBold : UI.Style.weightMedium
    horizontalAlignment: Text.AlignLeft
    wrapMode: Text.Wrap
    elide: Text.ElideNone
    topPadding: section ? 24 : 0
    bottomPadding: section ? 4 : 0
    lineHeight: section ? 1 : 1.05
    Accessible.role: Accessible.Heading
    Accessible.name: text
}

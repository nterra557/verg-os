import QtQuick

// Covers a card on the VERGOS page so that clicking anywhere but its
// button opens the app's page. The keyboard gets there from the list at the
// bottom of the page, so the card is not another stop for Tab.
MouseArea {
    id: area

    property string appKey

    signal activated(string key)

    enabled: appKey.length > 0
    hoverEnabled: true
    cursorShape: Qt.PointingHandCursor
    Accessible.ignored: true
    onClicked: activated(appKey)
}

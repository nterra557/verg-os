pragma Singleton

import QtQuick

QtObject {
    property string password

    // The display whose sign-in box is showing, empty while every display
    // shows only the clock.
    property string shownOn: ""
    // The box is wanted, by a key or the pointer on any display, or sent
    // away with Escape.
    signal wake()
    signal rest()
}

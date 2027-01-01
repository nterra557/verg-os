import QtQuick
import org.vergos.overlays

// Whether this display holds the password box, or another one does. Loaded on
// its own, so a sign-in screen that can't have it shows the box on every
// display, as it did before.
Item {
    id: holder

    readonly property alias here: display.here
    readonly property alias keyboard: display.keyboard
    readonly property alias several: display.several
    property alias account: display.account

    function take() {
        display.take();
    }

    function claimKeyboard() {
        display.claimKeyboard(holder.Window.window);
    }

    PasswordDisplay {
        id: display
        screenName: holder.Screen.name
    }
}

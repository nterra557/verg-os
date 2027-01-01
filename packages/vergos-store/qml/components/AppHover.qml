import QtQuick

// The pointer resting on anything that stands for an app has the window
// fetch that app's first pictures (PictureKeeper), so its page opens with
// them there. Passing over on the way somewhere else fetches nothing.
// Declared inside a tile, beside its AppMenuArea.
HoverHandler {
    id: handler

    property string appKey
    readonly property Timer rest: Timer {
        interval: 80
        running: handler.hovered
        onTriggered: {
            const window = handler.parent ? handler.parent.Window.window : null;
            if (window && window.pointAt) {
                window.pointAt(handler.appKey);
            }
        }
    }
}

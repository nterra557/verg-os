import QtQuick
import QtQuick.Window
import Vergos.Store

// Holds app pages' first pictures in memory: the app the pointer rests on,
// then the last few opened, so going back shows them at once too. Qt shares
// one download and one decoded picture between images of the same address
// and size, which is why these ask exactly as the app page does.
Item {
    id: keeper

    readonly property int keep: 5

    function indexOf(key) {
        for (let i = 0; i < apps.count; ++i) {
            if (apps.get(i).key === key) {
                return i;
            }
        }
        return -1;
    }

    function dropPointed() {
        for (let i = apps.count - 1; i >= 0; --i) {
            if (!apps.get(i).opened) {
                apps.remove(i);
            }
        }
    }

    // Opening an app stops the pictures of any other still on their way, so
    // its own have the connection to themselves.
    function open(key) {
        const at = indexOf(key);
        if (at < 0) {
            apps.insert(0, { key: key, opened: true });
        } else {
            apps.setProperty(at, "opened", true);
            apps.move(at, 0, 1);
        }
        dropPointed();
        if (apps.count > keep) {
            apps.remove(keep, apps.count - keep);
        }
    }

    function pointAt(key) {
        if (indexOf(key) < 0 && !Catalog.metered()) {
            dropPointed();
            apps.append({ key: key, opened: false });
        }
    }

    visible: false

    Repeater {
        model: ListModel {
            id: apps
        }

        Item {
            id: held
            required property string key
            readonly property var app: Catalog.app(key)

            Repeater {
                // As many as a page shows before it is scrolled.
                model: held.app ? held.app.screenshots.slice(0, 4) : []

                Image {
                    required property var modelData
                    source: Metrics.shotSource(modelData, Screen.devicePixelRatio)
                    sourceSize: Metrics.shotSize(modelData, Screen.devicePixelRatio)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                }
            }
        }
    }
}

import QtQuick
import QtTest
import Vergos.UI as UI

// A menu glides straight to its place, though the button it opens from is
// still springing back from the press (#851).
Item {
    id: root
    width: 700
    height: 500

    Item {
        id: button
        x: 78.6
        y: 3.4
        width: 40
        height: 32
        transform: UI.Press {
            id: press
            pressed: false
        }
    }

    // Too near the side for the menu, which is moved in from it.
    Item {
        id: atTheSide
        x: 690
        y: 3.4
        width: 10
        height: 32
    }

    UI.Menu {
        id: menu
        minimumWidth: 280
        entries: [{ text: "First" }, { separator: true }, { text: "Second" }]
    }

    TestCase {
        name: "MenuSettles"
        when: windowShown

        function place() {
            const drop = menu.background.transform[0];
            const at = menu.background.mapToItem(null, 0, 0);
            return Qt.point(at.x * menu.pixelRatio, (at.y - drop.slide) * menu.pixelRatio);
        }

        function test_settles_data() {
            return [{ tag: "button", from: button }, { tag: "again", from: button }, { tag: "side", from: atTheSide }];
        }
        function test_settles(data) {
            press.pressed = true;
            wait(200);
            press.pressed = false;
            menu.popup(data.from, 0, 36);
            const seen = [place()];
            while (!menu.opened) {
                wait(15);
                seen.push(place());
            }
            wait(50);
            const rest = place();
            fuzzyCompare(rest.x, Math.round(rest.x), 0.01);
            fuzzyCompare(rest.y, Math.round(rest.y), 0.01);
            for (const at of seen) {
                fuzzyCompare(at.x, rest.x, 0.01);
                fuzzyCompare(at.y, rest.y, 0.01);
            }
            menu.close();
            tryCompare(menu, "visible", false);
        }
    }
}

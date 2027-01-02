import QtQuick
import QtTest
import Vergos.UI as UI

Item {
    id: root
    width: 900; height: 600
    UI.Menu {
        id: menu
        entries: [{ text: "Open" }, { text: "Compress to", submenu: [{ text: "ZIP file" }, { text: "7z file" }] },
                  { text: "Copy as path" }, { text: "Send to", submenu: [{ text: "Desktop" }, { text: "Bluetooth" }, { text: "More", submenu: [{ text: "Deep" }] }] }, { text: "Properties" }]
    }
    TestCase {
        name: "Submenus"
        when: windowShown
        function init() { menu.popup(100, 100); tryCompare(menu, "opened", true); wait(300); }
        function cleanup() { menu.dismiss(); wait(300); }
        function over(item) { mouseMove(item, item.width / 2, item.height / 2); wait(20); mouseMove(item, item.width / 2 + 2, item.height / 2); }
        function openSub(i) { over(menu.itemAt(i)); tryCompare(menu.itemAt(i).subMenu, "opened", true, 2000); return menu.itemAt(i).subMenu; }
        function test_otherRow() { const s = openSub(1); over(menu.itemAt(2)); tryCompare(s, "visible", false, 1500); verify(menu.visible); }
        function test_otherSub() { const s = openSub(1); const t = openSub(3); tryCompare(s, "visible", false, 1500); verify(t.visible); }
        function test_outside() { const s = openSub(1); over(s.itemAt(0)); wait(100); mouseMove(root, 850, 580); wait(20); mouseMove(root, 852, 582); tryCompare(s, "visible", false, 1500); verify(menu.visible); }
        function test_outsideFromRow() { const s = openSub(1); mouseMove(root, 50, 580); mouseMove(root, 52, 582); tryCompare(s, "visible", false, 1500); verify(menu.visible); }
        function test_backFromSub() { const s = openSub(1); over(s.itemAt(0)); wait(100); over(menu.itemAt(0)); tryCompare(s, "visible", false, 1500); }
        function test_stays() { const s = openSub(1); over(s.itemAt(0)); wait(1200); verify(s.visible); over(s.itemAt(1)); wait(900); verify(s.visible); }
        function test_backInTime() { const s = openSub(1); over(s.itemAt(0)); mouseMove(root, 850, 580); wait(120); over(s.itemAt(1)); wait(1000); verify(s.visible); }
        function test_deep() { const s = openSub(3); over(s.itemAt(2)); const d = s.itemAt(2).subMenu; tryCompare(d, "opened", true, 2000); over(d.itemAt(0)); wait(1100); verify(d.visible); verify(s.visible); mouseMove(root, 850, 580); mouseMove(root, 852, 582); tryCompare(s, "visible", false, 1500); verify(menu.visible); }
        function test_again() { let s = openSub(1); mouseMove(root, 850, 580); tryCompare(s, "visible", false, 1500); over(menu.itemAt(2)); s = openSub(1); wait(700); verify(s.visible); }
        function test_keyboard() { mouseMove(root, 850, 580); menu.currentIndex = 1; menu.itemAt(1).forceActiveFocus(); keyClick(Qt.Key_Right); const s = menu.itemAt(1).subMenu; tryCompare(s, "opened", true, 1500); wait(1200); verify(s.visible); }
    }
}

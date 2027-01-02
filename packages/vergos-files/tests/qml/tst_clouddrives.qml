import QtQuick
import QtTest
import Vergos.Files

// The Cloud drives section on This computer: what it offers, and Up and
// Down between its cards and the drives above. See run.sh.
Item {
    id: root
    width: 900
    height: 700

    ListModel {
        id: drives
        property int currentIndex: -1
        property url url: "vergos:computer"
        function clearSelection() {}
        function select(row, modifiers) {
            currentIndex = row;
        }
        function activate(row) {}
        function openUrl(url) {}
    }

    QtObject {
        id: window
        property bool keyboardUsed: false
        property string connecting: ""
        property int adds: 0
        function connectService(service) {
            connecting = service;
        }
        function addCloudDrive() {
            ++adds;
        }
        function handleKey(event, view) {}
        function openFolderMenu(item, x, y) {}
    }

    ComputerView {
        id: computer
        anchors.fill: parent
        folder: drives
        view: window
    }

    // plain drives, then the services of the cloud drives after them.
    function fill(plain, clouds) {
        drives.clear();
        for (let i = 0; i < plain + clouds.length; ++i) {
            drives.append({ name: "Drive " + i, iconName: "", subtitle: "", chip: "", usage: -1, selected: false, removable: false, url: "", service: i < plain ? "" : clouds[i - plain] });
        }
        CloudDrives.services = clouds;
        CloudDrives.any = clouds.length > 0;
        // Clicks go by where the cards have been laid out.
        test.waitForRendering(computer);
    }

    function named(item, name) {
        if (item.visible && item.Accessible.name === name) {
            return item;
        }
        for (const child of item.children) {
            const found = named(child, name);
            if (found) {
                return found;
            }
        }
        return null;
    }

    TestCase {
        id: test
        name: "CloudDrives"
        when: windowShown

        function init() {
            Settings.hideCloudDrives = false;
            CloudDrives.ready = true;
            window.connecting = "";
            window.adds = 0;
        }

        function test_rows_data() {
            return [
                { tag: "3 over 4", plain: 3, clouds: ["onedrive", "onedrive", "drive", "dropbox"], down: [2, 2, 3, 6, 6, 6, 6], up: [0, 1, 0, 2, 2, 2, 3] },
                { tag: "4 over 2", plain: 4, clouds: ["onedrive", "drive"], down: [2, 3, 4, 5, 4, 5], up: [0, 1, 0, 1, 2, 3] },
                { tag: "none", plain: 3, clouds: [], down: [2, 2, 2], up: [0, 1, 0] }
            ];
        }

        function test_rows(data) {
            root.fill(data.plain, data.clouds);
            for (let i = 0; i < drives.count; ++i) {
                compare(computer.rowBeside(i, 1), data.down[i], "down from " + i);
                compare(computer.rowBeside(i, -1), data.up[i], "up from " + i);
            }
        }

        function test_offers() {
            root.fill(1, []);
            for (const service of ["onedrive", "drive", "dropbox", "nextcloud"]) {
                const card = root.named(computer, CloudDrives.serviceName(service) + ", Connect");
                verify(card);
                mouseClick(card);
                compare(window.connecting, service);
            }
            root.fill(1, ["drive"]);
            verify(!root.named(computer, "Google Drive, Connect"));
            verify(root.named(computer, "OneDrive, Connect"));
            mouseClick(root.named(computer, "Add a cloud drive"));
            compare(window.adds, 1);
        }

        function test_hide() {
            root.fill(1, []);
            const hide = root.named(computer, "Hide cloud drives");
            compare(hide.opacity, 0);
            hide.forceActiveFocus(Qt.TabFocusReason);
            tryCompare(hide, "opacity", 1);
            keyClick(Qt.Key_Return);
            verify(Settings.hideCloudDrives);
            verify(!root.named(computer, "OneDrive, Connect"));
            // One that has been added shows all the same.
            root.fill(1, ["dropbox"]);
            verify(root.named(computer, "OneDrive, Connect"));
        }

        function test_withoutRclone() {
            CloudDrives.ready = false;
            root.fill(1, []);
            verify(!root.named(computer, "Hide cloud drives"));
            verify(!root.named(computer, "OneDrive, Connect"));
        }
    }
}

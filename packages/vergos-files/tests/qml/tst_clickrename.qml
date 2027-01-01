import QtQuick
import QtTest
import Vergos.Files

// A click on the name of a file already selected renames it, and no other
// click does. See run.sh.
Item {
    id: root
    width: 700
    height: 400

    ListModel {
        id: files
        property string title: "Folder"
        property string kind: "folder"
        property string viewMode: ""
        property bool grouped: false
        property bool writable: true
        property bool loading: false
        property string searchText: ""
        property bool searching: false
        property bool canOpenAsAdmin: false
        property string errorText: ""
        property string errorDetail: ""
        property url url: "file:///folder"
        property int currentIndex: -1
        property int selectedCount: 1
        property int selectionRevision: 0
        property int sortColumn: 0
        property bool sortDescending: false
        property var columnTitles: ["Name", "Date modified", "Type", "Size"]
        property var extraColumns: []
        property int picked: -1
        property int opened: 0
        function select(index, modifiers) {
            picked = index;
            currentIndex = index;
            for (let i = 0; i < count; ++i) {
                setProperty(i, "selected", i === index);
            }
        }
        function clearSelection() {
        }
        function activate(index) {
            ++opened;
        }
        function selectedUrls() {
            return picked < 0 ? [] : [get(picked).url];
        }

        Component.onCompleted: {
            for (let i = 0; i < 4; ++i) {
                append({
                    name: "File " + i, fileName: "File " + i, iconName: "", url: "file:///folder/" + i, isDir: i === 2, isDrive: false,
                    col2: "", col3: "", sizeText: "", selected: false, preview: false, modified: 0, faded: false, subtitle: "",
                    usage: -1, group: "", collapsed: false, extra: ""
                });
            }
        }
    }

    QtObject {
        id: window
        property var folder: files
        property bool keyboardUsed: false
        property bool contentFocused: true
        property int renames: 0
        function rename() {
            ++renames;
        }
        property bool pointSelecting: false
        property bool backgroundPressed: false
        property bool menuOpen: false
        property bool renamingItem: false
        readonly property string rightDragFormat: "application/x-vergos-right-drag"
        property var drops: []
        property int menus: 0
        function focusContent() {
        }
        function openItemMenu(item, x, y) {
            ++menus;
        }
        function openFolderMenu(item, x, y) {
        }
        function wheelLayout(event) {
        }
        function prepareDrag(mime, size, picture) {
        }
        function cancelDrag() {
        }
        function startDrag() {
        }
        function newTab(url, background) {
        }
        function dropUrls(drop, target) {
            drops.push({ right: drop.formats.indexOf(rightDragFormat) >= 0, urls: drop.urls.map(u => u.toString()), target: target.toString() });
            drop.accept(Qt.CopyAction);
        }
    }

    Component {
        id: iconsComponent
        IconsView {
            folder: files
            view: window
            mode: "icons"
        }
    }

    IconsView {
        id: icons
        anchors.fill: parent
        folder: files
        view: window
        mode: "icons"
    }

    TestCase {
        name: "ClickRename"
        when: windowShown

        readonly property int wait_: Qt.styleHints.mouseDoubleClickInterval + 250

        function init() {
            files.selectedCount = 1;
            window.contentFocused = true;
            Settings.singleClick = false;
            wait(wait_);
            files.select(-1, 0);
            files.opened = 0;
            window.renames = 0;
        }

        function tile(index) {
            for (const child of icons.children) {
                if (child instanceof Flickable && child.count > 0) {
                    return child.itemAtIndex(index);
                }
            }
            return null;
        }
        function onName(index, modifiers) {
            const label = tile(index).nameLabel;
            mouseClick(label, label.width / 2, label.height / 2, Qt.LeftButton, modifiers ?? Qt.NoModifier);
        }

        function test_firstClickOnlySelects() {
            onName(0);
            wait(wait_);
            compare(files.picked, 0);
            compare(window.renames, 0);
        }
        function test_secondClickRenames() {
            onName(0);
            wait(wait_);
            onName(0);
            compare(window.renames, 0);
            tryCompare(window, "renames", 1, wait_ + 500);
            compare(files.opened, 0);
        }
        function test_iconDoesNot() {
            files.select(0, 0);
            mouseClick(tile(0), tile(0).width / 2, 30);
            wait(wait_);
            compare(window.renames, 0);
        }
        function test_doubleClickOpens() {
            files.select(0, 0);
            const label = tile(0).nameLabel;
            mouseDoubleClickSequence(label, label.width / 2, label.height / 2);
            wait(wait_);
            compare(files.opened, 1);
            compare(window.renames, 0);
        }
        function test_otherFileSelects() {
            files.select(0, 0);
            onName(1);
            wait(wait_);
            compare(files.picked, 1);
            compare(window.renames, 0);
        }
        function test_severalSelected() {
            files.select(0, 0);
            files.selectedCount = 2;
            onName(0);
            wait(wait_);
            compare(window.renames, 0);
        }
        function test_firstClickIntoTheList() {
            files.select(0, 0);
            window.contentFocused = false;
            onName(0);
            window.contentFocused = true;
            wait(wait_);
            compare(window.renames, 0);
        }
        function test_withCtrl() {
            files.select(0, 0);
            onName(0, Qt.ControlModifier);
            wait(wait_);
            compare(window.renames, 0);
        }
        function test_singleClickOpens() {
            Settings.singleClick = true;
            files.select(0, 0);
            onName(0);
            wait(wait_);
            compare(window.renames, 0);
            compare(files.opened, 1);
        }
    }
}

import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Vergos.Pictures
import Vergos.UI as UI

// VERGOS Pictures: the library with its sidebar, one picture on black,
// its editor, and what is on a plugged in device.
UI.AppWindow {
    id: window
    mirrorPopups: rightToLeft

    // Set when the window is made: a list to show, a folder, a picture in
    // it, or a device to import from.
    property string kind: "all"
    property string folder
    property string picture
    property string importing
    // Opened on a picture from Files; closing the picture closes the window.
    property bool fromFiles: false

    // "library", "viewer", "editor" or "import"
    property string page: "library"
    readonly property bool narrow: width < Look.narrow
    // Which picture is open. Its place in the list can change under it.
    property string openPath
    property int openIndex: -1
    property bool wasFullScreen: false
    property var toastAction: null

    width: 1240
    height: 800
    minimumWidth: 500
    minimumHeight: 420
    title: page === "library" || page === "import" || viewer.shown.name.length === 0 ? qsTr("Pictures") : qsTr("%1 - Pictures").arg(viewer.shown.name)

    readonly property string heading: kind === "favourites" ? qsTr("Favourites") : kind === "folder" || kind === "files" ? window.folder.split("/").pop() : qsTr("All pictures")

    function say(text, action, run) {
        toastAction = run ?? null;
        toast.show(text, action ?? "");
    }
    function navigate(newKind, key) {
        if (newKind === "import") {
            importing = key;
            page = "import";
            return;
        }
        importing = "";
        if (page === "library" && kind === newKind && view.folder === key) {
            library.photos.toTop();
            return;
        }
        kind = newKind;
        folder = key;
        library.leaveSearch();
        page = "library";
        library.photos.toTop();
    }
    function show(index) {
        openIndex = index;
        openPath = view.at(index).path;
        page = "viewer";
        viewer.forceActiveFocus();
    }
    function closePicture() {
        if (fromFiles) {
            close();
            return;
        }
        if (visibility === Window.FullScreen) {
            leaveFullScreen();
        }
        page = "library";
        library.photos.goTo(openIndex);
        library.photos.forceActiveFocus();
    }
    function toggleFullScreen() {
        if (visibility === Window.FullScreen) {
            leaveFullScreen();
        } else {
            wasMaximised = visibility === Window.Maximized;
            showFullScreen();
        }
    }
    property bool wasMaximised: false
    function leaveFullScreen() {
        if (wasMaximised) {
            showMaximized();
        } else {
            showNormal();
        }
    }
    function startSlideshow(at) {
        if (view.count === 0) {
            return;
        }
        wasFullScreen = visibility === Window.FullScreen;
        if (!wasFullScreen) {
            wasMaximised = visibility === Window.Maximized;
            showFullScreen();
        }
        slideshow.visible = true;
        slideshow.start(Math.max(0, at));
    }
    function share(paths, item, x, y) {
        const targets = PicturesApp.shareTargets(paths);
        menu.entries = targets.length > 0 ? targets.map(target => ({ text: target.name, run: () => PicturesApp.share(target.row) }))
            : [{ text: qsTr("Add an email account or turn on Bluetooth to share from here"), enabled: false }];
        menu.popup(item, x ?? 0, y ?? item.height + 4);
    }
    function copyTo(paths) {
        copyDialog.paths = paths;
        copyDialog.open();
    }
    // The picture a menu or a key is about, or all the ticked ones when it
    // is one of them.
    function about(index) {
        return view.isSelected(index) ? view.selectedPaths() : [view.at(index).path];
    }
    function pictureMenu(paths, index, item, x, y) {
        const one = paths.length === 1;
        const photo = view.at(index);
        const entries = [];
        if (page === "library") {
            entries.push({ text: qsTr("Open"), icon: "pictures", enabled: one, run: () => show(index) });
            entries.push({ text: view.isSelected(index) ? qsTr("Unselect") : qsTr("Select"), icon: "check", run: () => view.toggle(index) });
            entries.push({ text: photo.favourite ? qsTr("Remove from favourites") : qsTr("Favourite"), icon: "star", run: () => PicturesApp.setFavourite(paths, !photo.favourite) });
            entries.push({ text: qsTr("Rotate"), icon: "refresh", run: () => PicturesApp.rotate(paths) });
            entries.push({ text: qsTr("Share"), icon: "share", run: () => Qt.callLater(share, paths, item, x, y) });
            entries.push({ separator: true });
        } else {
            entries.push({ text: visibility === Window.FullScreen ? qsTr("Leave full screen") : qsTr("Full screen"), icon: "fullscreen", shortcut: "F11", run: () => toggleFullScreen() });
            entries.push({ text: qsTr("Slideshow"), icon: "play", shortcut: "F5", run: () => startSlideshow(index) });
            entries.push({ separator: true });
        }
        entries.push({ text: qsTr("Copy"), icon: "copy", shortcut: "Ctrl+C", run: () => PicturesApp.copyToClipboard(paths) });
        entries.push({ text: qsTr("Copy to a folder"), icon: "folder", run: () => copyTo(paths) });
        entries.push({ text: qsTr("Resize"), icon: "resolution", enabled: one, run: () => resizeFor(photo) });
        entries.push({ text: qsTr("Print"), icon: "printer", shortcut: "Ctrl+P", run: () => PicturesApp.print(paths, window) });
        entries.push({ text: qsTr("Show in Files"), icon: "open-folder", enabled: one, run: () => PicturesApp.showInFiles(photo.path) });
        if (page === "library") {
            entries.push({ separator: true });
            entries.push({ text: qsTr("Move to the Recycle Bin"), icon: "delete", danger: true, run: () => PicturesApp.moveToBin(paths) });
        }
        menu.entries = entries;
        menu.popup(item, x, y);
    }
    property string resizing
    function resizeFor(photo) {
        resizing = photo.path;
        PicturesApp.askDetails(photo.path);
    }
    function bin(paths) {
        PicturesApp.moveToBin(paths);
    }

    Component.onCompleted: {
        view.also = picture;
        view.kind = Qt.binding(() => window.kind);
        view.folder = Qt.binding(() => window.folder);
        if (importing.length > 0) {
            page = "import";
        } else if (picture.length > 0) {
            openPath = picture;
            openIndex = view.indexOf(picture);
            page = "viewer";
            viewer.forceActiveFocus();
        } else {
            library.photos.forceActiveFocus();
        }
    }

    LibraryView {
        id: view
        onChanged: {
            if (window.page !== "viewer" && window.page !== "editor") {
                return;
            }
            const at = indexOf(window.openPath);
            if (at >= 0) {
                window.openIndex = at;
            } else if (count === 0) {
                // The last one went. An empty list still being read is not that.
                if (!busy) {
                    window.closePicture();
                }
            } else if (window.openIndex >= 0) {
                window.openIndex = Math.min(window.openIndex, count - 1);
                window.openPath = view.at(window.openIndex).path;
            }
        }
    }
    LibraryView {
        id: favourites
        kind: "favourites"
    }
    LibraryView {
        id: everything
        kind: "all"
    }

    Connections {
        target: PicturesApp
        enabled: window.active
        function onNote(text, undo) {
            window.say(text, undo ? qsTr("Undo") : "", undo ? () => PicturesApp.undoBin() : null);
        }
        function onDetailsReady(path, details) {
            if (window.resizing.length > 0 && path === window.resizing) {
                window.resizing = "";
                if (details.width) {
                    resizeDialog.ask(path, details.width, details.height);
                }
            }
        }
    }
    Connections {
        target: importPage.importer
        function onFinished(copied, failed, left, problem, paths) {
            if (copied > 0 && failed === 0 && left === 0) {
                window.say(qsTr("%n imported", "", copied), qsTr("Show"), () => {
                    window.navigate("folder", paths[0].substring(0, paths[0].lastIndexOf("/")));
                });
            } else if (failed > 0) {
                result.text = (copied > 0 ? (copied === 1 ? qsTr("1 was copied and checked.") : qsTr("%n were copied and checked.", "", copied)) + " " : "") + (failed === 1 ? qsTr("1 was not copied, and is still on the device.") : qsTr("%n were not copied, and are still on the device.", "", failed)) + (problem.length > 0 ? " " + problem : "");
                result.open();
            } else if (left > 0) {
                result.text = qsTr("All of them were copied and checked. %n couldn't be deleted from the device.", "", left);
                result.open();
            }
        }
    }
    Connections {
        target: PluggedIn
        function onChanged() {
            if (window.importing.length > 0 && !PluggedIn.device(window.importing).id && importPage.importer?.stage !== "copying") {
                window.navigate("all", "");
            }
        }
    }

    Shortcut {
        sequence: "F11"
        enabled: !slideshow.visible
        onActivated: window.toggleFullScreen()
    }
    Shortcut {
        sequence: "F5"
        enabled: !slideshow.visible && (window.page === "library" || window.page === "viewer")
        onActivated: window.startSlideshow(window.page === "viewer" ? window.openIndex : library.photos.current)
    }
    Shortcut {
        sequence: "Ctrl+F"
        enabled: window.page === "library"
        onActivated: library.openSearch()
    }
    Shortcut {
        sequence: "Ctrl+P"
        enabled: window.page === "viewer" || (window.page === "library" && (view.selectedCount > 0 || library.photos.current >= 0))
        onActivated: PicturesApp.print(window.page === "viewer" ? [window.openPath] : view.selectedCount > 0 ? view.selectedPaths() : [view.at(library.photos.current).path], window)
    }
    Shortcut {
        sequence: "Ctrl+C"
        enabled: window.page === "viewer" || (window.page === "library" && !(window.activeFocusItem instanceof TextInput) && (view.selectedCount > 0 || library.photos.current >= 0))
        onActivated: PicturesApp.copyToClipboard(window.page === "viewer" ? [window.openPath] : view.selectedCount > 0 ? view.selectedPaths() : [view.at(library.photos.current).path])
    }
    Shortcut {
        sequences: [StandardKey.Back]
        enabled: window.page === "viewer" && !window.fromFiles
        onActivated: window.closePicture()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: window.maximised ? 0 : 1
        spacing: 0

        UI.TitleBar {
            Layout.fillWidth: true
            visible: window.visibility !== Window.FullScreen
            frame: window.frame
            showTitle: false

            Row {
                anchors.left: parent.left
                anchors.leftMargin: -2
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10

                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20
                    height: 20
                    source: "qrc:/qt/qml/Vergos/Pictures/data/vergos-pictures.svg"
                    sourceSize.width: 40
                    sourceSize.height: 40
                }
                UI.Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Pictures")
                    size: 13.5
                    color: window.active ? UI.Style.ink : UI.Style.inkMuted
                }
            }
        }

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            LayoutMirroring.enabled: window.rightToLeft
            LayoutMirroring.childrenInherit: true

            RowLayout {
                anchors.fill: parent
                visible: window.page === "library" || window.page === "import"
                spacing: 0

                Sidebar {
                    Layout.fillHeight: true
                    Layout.preferredWidth: implicitWidth
                    compact: window.narrow
                    kind: window.page === "import" ? "import" : window.kind
                    key: window.page === "import" ? window.importing : window.folder
                    total: everything.count
                    favourites: favourites.count
                    onNavigate: (kind, key) => window.navigate(kind, key)
                    onAddFolder: addDialog.open()
                    onFolderMenu: (folder, row, x, y) => {
                        menu.entries = [
                            { text: qsTr("Show in Files"), icon: "open-folder", run: () => PicturesApp.showInFiles(folder.path) },
                            { text: qsTr("Remove from Pictures"), icon: "close", enabled: folder.own, run: () => {
                                if (window.folder === folder.path) {
                                    window.navigate("all", "");
                                }
                                Library.removeFolder(folder.path);
                            } }
                        ];
                        menu.popup(row, x, y);
                    }
                }
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    LibraryPage {
                        id: library
                        anchors.fill: parent
                        visible: window.page === "library"
                        source: view
                        heading: window.heading
                        narrow: window.narrow
                        onOpened: index => window.show(index)
                        onMenuRequested: (index, item, x, y) => window.pictureMenu(window.about(index), index, item, x, y)
                        onSlideshowRequested: window.startSlideshow(photos.current)
                        onShareRequested: (paths, item) => window.share(paths, item)
                        onCopyRequested: paths => window.copyTo(paths)
                        onBinRequested: paths => window.bin(paths)
                    }
                    ImportPage {
                        id: importPage
                        anchors.fill: parent
                        visible: window.page === "import"
                        narrow: window.narrow
                        importer: window.importing.length > 0 ? PicturesApp.importer(window.importing) : null
                        onFolderRequested: intoDialog.open()
                    }
                }
            }

            Viewer {
                id: viewer
                anchors.fill: parent
                visible: window.page === "viewer"
                source: view
                index: window.openIndex
                narrow: window.narrow
                canGoBack: !window.fromFiles
                onBack: {
                    if (window.visibility === Window.FullScreen) {
                        window.leaveFullScreen();
                    } else if (!window.fromFiles) {
                        window.closePicture();
                    }
                }
                onMoved: index => {
                    window.openIndex = index;
                    window.openPath = view.at(index).path;
                }
                onEditRequested: {
                    editor.path = window.openPath;
                    editor.name = viewer.shown.name;
                    window.page = "editor";
                    editor.forceActiveFocus();
                }
                onShareRequested: item => window.share([window.openPath], item)
                onMenuRequested: (item, x, y) => window.pictureMenu([window.openPath], window.openIndex, item, x, y)
                onBinRequested: window.bin([window.openPath])
            }

            EditView {
                id: editor
                anchors.fill: parent
                visible: window.page === "editor"
                narrow: window.narrow
                function done() {
                    path = "";
                    window.page = "viewer";
                    viewer.forceActiveFocus();
                }
                onClosed: done()
                onSaved: (path, copy) => {
                    if (copy) {
                        window.openPath = path;
                        const at = view.indexOf(path);
                        if (at >= 0) {
                            window.openIndex = at;
                        }
                    }
                    done();
                    window.say(copy ? qsTr("Saved as a copy") : qsTr("Saved"));
                }
                onFailed: message => window.say(message)
            }
        }
    }

    Slideshow {
        id: slideshow
        LayoutMirroring.enabled: window.rightToLeft
        LayoutMirroring.childrenInherit: true
        anchors.fill: parent
        visible: false
        z: 5
        source: view
        onClosed: {
            visible = false;
            if (!window.wasFullScreen) {
                window.leaveFullScreen();
            }
            if (window.page === "viewer") {
                window.openIndex = index;
                window.openPath = view.at(index).path;
                viewer.forceActiveFocus();
            } else {
                library.photos.goTo(index);
                library.photos.forceActiveFocus();
            }
        }
    }

    // Opened with a second picture dropped on it, or a folder.
    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: drop => {
            if (drop.hasUrls && drop.urls.length > 0) {
                PicturesApp.handle(["", drop.urls[0].toString()], "");
                drop.accept();
            }
        }
    }

    UI.Menu {
        id: menu
    }
    UI.Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: view.selectedCount > 0 || window.page === "viewer" ? 88 : 24
        z: 6
        onActionClicked: {
            const run = window.toastAction;
            window.toastAction = null;
            if (run) {
                run();
            }
        }
    }
    ResizeDialog {
        id: resizeDialog
    }
    UI.Dialog {
        id: result
        title: qsTr("The import didn't finish")
        severity: "warning"
        buttons: UI.Button {
            text: qsTr("OK")
            kind: "primary"
            onClicked: result.close()
        }
    }
    FolderDialog {
        id: addDialog
        title: qsTr("Add a folder")
        onAccepted: Library.addFolder(selectedFolder)
    }
    FolderDialog {
        id: copyDialog
        property var paths: []
        title: qsTr("Copy to")
        onAccepted: PicturesApp.copyTo(paths, selectedFolder)
    }
    FolderDialog {
        id: intoDialog
        title: qsTr("Import into")
        currentFolder: importPage.importer ? "file://" + importPage.importer.folder : ""
        onAccepted: importPage.importer.chooseFolder(selectedFolder)
    }
}

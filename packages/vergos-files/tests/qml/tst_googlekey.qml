import QtQuick
import QtTest
import Vergos.Files

// Connecting a Google Drive with a key of the person's own: which page comes
// when, and what goes to the helper. See run.sh.
Item {
    id: root
    width: 900
    height: 700

    readonly property string clientId: "123456789012-abcdefghijklmnop.apps.googleusercontent.com"
    readonly property string secret: "GOCSPX-abcdefghijkl"

    CloudDriveDialog {
        id: dialog
    }

    function boxes() {
        const found = [];
        const look = item => {
            if (item.visible && item.placeholderText !== undefined) {
                found.push(item);
            }
            for (const child of item.children) {
                look(child);
            }
        };
        look(dialog.contentItem);
        return found;
    }

    TestCase {
        name: "GoogleKey"
        when: windowShown

        function init() {
            CloudDrives.calls = [];
        }

        function cleanup() {
            dialog.close();
        }

        function last() {
            return CloudDrives.calls[CloudDrives.calls.length - 1].join(" ");
        }

        function test_firstTime() {
            dialog.show();
            dialog.start("drive");
            compare(last(), "add drive");
            CloudDrives.addProgress("key", "", "", "");
            compare(dialog.step, "why");
            dialog.askKey("");
            compare(dialog.step, "key");
            compare(root.boxes().length, 2);
            const [id, secret] = root.boxes();
            verify(!dialog.keyGiven);
            dialog.useKey();
            compare(last(), "add drive");
            id.text = " " + root.clientId + " ";
            verify(!dialog.keyGiven);
            secret.text = root.secret;
            verify(dialog.keyGiven);
            dialog.useKey();
            compare(CloudDrives.calls[CloudDrives.calls.length - 1][0], "addWithKey");
        }

        function test_wrongKeyKeepsWhatWasTyped() {
            dialog.show();
            dialog.start("drive");
            CloudDrives.addProgress("key", "", "", "");
            dialog.askKey("");
            const [id, secret] = root.boxes();
            id.text = root.clientId;
            secret.text = root.secret;
            dialog.useKey();
            CloudDrives.addProgress("key", "", "Not this one", "");
            compare(dialog.step, "key");
            compare(dialog.problem, "Not this one");
            compare(id.text, root.clientId);
            compare(secret.text, root.secret);
            // Cancelling and starting again doesn't keep a secret around.
            dialog.close();
            dialog.show();
            compare(secret.text, "");
        }

        function test_pastedFile() {
            dialog.show();
            dialog.start("drive");
            dialog.askKey("");
            dialog.takeBoth('{"installed":{"client_id":"' + root.clientId + '","project_id":"x","client_secret":"' + root.secret + '"}}');
            const [id, secret] = root.boxes();
            compare(id.text, root.clientId);
            compare(secret.text, root.secret);
        }

        function test_notAKey_data() {
            return [
                { tag: "other site", id: "123456789012-abc.example.com", secret: root.secret },
                { tag: "no secret", id: root.clientId, secret: "  " },
                { tag: "swapped", id: root.secret, secret: root.clientId }
            ];
        }

        function test_notAKey(data) {
            dialog.show();
            dialog.start("drive");
            dialog.askKey("");
            const [id, secret] = root.boxes();
            id.text = data.id;
            secret.text = data.secret;
            verify(!dialog.keyGiven);
        }

        function test_switching() {
            dialog.renew("cloud:gdrive");
            compare(dialog.step, "why");
            compare(CloudDrives.calls.length, 0);
            dialog.askKey("");
            const [id, secret] = root.boxes();
            id.text = root.clientId;
            secret.text = root.secret;
            dialog.useKey();
            compare(last(), "rekey cloud:gdrive " + root.clientId + " " + root.secret);
            CloudDrives.addProgress("failed", "", "Still uploading", "");
            compare(dialog.step, "key");
            // The next new drive isn't a switch any more.
            dialog.show();
            compare(dialog.renewing, "");
        }

        function test_othersNeverAskForAKey() {
            dialog.show();
            dialog.start("onedrive");
            compare(dialog.step, "signin");
            compare(last(), "add onedrive");
        }
    }
}

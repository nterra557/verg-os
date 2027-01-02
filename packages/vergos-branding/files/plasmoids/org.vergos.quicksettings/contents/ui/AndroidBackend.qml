import QtQuick
import org.vergos.shell as Vergos

// Optional Android apps (vergos-android). The tile is hidden when the
// package is not installed. Status is polled; turning on or off runs the
// same tool as Settings, which asks for the password and shows progress.
Item {
    id: android

    readonly property bool available: installed
    property bool installed: false
    property bool enabled: false
    property bool nvidia: false

    readonly property string statusCommand: "vergos-android status --json"

    Vergos.CommandSource {
        id: probe
        interval: 3000
        onNewData: (source, data) => {
            const text = String(data.stdout).trim();
            if (text.length === 0 || Number(data["exit code"]) !== 0) {
                android.installed = false;
                android.enabled = false;
                return;
            }
            try {
                const status = JSON.parse(text);
                android.installed = true;
                android.enabled = status.enabled === true;
                android.nvidia = status.nvidia === true;
            } catch (e) {
                android.installed = false;
            }
        }
    }

    Vergos.CommandSource {
        id: action
        interval: 0
        onNewData: (source, data) => {
            disconnectSource(source);
            probe.connectSource(android.statusCommand);
        }
    }

    Component.onCompleted: {
        probe.connectSource(statusCommand);
    }

    function toggle(): void {
        android.enabled = !android.enabled;
        action.connectSource("vergos-android toggle --gui");
    }
}

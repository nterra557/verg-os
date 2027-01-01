import QtQuick
import Vergos.Files

// OneDrive's, Google Drive's, Dropbox's or Nextcloud's logo, whole and in its own
// colours, fitted into the size given.
Image {
    property string service

    source: service.length > 0 ? CloudDrives.logo(service) : ""
    sourceSize: Qt.size(width, height)
    fillMode: Image.PreserveAspectFit
    Accessible.ignored: true
}

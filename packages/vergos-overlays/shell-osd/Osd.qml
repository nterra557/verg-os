// Plasma 6.3 loads the on-screen display only from the shell package, not
// from the look-and-feel package, so this stands in for the shell's own
// Osd.qml (diverted by vergos-overlays' preinst) and loads the VERGOS one.
import QtQuick
import "file:///usr/share/plasma/look-and-feel/org.vergos.desktop/contents/osd" as Vergos

Vergos.Osd {}

import org.vergos.shell as Vergos

// Says when any desktop's layout changes, which KWin's QML has no way to
// hear from D-Bus by itself. On its own and loaded by file name, so without
// vergos-shell the snap layouts still work.
Vergos.ArrangedWindows {}

#pragma once

class QQmlEngine;

// Starting and stopping the widgets inside an engine, shared by
// vergos-edgewidgets on its own and vergos-session's edgewidgets part.
namespace EdgeCore
{
// Takes org.vergos.EdgeWidgets and shows the stacks; false if another
// copy holds the name or the QML fails to load.
__attribute__((visibility("default"))) bool start(QQmlEngine *engine);
__attribute__((visibility("default"))) void stop();
__attribute__((visibility("default"))) bool running();
}

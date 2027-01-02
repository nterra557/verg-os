// Copyright 2026 Wild OS contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "openingplan.h"

#include "input/ControllerInput.h"

#include <QDir>
#include <QFile>
#include <QKeyEvent>
#include <QQuickWindow>
#include <rhi/qrhi.h>

OpeningPlan::OpeningPlan(const QString& folder, const QString& session, QObject* parent)
    : QObject(parent),
      m_softwareDrawing(QQuickWindow::graphicsApi() == QSGRendererInterface::Software) {
  if (folder.isEmpty()) return;
  // The folder can outlive the sign-in, so the file says which one it is from.
  QDir().mkpath(folder);
  QFile file(folder + QStringLiteral("/opened"));
  const QByteArray current = session.toUtf8() + '\n';
  m_first = !file.open(QIODevice::ReadOnly) || file.readAll() != current;
  file.close();
  if (m_first && file.open(QIODevice::WriteOnly)) file.write(current);
}

bool OpeningPlan::isSoftware(const QByteArray& device) {
  const QByteArray name = device.toLower();
  return name.contains("llvmpipe") || name.contains("softpipe") || name.contains("swrast") ||
         name.contains("lavapipe") || name.contains("swiftshader");
}

void OpeningPlan::setSoftwareDrawing() {
  if (m_softwareDrawing) return;
  m_softwareDrawing = true;
  emit softwareDrawingChanged();
}

void OpeningPlan::setCardDrawing() {
  if (m_cardDrawing) return;
  m_cardDrawing = true;
  emit cardDrawingChanged();
}

void OpeningPlan::setPlaying(bool playing) {
  if (m_playing == playing) return;
  m_playing = playing;
  if (m_controller != nullptr) m_controller->setHeldBack(playing);
  emit playingChanged();
}

void OpeningPlan::watch(QQuickWindow* window, ControllerInput* controller) {
  m_controller = controller;
  controller->setHeldBack(m_playing);
  connect(controller, &ControllerInput::heldBackPress, this, &OpeningPlan::pressed);
  window->installEventFilter(this);
  // Qt falls back to this by itself, as late as when the window is made, and never says so.
  if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software)
    setSoftwareDrawing();
  // Which graphics card draws the window is known only on the thread that draws it.
  const auto ask = [this, window] {
    const QRhi* rhi = window->rhi();
    const bool software = rhi == nullptr ||
                          rhi->driverInfo().deviceType == QRhiDriverInfo::CpuDevice ||
                          isSoftware(rhi->driverInfo().deviceName);
    QMetaObject::invokeMethod(
        this, software ? &OpeningPlan::setSoftwareDrawing : &OpeningPlan::setCardDrawing,
        Qt::QueuedConnection);
  };
  connect(window, &QQuickWindow::sceneGraphInitialized, this, ask, Qt::DirectConnection);
}

bool OpeningPlan::keepKey(QEvent* event) {
  const auto* key = static_cast<QKeyEvent*>(event);
  if (event->type() == QEvent::KeyRelease && !key->isAutoRepeat()) return m_down.remove(key->key());
  if (m_playing) {
    if (event->type() == QEvent::KeyPress && !key->isAutoRepeat()) {
      m_down.insert(key->key());
      emit pressed();
    }
    return true;
  }
  if (!key->isAutoRepeat()) {
    m_down.remove(key->key());
    return false;
  }
  return m_down.contains(key->key());
}

bool OpeningPlan::eventFilter(QObject* watched, QEvent* event) {
  switch (event->type()) {
  case QEvent::ShortcutOverride:
  case QEvent::KeyPress:
  case QEvent::KeyRelease:
    if (!keepKey(event)) break;
    event->accept();
    return true;
  case QEvent::FocusOut:
    // Let go of in another window, which this one is not told about.
    m_down.clear();
    break;
  default:
    break;
  }
  return QObject::eventFilter(watched, event);
}

// Copyright 2026 Wild OS contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QSet>

class ControllerInput;
class QQuickWindow;

// Which opening Games plays, and what keeps presses made during it from reaching Games.
class OpeningPlan final : public QObject {
  Q_OBJECT
  // Whether this is the first time Games opens since signing in.
  Q_PROPERTY(bool first READ first CONSTANT)
  // Set while the opening is on screen.
  Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY playingChanged)
  // Drawn by the processor, which this is too much for.
  Q_PROPERTY(bool softwareDrawing READ softwareDrawing NOTIFY softwareDrawingChanged)
  // Known to be drawn by a graphics card. Neither is set until the window has been drawn once.
  Q_PROPERTY(bool cardDrawing READ cardDrawing NOTIFY cardDrawingChanged)

public:
  // The folder is one that is emptied when the PC restarts.
  explicit OpeningPlan(const QString& folder, const QString& session, QObject* parent = nullptr);

  [[nodiscard]] bool first() const { return m_first; }
  [[nodiscard]] bool playing() const { return m_playing; }
  void setPlaying(bool playing);
  [[nodiscard]] bool softwareDrawing() const { return m_softwareDrawing; }
  [[nodiscard]] bool cardDrawing() const { return m_cardDrawing; }
  void watch(QQuickWindow* window, ControllerInput* controller);

  [[nodiscard]] static bool isSoftware(const QByteArray& device);

  bool eventFilter(QObject* watched, QEvent* event) override;

signals:
  void playingChanged();
  void softwareDrawingChanged();
  void cardDrawingChanged();
  void pressed();

private:
  void setSoftwareDrawing();
  void setCardDrawing();
  [[nodiscard]] bool keepKey(QEvent* event);

  ControllerInput* m_controller = nullptr;
  bool m_first = false;
  bool m_playing = false;
  bool m_softwareDrawing = false;
  bool m_cardDrawing = false;
  // Keys that went down during the opening. A held one repeats until it is let go.
  QSet<int> m_down;
};

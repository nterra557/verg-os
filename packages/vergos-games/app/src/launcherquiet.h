#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>

// Keeps Steam's and Battle.net's own windows down while they start a game for us. Steam opens
// its whole main window even when it was asked to stay silent. That window has the progress
// when shaders take a while to prepare, and it asks about cloud saves, licences and errors, so
// it comes back for those. Battle.net always opens its window and says nothing about what it is
// doing, so it comes back when no game has opened a while after.
class LauncherQuiet final : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.vergos.games.LauncherQuiet")

public:
  enum class Step { Unknown, Working, Passing, Preparing, NeedsAnswer, Started, Failed };

  explicit LauncherQuiet(QObject* parent = nullptr);
  ~LauncherQuiet() override;

  void begin(const QString& source, const QString& id);
  // What a line of Steam's console log says about the start of this game.
  [[nodiscard]] static Step stepOf(const QString& line, const QString& appId);

public slots:
  // Called by the script in KWin with a window it put down.
  Q_SCRIPTABLE void putDown(const QString& window);
  // Called by it when a game started by Battle.net has a window.
  Q_SCRIPTABLE void gameOpened();

private:
  void look();
  void lookAtSteam();
  void showProgress();
  void bringBack();
  void finish();
  void end();
  bool load(const QString& name, const QString& script);
  void unload(const QString& name);

  QString m_appId, m_log;
  qint64 m_read = 0;
  QByteArray m_rest;
  QStringList m_windows;
  QTimer m_timer, m_settle;
  QElapsedTimer m_since, m_passing, m_down;
  bool m_active = false, m_steam = false, m_heard = false, m_registered = false,
       m_preparing = false, m_shown = false;
};

#include "launcherquiet.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
constexpr int kLookMs = 100;
// Steam says that it has the game well before this, unless it is updating or signed out.
constexpr int kHeardWithinMs = 10000;
// Steam answers this step by itself at once when it has nothing to show.
constexpr int kPassingMs = 1500;
// The window has nothing left to say, and the game has had time to come to the front.
constexpr int kSettleMs = 3000;
constexpr int kLongestMs = 30 * 60 * 1000;
// Battle.net has signed in and opened the game well before this, unless it wants something.
constexpr int kGameWithinMs = 30000;
// Past this, a Battle.net window is one somebody opened themselves.
constexpr int kOpensWithinMs = 2 * 60 * 1000;

const QString kPath = QStringLiteral("/org/vergos/games/LauncherQuiet");

// Games run by Steam have classes of their own, such as steam_app_570.
const QString kIsSteam = QStringLiteral(R"(
function isLauncher(w) {
    const c = String(w.resourceClass).toLowerCase();
    return c === "steam" || c === "steamwebhelper";
}
function isGame(w) {
    return false;
}
)");

// Proton gives Battle.net and its games the same class, so the title tells them apart. The
// window for signing in is called Battle.net Login and stays up.
const QString kIsBattleNet = QStringLiteral(R"(
function isWindows(w) {
    const c = String(w.resourceClass).toLowerCase();
    return c.endsWith(".exe") || c.startsWith("steam_app_");
}
function isLauncher(w) {
    return isWindows(w) && w.caption === "Battle.net";
}
function isGame(w) {
    const c = String(w.resourceClass).toLowerCase();
    return isWindows(w) && w.normalWindow && w.caption !== "" && !w.caption.includes("Battle.net") &&
        !c.includes("battle.net") && c !== "agent.exe";
}
)");

const QString kPutDown = QStringLiteral(R"(
const own = workspace.windowList();
const seen = [];
function say(...what) {
    callDBus("%1", "%2", "org.vergos.games.LauncherQuiet", ...what);
}
function look(w) {
    if (isGame(w)) {
        say("gameOpened");
    }
    if (!isLauncher(w) || seen.includes(w) || !w.minimizable || w.minimized) {
        return;
    }
    seen.push(w);
    w.minimized = true;
    // Steam brings its windows back itself right after they open. Later than that it is
    // somebody opening the window, and then it stays.
    let since = Date.now();
    let left = 10;
    w.minimizedChanged.connect(() => {
        if (w.minimized || left === 0 || Date.now() - since > 2000) {
            left = w.minimized ? left : 0;
            return;
        }
        left--;
        // KWin is still activating the window at this point.
        const again = new QTimer();
        again.singleShot = true;
        again.timeout.connect(() => {
            since = Date.now();
            w.minimized = true;
        });
        again.start(0);
    });
    // Games can have been killed, and then nobody else would bring this window back.
    let heard = false;
    say("putDown", String(w.internalId), () => { heard = true; });
    const wait = new QTimer();
    wait.singleShot = true;
    wait.timeout.connect(() => {
        if (!heard) {
            left = 0;
            w.minimized = false;
        }
    });
    wait.start(2000);
}
workspace.windowAdded.connect(w => {
    if (!w || own.includes(w)) {
        return;
    }
    look(w);
    // Some windows get their title after they open.
    w.captionChanged.connect(() => look(w));
});
)");

const QString kBringBack = QStringLiteral(R"(
const ids = %1;
for (const w of workspace.windowList()) {
    if (ids.includes(String(w.internalId)) && w.minimized) {
        w.minimized = false;
        workspace.activeWindow = w;
    }
}
)");

// Closing Steam's window sends it back to the tray, where a silent start leaves it.
// %2 says whether a window we showed goes too.
const QString kSendAway = QStringLiteral(R"(
const ids = %1;
for (const w of workspace.windowList()) {
    if (ids.includes(String(w.internalId)) && (w.minimized || %2)) {
        w.closeWindow();
    }
}
)");

QDBusMessage scripting(const QString& method, const QVariantList& arguments) {
  QDBusMessage call = QDBusMessage::createMethodCall(
      QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
      QStringLiteral("org.kde.kwin.Scripting"), method);
  call.setArguments(arguments);
  return call;
}

QString idList(const QStringList& ids) {
  return QString::fromUtf8(
      QJsonDocument(QJsonArray::fromStringList(ids)).toJson(QJsonDocument::Compact));
}

QString pluginName(const QString& name) {
  return QStringLiteral("vergos-games-%1-%2").arg(name).arg(QCoreApplication::applicationPid());
}

QString scriptFile(const QString& name) {
  return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QLatin1Char('/') +
         pluginName(name) + QStringLiteral(".js");
}

QString consoleLog() {
  const QStringList places{
      QDir::homePath() + QStringLiteral("/.steam/steam/logs/console_log.txt"),
      QDir::homePath() + QStringLiteral("/.local/share/Steam/logs/console_log.txt"),
      QDir::homePath() + QStringLiteral("/.var/app/com.valvesoftware.Steam/.local/share/Steam/"
                                        "logs/console_log.txt")};
  for (const QString& place : places)
    if (QFileInfo::exists(place)) return place;
  return places.first();
}
}  // namespace

LauncherQuiet::LauncherQuiet(QObject* parent) : QObject(parent) {
  m_timer.setInterval(kLookMs);
  connect(&m_timer, &QTimer::timeout, this, &LauncherQuiet::look);
  m_settle.setInterval(kSettleMs);
  m_settle.setSingleShot(true);
  connect(&m_settle, &QTimer::timeout, this, &LauncherQuiet::finish);
}

// Nobody would be left to bring a window back.
LauncherQuiet::~LauncherQuiet() {
  if (m_active) bringBack();
}

void LauncherQuiet::begin(const QString& source, const QString& id) {
  if (m_active) finish();
  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) return;
  if (!m_registered)
    m_registered = bus.registerObject(kPath, this, QDBusConnection::ExportScriptableSlots);
  if (!m_registered) return;
  const bool steam = source == QLatin1String("Steam");
  if (!load(QStringLiteral("quiet"), (steam ? kIsSteam : kIsBattleNet) + kPutDown.arg(bus.baseService(), kPath))) return;
  m_steam = steam;
  m_appId = id;
  m_log = consoleLog();
  m_read = QFileInfo(m_log).size();
  m_rest.clear();
  m_windows.clear();
  m_heard = false;
  m_preparing = false;
  m_shown = false;
  m_passing.invalidate();
  m_down.invalidate();
  m_since.start();
  m_active = true;
  m_timer.start();
}

LauncherQuiet::Step LauncherQuiet::stepOf(const QString& line, const QString& appId) {
  if (line.contains(QStringLiteral("ExecuteSteamURL: \"steam://rungameid/%1\"").arg(appId)))
    return Step::Working;
  if (!line.contains(QStringLiteral("GameAction [AppID %1,").arg(appId))) return Step::Unknown;
  if (line.contains(QLatin1String(" LaunchApp failed with ")) ||
      line.contains(QLatin1String(" LaunchApp changed task to Failed ")))
    return Step::Failed;
  if (line.contains(QLatin1String(" LaunchApp changed task to Completed "))) return Step::Started;
  static const QString waiting = QStringLiteral(" LaunchApp waiting for user response to ");
  const qsizetype at = line.indexOf(waiting);
  if (at < 0) return Step::Working;
  const QString task = line.mid(at + waiting.size()).section(QLatin1Char(' '), 0, 0);
  if (task == QLatin1String("ShowInterstitials")) return Step::Passing;
  if (task == QLatin1String("ProcessingShaderCache")) return Step::Preparing;
  if (task == QLatin1String("CreatingProcess")) return Step::Working;
  return Step::NeedsAnswer;
}

void LauncherQuiet::putDown(const QString& window) {
  if (!m_active) {
    // Put down in the moment before the script was gone.
    load(QStringLiteral("back"), kBringBack.arg(idList({window})));
    return;
  }
  if (m_windows.contains(window)) return;
  m_windows.append(window);
  m_down.start();
}

// Battle.net's window stays down: closing it can end the program, and the game with it.
void LauncherQuiet::gameOpened() {
  if (m_active && !m_steam) end();
}

void LauncherQuiet::look() {
  if (m_steam)
    lookAtSteam();
  else if (m_down.isValid() ? m_down.hasExpired(kGameWithinMs) : m_since.hasExpired(kOpensWithinMs))
    bringBack();
}

void LauncherQuiet::lookAtSteam() {
  QFile log(m_log);
  if (log.open(QIODevice::ReadOnly)) {
    // Steam starts the file again when it has grown long.
    if (log.size() < m_read) {
      m_read = 0;
      m_rest.clear();
    }
    log.seek(m_read);
    const QByteArray fresh = log.readAll();
    m_read += fresh.size();
    m_rest += fresh;
  }
  for (qsizetype end = m_rest.indexOf('\n'); end >= 0; end = m_rest.indexOf('\n')) {
    const Step step = stepOf(QString::fromUtf8(m_rest.first(end)), m_appId);
    m_rest.remove(0, end + 1);
    if (step == Step::Unknown) continue;
    m_heard = true;
    m_passing.invalidate();
    m_preparing = step == Step::Preparing;
    if (step == Step::Passing || m_preparing) m_passing.start();
    if (step == Step::NeedsAnswer || step == Step::Failed) {
      bringBack();
      return;
    }
    if (step == Step::Started) {
      m_timer.stop();
      m_settle.start();
      return;
    }
  }
  if (m_preparing && m_passing.isValid() && m_passing.hasExpired(kPassingMs)) {
    m_passing.invalidate();
    showProgress();
  }
  if ((!m_heard && m_since.hasExpired(kHeardWithinMs)) || m_since.hasExpired(kLongestMs) ||
      (m_passing.isValid() && m_passing.hasExpired(kPassingMs)))
    bringBack();
}

// Preparing shaders can take minutes, and Steam's window has the progress and the Skip button.
void LauncherQuiet::showProgress() {
  if (m_shown) return;
  m_shown = true;
  unload(QStringLiteral("quiet"));
  if (!m_windows.isEmpty()) load(QStringLiteral("back"), kBringBack.arg(idList(m_windows)));
}

void LauncherQuiet::bringBack() {
  end();
  if (!m_windows.isEmpty()) load(QStringLiteral("back"), kBringBack.arg(idList(m_windows)));
}

void LauncherQuiet::finish() {
  end();
  if (!m_windows.isEmpty()) load(QStringLiteral("away"), kSendAway.arg(idList(m_windows), m_shown ? QStringLiteral("true") : QStringLiteral("false")));
}

void LauncherQuiet::end() {
  m_active = false;
  m_timer.stop();
  m_settle.stop();
  unload(QStringLiteral("quiet"));
}

bool LauncherQuiet::load(const QString& name, const QString& script) {
  QSaveFile file(scriptFile(name));
  if (!file.open(QIODevice::WriteOnly)) return false;
  file.write(script.toUtf8());
  if (!file.commit()) return false;
  QDBusConnection bus = QDBusConnection::sessionBus();
  bus.asyncCall(scripting(QStringLiteral("unloadScript"), {pluginName(name)}));
  // Waited for, briefly: Steam's window can come up a moment after this.
  const QDBusMessage reply = bus.call(
      scripting(QStringLiteral("loadScript"), {scriptFile(name), pluginName(name)}), QDBus::Block,
      500);
  const int id = reply.arguments().value(0, -1).toInt();
  if (reply.type() != QDBusMessage::ReplyMessage || id < 0) return false;
  bus.call(QDBusMessage::createMethodCall(
               QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting/Script%1").arg(id),
               QStringLiteral("org.kde.kwin.Script"), QStringLiteral("run")),
           QDBus::Block, 500);
  // These act once. The other one stays until Steam is done.
  if (name != QLatin1String("quiet")) unload(name);
  return true;
}

void LauncherQuiet::unload(const QString& name) {
  QDBusConnection::sessionBus().call(
      scripting(QStringLiteral("unloadScript"), {pluginName(name)}), QDBus::Block, 500);
  QFile::remove(scriptFile(name));
}

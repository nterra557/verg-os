#include "guides.h"

#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

namespace
{
QString readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// Only the lines between the "---" at the top.
Markdown::Front readFront(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QByteArray top = file.readLine();
    if (top.trimmed() == "---") {
        while (!file.atEnd()) {
            const QByteArray line = file.readLine();
            top += line;
            if (line.trimmed() == "---") {
                break;
            }
        }
    }
    return Markdown::front(QString::fromUtf8(top));
}

// The first sentence of an article's description, without its full stop.
QString firstSentence(const QString &text)
{
    static const QRegularExpression end(QStringLiteral("([.!?])\\s|[。！？।]"));
    const auto m = end.match(text);
    QString out = m.hasMatch() ? text.left(m.capturedStart() + (m.captured() == QStringLiteral("？") || m.captured(1) == QLatin1String("?") ? 1 : 0)) : text;
    out = out.trimmed();
    if (out.endsWith(u'.')) {
        out.chop(1);
    }
    return out;
}

bool isRightToLeft(const QString &folder)
{
    return QLocale(folder.isEmpty() ? QStringLiteral("en") : folder).textDirection() == Qt::RightToLeft;
}
}

Guides::Guides(QObject *parent)
    : QObject(parent)
    , m_root(data() + QStringLiteral("/guides"))
{
    choose(QLocale().uiLanguages());
}

Guides::Guides(const QString &root, const QStringList &languages)
    : m_root(root)
{
    choose(languages);
}

Guides *Guides::instance()
{
    static Guides *guides = new Guides(QCoreApplication::instance());
    return guides;
}

Guides *Guides::create(QQmlEngine *, QJSEngine *)
{
    QQmlEngine::setObjectOwnership(instance(), QQmlEngine::CppOwnership);
    return instance();
}

QString Guides::data()
{
    const QString other = qEnvironmentVariable("VERGOS_HELP_DATA");
    return other.isEmpty() ? QStringLiteral("/usr/share/vergos-help") : other;
}

const QStringList &Guides::subjectIds()
{
    static const QStringList ids{QStringLiteral("getting-started"), QStringLiteral("using"),   QStringLiteral("apps"),
                                 QStringLiteral("windows-mode"),    QStringLiteral("security"), QStringLiteral("updates"),
                                 QStringLiteral("troubleshooting"), QStringLiteral("install")};
    return ids;
}

void Guides::choose(const QStringList &languages)
{
    // Everything beside the subjects is a language.
    const QStringList found = QDir(m_root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &name : found) {
        if (!subjectIds().contains(name)) {
            m_folders << name;
        }
    }
    for (const QString &language : languages) {
        // "pt-BR", "zh-Hant-HK", "de_AT" to the folders' names. The apps are
        // written in English, so English listed first ends the search.
        QStringList parts = language.toLower().replace(u'_', u'-').split(u'-', Qt::SkipEmptyParts);
        if (parts.isEmpty() || parts.first() == QLatin1String("en") || parts.first() == QLatin1String("c")) {
            return;
        }
        QStringList tries;
        if (parts.first() == QLatin1String("zh")) {
            const bool traditional = parts.contains(QLatin1String("hant")) || parts.contains(QLatin1String("tw")) || parts.contains(QLatin1String("hk"))
                || parts.contains(QLatin1String("mo"));
            tries << (traditional ? QStringLiteral("zh-tw") : QStringLiteral("zh-cn"));
        } else {
            if (parts.size() > 1) {
                tries << parts.first() + u'-' + parts.last();
            }
            tries << parts.first();
        }
        for (const QString &folder : std::as_const(tries)) {
            if (m_folders.contains(folder)) {
                m_folder = folder;
                return;
            }
        }
    }
}

Guides::File Guides::file(const QString &article) const
{
    // Nothing outside the guides' own folder can be named.
    static const QRegularExpression name(QStringLiteral("^[a-z0-9-]+(?:/[a-z0-9-]+)+$"));
    if (!name.match(article).hasMatch() || !subjectIds().contains(article.section(u'/', 0, 0))) {
        return {};
    }
    QStringList folders;
    if (!m_folder.isEmpty()) {
        folders << m_folder;
    }
    folders << QString();
    for (const QString &folder : std::as_const(folders)) {
        for (const auto &ending : {QLatin1String(".md"), QLatin1String(".mdx")}) {
            const QString path = m_root + u'/' + (folder.isEmpty() ? QString() : folder + u'/') + article + ending;
            if (QFile::exists(path)) {
                return {path, folder};
            }
        }
    }
    return {};
}

bool Guides::exists(const QString &article) const
{
    return !file(article).path.isEmpty();
}

QStringList Guides::names(const QString &subject) const
{
    QStringList out;
    if (!subjectIds().contains(subject)) {
        return out;
    }
    const QStringList files = QDir(m_root + u'/' + subject).entryList({QStringLiteral("*.md"), QStringLiteral("*.mdx")}, QDir::Files, QDir::Name);
    for (const QString &name : files) {
        out << subject + u'/' + name.section(u'.', 0, 0);
    }
    return out;
}

QString Guides::title(const QString &article) const
{
    const File f = file(article);
    return f.path.isEmpty() ? QString() : readFront(f.path).title;
}

QVariantList Guides::articles(const QString &subject) const
{
    struct Entry {
        QString article;
        Markdown::Front front;
    };
    QList<Entry> entries;
    for (const QString &article : names(subject)) {
        entries << Entry{article, readFront(file(article).path)};
    }
    // By sidebar.order, then by name; those without an order come last.
    std::stable_sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) {
        if (a.front.ordered != b.front.ordered) {
            return a.front.ordered;
        }
        return a.front.order < b.front.order;
    });
    QVariantList out;
    for (const Entry &e : std::as_const(entries)) {
        out << QVariantMap{{QStringLiteral("article"), e.article},
                           {QStringLiteral("title"), e.front.title},
                           {QStringLiteral("summary"), firstSentence(e.front.description)}};
    }
    return out;
}

QVariantMap Guides::address(const QString &text) const
{
    QString path = text.trimmed();
    QVariantMap out{{QStringLiteral("article"), QString()}, {QStringLiteral("anchor"), QString()}, {QStringLiteral("known"), false}};
    static const QRegularExpression site(QStringLiteral("^(?:https?:)?//help\\.vergos\\.io(?=[/?#]|$)"), QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression scheme(QStringLiteral("^[a-z][a-z0-9+.-]*:"), QRegularExpression::CaseInsensitiveOption);
    path.remove(site);
    if (scheme.match(path).hasMatch() || path.startsWith(QLatin1String("//"))) {
        return out;
    }
    const QString anchor = QUrl::fromPercentEncoding(path.section(u'#', 1).toUtf8());
    path = path.section(u'#', 0, 0).section(u'?', 0, 0);
    QStringList parts = path.split(u'/', Qt::SkipEmptyParts);
    if (!parts.isEmpty() && m_folders.contains(parts.first().toLower())) {
        parts.removeFirst();
    }
    if (!parts.isEmpty()) {
        static const QRegularExpression ending(QStringLiteral("\\.(?:mdx?|html)$"));
        parts.last().remove(ending);
        if (parts.last() == QLatin1String("index")) {
            parts.removeLast();
        }
    }
    const QString article = parts.join(u'/').toLower();
    if (article.isEmpty() || subjectIds().contains(article) || exists(article)) {
        out[QStringLiteral("article")] = article;
        out[QStringLiteral("anchor")] = anchor;
        out[QStringLiteral("known")] = true;
    }
    return out;
}

QVariantMap Guides::open(const QString &article) const
{
    const File f = file(article);
    if (f.path.isEmpty()) {
        return {};
    }
    QString body;
    const Markdown::Front front = Markdown::front(readAll(f.path), &body);
    return {{QStringLiteral("article"), article},
            {QStringLiteral("title"), front.title},
            {QStringLiteral("subject"), article.section(u'/', 0, 0)},
            {QStringLiteral("rightToLeft"), isRightToLeft(f.folder)},
            {QStringLiteral("content"), QVariant::fromValue(Markdown::parse(body))}};
}

QString Guides::heading(const QString &article, const QString &anchor) const
{
    if (anchor.isEmpty()) {
        return {};
    }
    const auto sectionsOf = [&](const QString &path) {
        QString body;
        Markdown::front(readAll(path), &body);
        return Markdown::sections(Markdown::parse(body));
    };
    const File shown = file(article);
    const auto here = sectionsOf(shown.path);
    for (const Markdown::Section &s : here) {
        if (s.anchor == anchor) {
            return anchor;
        }
    }
    QStringList others{QString()};
    others << m_folders;
    for (const QString &folder : std::as_const(others)) {
        const auto there = sectionsOf(m_root + u'/' + (folder.isEmpty() ? QString() : folder + u'/') + article + QStringLiteral(".md"));
        if (there.size() != here.size()) {
            continue;
        }
        for (qsizetype i = 0; i < there.size(); ++i) {
            if (there.at(i).anchor == anchor) {
                return here.at(i).anchor;
            }
        }
    }
    return {};
}

QVariant Guides::content(const QString &markdown) const
{
    return QVariant::fromValue(Markdown::parse(markdown));
}

bool Guides::windowRightToLeft() const
{
    return QLocale(QLocale().uiLanguages().value(0)).textDirection() == Qt::RightToLeft;
}

bool Guides::rightToLeft() const
{
    return isRightToLeft(m_folder);
}

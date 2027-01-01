#include "pictures.h"

#include "source.h"

#include <QBuffer>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QImageReader>
#include <QPainter>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace
{
class Response : public QQuickImageResponse
{
public:
    Response(const QStringList &ids, const QSize &wanted)
        : m_wanted(wanted)
        , m_round(ids.value(3) == "round"_L1)
    {
        const Source &source = sourceOf(ids.value(0));
        QDBusMessage call = QDBusMessage::createMethodCall(source.service, source.path, source.interface, u"Attachment"_s);
        call.setArguments({ids.value(0), ids.value(1), ids.value(2)});
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 70000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *done) {
            const QDBusPendingReply<QByteArray> reply = *done;
            if (reply.isValid()) {
                read(reply.value());
                if (m_round) {
                    m_image = rounded(m_image);
                }
            }
            Q_EMIT finished();
        });
    }

    QQuickTextureFactory *textureFactory() const override { return QQuickTextureFactory::textureFactoryForImage(m_image); }
    QString errorString() const override { return m_image.isNull() ? u"No picture"_s : QString(); }

private:
    void read(QByteArray data)
    {
        QBuffer buffer(&data);
        QImageReader reader(&buffer);
        reader.setAutoTransform(true);
        // Large enough to fill what was asked for, no larger.
        const QSize size = reader.size();
        if (size.isValid() && m_wanted.isValid() && !m_wanted.isEmpty()) {
            QSize box = m_wanted;
            if (reader.transformation() & QImageIOHandler::TransformationRotate90) {
                box.transpose();
            }
            const QSize fitted = size.scaled(box, Qt::KeepAspectRatioByExpanding);
            if (fitted.width() < size.width()) {
                reader.setScaledSize(fitted);
            }
        }
        m_image = reader.read();
    }

    // For the round pictures of people, of which a list has many.
    static QImage rounded(const QImage &from)
    {
        if (from.isNull()) {
            return from;
        }
        const int side = std::min(from.width(), from.height());
        QImage out(side, side, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        QPainter painter(&out);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        QBrush brush(from);
        brush.setTransform(QTransform::fromTranslate((side - from.width()) / 2., (side - from.height()) / 2.));
        painter.setBrush(brush);
        painter.drawEllipse(0, 0, side, side);
        return out;
    }

    QSize m_wanted;
    bool m_round;
    QImage m_image;
};
}

QQuickImageResponse *Pictures::requestImageResponse(const QString &id, const QSize &wanted)
{
    QStringList ids;
    for (const QString &part : id.split(u'/')) {
        ids.append(QUrl::fromPercentEncoding(part.toUtf8()));
    }
    return new Response(ids, wanted);
}

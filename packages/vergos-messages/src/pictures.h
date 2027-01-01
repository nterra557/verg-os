#pragma once

#include <QQuickAsyncImageProvider>

// image://phone/<conversation>/<message>/<part>: a picture from a text, in
// full. vergos-link has it, or fetches it from the phone.
class Pictures : public QQuickAsyncImageProvider
{
public:
    QQuickImageResponse *requestImageResponse(const QString &id, const QSize &wanted) override;
};

#include "engine.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QSocketNotifier>

#include <cstdio>
#include <unistd.h>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationVersion(QStringLiteral(VERGOS_TELEGRAM_VERSION));

    Engine engine([](const QJsonObject &event) {
        const QByteArray line = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
        std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
        std::fflush(stdout);
    });
    // TDLib's receiving thread never returns, so there is nothing to join.
    const auto leave = [&engine] {
        engine.close([] { ::_exit(0); });
    };

    QByteArray pending;
    QSocketNotifier input(STDIN_FILENO, QSocketNotifier::Read);
    QObject::connect(&input, &QSocketNotifier::activated, &engine, [&] {
        char buffer[65536];
        const ssize_t got = ::read(STDIN_FILENO, buffer, sizeof buffer);
        if (got <= 0) {
            // Messages has gone, and with it who this was for.
            input.setEnabled(false);
            leave();
            return;
        }
        pending.append(buffer, got);
        for (qsizetype end; (end = pending.indexOf('\n')) >= 0;) {
            const QJsonObject request = QJsonDocument::fromJson(pending.first(end)).object();
            pending.remove(0, end + 1);
            if (!request.isEmpty()) {
                engine.handle(request);
            }
        }
    });
    return app.exec();
}

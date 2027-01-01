// The window's engine has to end before the application does, whatever was
// opened: one that is left over crashes Settings as it closes (#869).
#include "kcmhost.h"

#include <QPointer>
#include <QTest>

class KcmHostTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void engineEnds_data()
    {
        QTest::addColumn<QString>("module");
        QTest::newRow("nothing opened") << QString();
        QTest::newRow("a module opened") << QStringLiteral("kcm_kwin_virtualdesktops");
    }

    void engineEnds()
    {
        QFETCH(QString, module);
        auto engine = std::make_shared<QQmlEngine>();
        KcmHost::setEngine(engine);
        KcmHost *host = KcmHost::create(engine.get(), nullptr);
        if (!module.isEmpty()) {
            if (!host->embeddable(module)) {
                QSKIP("The module isn't installed here");
            }
            QVERIFY2(host->load(module), qPrintable(host->lastError()));
        }
        QPointer<QQmlEngine> left(engine.get());
        KcmHost::setEngine(nullptr);
        engine.reset();
        QVERIFY(!left);
    }
};

QTEST_MAIN(KcmHostTest)
#include "kcmhost_test.moc"

#include "installer.h"

#include <Daemon>
#include <Transaction>

#include <memory>

using namespace PackageKit;
using namespace Qt::StringLiterals;

void Installer::install(const QString &service, const QString &package)
{
    if (!m_service.isEmpty()) {
        return;
    }
    m_service = service;
    m_percent = -1;
    Q_EMIT changed();
    // Without this PackageKit does not ask for the password and refuses at once.
    Daemon::global()->setHints(QStringList{u"interactive=true"_s});
    const auto id = std::make_shared<QString>();
    const auto there = std::make_shared<bool>(false);
    Transaction *resolve = Daemon::resolve(package, Transaction::FilterArch | Transaction::FilterNewest);
    connect(resolve, &Transaction::package, this, [id, there](Transaction::Info info, const QString &found) {
        *there = *there || info == Transaction::InfoInstalled;
        *id = found;
    });
    connect(resolve, &Transaction::finished, this, [this, id, there] {
        if (*there || id->isEmpty()) {
            end(*there);
            return;
        }
        Transaction *install = Daemon::installPackages({*id}, Transaction::TransactionFlagOnlyTrusted);
        connect(install, &Transaction::percentageChanged, this, [this, install] {
            // 101 is that it does not know yet.
            m_percent = install->percentage() <= 100 ? int(install->percentage()) : -1;
            Q_EMIT changed();
        });
        connect(install, &Transaction::finished, this, [this](Transaction::Exit status) { end(status == Transaction::ExitSuccess); });
    });
}

void Installer::end(bool ok)
{
    const QString service = std::exchange(m_service, QString());
    Q_EMIT changed();
    Q_EMIT finished(service, ok);
}

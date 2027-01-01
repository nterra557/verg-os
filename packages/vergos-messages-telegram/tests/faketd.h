#pragma once

#include "td.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>

struct FakeTd {
    struct Asked {
        QJsonObject request;
        Td::Callback done;
    };
    static QList<Asked> asked;
    static Td *td;
};

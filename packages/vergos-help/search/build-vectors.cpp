// Run while the package is built: turns every text tools/answers.py gathered
// into a vector.
//
//   build-vectors PASSAGES.json MODEL_DIR OUT.bin
#include "model.h"
#include "vectors.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <atomic>
#include <cstdio>
#include <thread>
#include <vector>

namespace
{
constexpr int PassagePieces = 256;

int fail(const QString &why)
{
    std::fprintf(stderr, "build-vectors: %s\n", qPrintable(why));
    return 1;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc != 4) {
        return fail(QStringLiteral("PASSAGES.json MODEL_DIR OUT.bin"));
    }
    const QStringList args = app.arguments();
    QFile file(args[1]);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(QStringLiteral("can't read ") + args[1]);
    }
    const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object();
    QStringList ids;
    for (const auto &id : all.value(QLatin1String("ids")).toArray()) {
        ids.append(id.toString());
    }
    QStringList texts;
    QVector<QVector<int>> topics;
    for (const auto &value : all.value(QLatin1String("passages")).toArray()) {
        const QJsonObject passage = value.toObject();
        texts.append(passage.value(QLatin1String("text")).toString());
        QVector<int> of;
        for (const auto &topic : passage.value(QLatin1String("topics")).toArray()) {
            of.append(topic.toInt());
        }
        topics.append(of);
    }
    if (texts.isEmpty()) {
        return fail(QStringLiteral("no texts in ") + args[1]);
    }

    Model model;
    const QString wrong = model.load(args[2], 1);
    if (!wrong.isEmpty()) {
        return fail(wrong);
    }
    // One text at a time: the 8 bit model measures its numbers over all it is
    // given at once, so in a batch a text's vector would depend on the others.
    QVector<QVector<float>> vectors(texts.size());
    QVector<float> *slots = vectors.data();
    std::atomic<qsizetype> next = 0;
    std::atomic<bool> failed = false;
    std::vector<std::jthread> workers;
    for (unsigned n = 0; n < std::max(1u, std::thread::hardware_concurrency() / 2); ++n) {
        workers.emplace_back([&] {
            for (qsizetype i = next++; i < texts.size() && !failed; i = next++) {
                slots[i] = model.embed(texts[i], PassagePieces);
                if (slots[i].size() != Model::Dimensions) {
                    failed = true;
                }
            }
        });
    }
    workers.clear();
    if (failed) {
        return fail(QStringLiteral("the model gave no vector for a text"));
    }
    if (!Vectors::write(args[3], ids, topics, vectors)) {
        return fail(QStringLiteral("can't write ") + args[3]);
    }
    std::printf("%lld vectors for %lld topics\n", (long long)vectors.size(), (long long)ids.size());
    return 0;
}

#pragma once

#include "tokenizer.h"

#include <QString>
#include <QVector>

#include <atomic>
#include <memory>

// all-MiniLM-L6-v2 on ONNX Runtime: text in, its meaning out as 384 numbers.
class Model
{
public:
    static constexpr int Dimensions = 384;

    Model();
    ~Model();

    // Threads are the ones one text is worked out with. Returns what went
    // wrong, or nothing. Never says anything about the text.
    QString load(const QString &folder, int threads);
    bool loaded() const;

    // A vector of length one, or none when it was abandoned or failed.
    // Safe to call from several threads.
    QVector<float> embed(const QString &text, int limit) const;

    // Makes an embed() under way return at once. Lasts until resume().
    void abandon();
    void resume();

private:
    struct Runtime;
    std::unique_ptr<Runtime> m_runtime;
    // abandon() comes from another thread, maybe while the model loads.
    std::atomic<Runtime *> m_ready = nullptr;
    Tokenizer m_tokenizer;
};

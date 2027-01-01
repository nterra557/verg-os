#include "model.h"

#include <QFile>

#include <onnxruntime_cxx_api.h>

#include <array>
#include <cmath>
#include <iostream>
#include <vector>

struct Model::Runtime {
    // Fatal only, and never with telemetry: its warnings can quote what it
    // was given.
    Ort::Env env{ORT_LOGGING_LEVEL_FATAL, "vergos-search"};
    Ort::Session session{nullptr};
    Ort::RunOptions options;
    bool wantsTypes = false;
};

namespace
{
// Debian's runtime and the onnx library it links both register the same
// operators, and onnx prints a line for each one the first time: hundreds in
// the journal at every start, about nothing.
class QuietErrors
{
public:
    QuietErrors() : m_before(std::cerr.rdbuf(nullptr)) {}
    ~QuietErrors()
    {
        std::cerr.rdbuf(m_before);
        std::cerr.clear();
    }
    Q_DISABLE_COPY_MOVE(QuietErrors)

private:
    std::streambuf *m_before;
};
}

Model::Model() = default;
Model::~Model() = default;

bool Model::loaded() const
{
    return m_runtime != nullptr;
}

QString Model::load(const QString &folder, int threads)
{
    if (!m_tokenizer.load(folder + QStringLiteral("/vocab.txt"))) {
        return QStringLiteral("no usable vocabulary in %1").arg(folder);
    }
    const QuietErrors quiet;
    try {
        auto runtime = std::make_unique<Runtime>();
        runtime->env.DisableTelemetryEvents();
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(threads);
        options.SetInterOpNumThreads(1);
        options.SetExecutionMode(ORT_SEQUENTIAL);
        options.SetGraphOptimizationLevel(ORT_ENABLE_ALL);
        options.SetLogSeverityLevel(ORT_LOGGING_LEVEL_FATAL);
        // A question needs a few hundred kilobytes for a moment; an arena
        // would keep the most any question ever needed.
        options.DisableCpuMemArena();
        options.DisableMemPattern();
        // Threads that wait by spinning would burn a laptop's battery
        // between two letters.
        options.AddConfigEntry("session.intra_op.allow_spinning", "0");
        const QByteArray path = QFile::encodeName(folder + QStringLiteral("/model_quantized.onnx"));
        runtime->session = Ort::Session(runtime->env, path.constData(), options);
        runtime->options.SetRunLogSeverityLevel(ORT_LOGGING_LEVEL_FATAL);
        runtime->wantsTypes = runtime->session.GetInputCount() == 3;
        m_runtime = std::move(runtime);
        m_ready = m_runtime.get();
    } catch (const Ort::Exception &error) {
        return QStringLiteral("the model did not load (%1)").arg(int(error.GetOrtErrorCode()));
    }
    return QString();
}

QVector<float> Model::embed(const QString &text, int limit) const
{
    if (!m_runtime) {
        return {};
    }
    QVector<qint64> ids = m_tokenizer.encode(text, limit);
    QVector<qint64> mask(ids.size(), 1);
    QVector<qint64> types(ids.size(), 0);
    const std::array<int64_t, 2> shape{1, int64_t(ids.size())};
    static_assert(sizeof(qint64) == sizeof(int64_t));

    try {
        const auto memory = Ort::MemoryInfo::CreateCpu(OrtDeviceAllocator, OrtMemTypeCPU);
        const auto tensor = [&](QVector<qint64> &values) {
            return Ort::Value::CreateTensor<int64_t>(memory, reinterpret_cast<int64_t *>(values.data()), size_t(values.size()),
                                                     shape.data(), shape.size());
        };
        std::vector<Ort::Value> inputs;
        inputs.push_back(tensor(ids));
        inputs.push_back(tensor(mask));
        if (m_runtime->wantsTypes) {
            inputs.push_back(tensor(types));
        }
        const std::array<const char *, 3> inputNames{"input_ids", "attention_mask", "token_type_ids"};
        const std::array<const char *, 1> outputNames{"last_hidden_state"};
        auto outputs = m_runtime->session.Run(m_runtime->options, inputNames.data(), inputs.data(), inputs.size(),
                                              outputNames.data(), outputNames.size());
        const auto size = outputs.front().GetTensorTypeAndShapeInfo().GetShape();
        if (size.size() != 3 || size[1] != shape[1] || size[2] != Dimensions) {
            return {};
        }
        const float *hidden = outputs.front().GetTensorData<float>();

        // The mean over the real pieces, as the model was trained to be read.
        QVector<float> mean(Dimensions, 0.f);
        float counted = 0;
        for (qsizetype at = 0; at < ids.size(); ++at) {
            if (!mask[at]) {
                continue;
            }
            ++counted;
            for (int d = 0; d < Dimensions; ++d) {
                mean[d] += hidden[at * Dimensions + d];
            }
        }
        float length = 0;
        for (float &value : mean) {
            value /= counted;
            length += value * value;
        }
        length = std::sqrt(length);
        if (!(length > 0)) {
            return {};
        }
        for (float &value : mean) {
            value /= length;
        }
        return mean;
    } catch (const Ort::Exception &) {
        return {};
    }
}

void Model::abandon()
{
    if (Runtime *runtime = m_ready) {
        runtime->options.SetTerminate();
    }
}

void Model::resume()
{
    if (Runtime *runtime = m_ready) {
        runtime->options.UnsetTerminate();
    }
}

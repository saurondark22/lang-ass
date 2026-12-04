#include "processing.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include <sys/sysinfo.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;
namespace {
constexpr QByteArrayView pcmHeader("PCM 24000 1 S16LE\n");
}

Stage::Stage() {
    process.setStandardErrorFile(QProcess::nullDevice());
    process.setChildProcessModifier([] {
        const rlimit core{0, 0};
        if (setrlimit(RLIMIT_CORE, &core) || prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) _exit(4);
    });
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, [this] {
        failure = u"Processing timed out. Try a shorter passage."_s;
        process.kill();
    });
    connect(&process, &QProcess::started, this, [this] {
        if (process.write(input) != input.size()) process.kill();
        input.clear();
        process.closeWriteChannel();
    });
    connect(&process, &QProcess::readyReadStandardOutput, this, &Stage::drain);
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        drain();
        finish(status == QProcess::NormalExit ? code : 4);
    });
    connect(&process, &QProcess::errorOccurred, this, [this](auto error) {
        if (error == QProcess::FailedToStart) {
            failure = u"Could not launch the app's processing runtime. Repair the installation."_s;
            finish(4);
        }
    });
}

Stage::~Stage() {
    done = {};
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished();
    }
}

void Stage::start(Prompt prompt, const QString &model, bool grammar, const QString &text,
                  std::function<void(QByteArray, QString)> completed) {
    done = std::move(completed);
    output.clear();
    failure.clear();
    speech = prompt == Prompt::NormalRead;
    const auto size = QFileInfo(model).size();
    QFile memory(u"/proc/meminfo"_s);
    if (memory.open(QIODevice::ReadOnly)) {
        while (!memory.atEnd()) {
            const auto line = memory.readLine();
            if (!line.startsWith("MemAvailable:")) continue;
            const auto available = line.mid(13).simplified().split(' ').value(0).toLongLong() * 1024;
            const qint64 mib = 1024 * 1024;
            if (available < (speech ? 3072 * mib : size + (grammar ? 256 : 768) * mib)) {
                failure = u"Not enough available RAM. Close other apps or choose a smaller model."_s;
                finish(4);
                return;
            }
            break;
        }
    }
    limit = speech ? maxPcm + pcmHeader.size() : 65536;
    const auto id = prompt == Prompt::Proofread ? u"proofread"_s : prompt == Prompt::Rewrite ? u"rewrite"_s
                 : speech ? u"speech"_s : u"summary"_s;
    input = QJsonDocument(QJsonObject{{u"prompt"_s, id}, {u"model"_s, model}, {u"grammar"_s, grammar},
                                      {u"text"_s, text}}).toJson(QJsonDocument::Compact);
    if (input.size() > 65536 || (speech && text.toUcs4().size() > 4000)) { finish(2); return; }
    const auto root = QCoreApplication::applicationDirPath() + u"/../libexec/lang-ass/"_s;
    const auto worker = root + (speech ? u"speech/bin/python3"_s : u"text-worker"_s);
    if (!QFileInfo(worker).isExecutable()) { finish(5); return; }
    // Keep inference isolated from ambient provider, proxy and Python settings.
    QProcessEnvironment env;
    env.insert(u"LANG"_s, u"C.UTF-8"_s);
    process.setProcessEnvironment(env);
    process.start(worker, speech ? QStringList{u"-IB"_s, root + u"speech_worker.py"_s} : QStringList{});
    if (done) timer.start(speech ? 300000 : 120000);
}

void Stage::cancel() {
    if (!done) return;
    failure = u"Cancelled."_s;
    process.kill();
}

void Stage::drain() {
    process.setReadChannel(QProcess::StandardOutput);
    while (process.bytesAvailable()) {
        const auto room = limit - output.size();
        if (failure.isEmpty() && process.bytesAvailable() > room) {
            failure = u"The runtime returned too much data."_s;
            process.kill();
        }
        auto bytes = process.read(qMin<qint64>(process.bytesAvailable(), 65536));
        if (bytes.isEmpty()) break;
        if (failure.isEmpty()) output += bytes;
    }
}

void Stage::finish(int code) {
    timer.stop();
    input.clear();
    if (failure.isEmpty() && !code && speech) {
        const auto payloadSize = output.size() - pcmHeader.size();
        if (!output.startsWith(pcmHeader) || payloadSize <= 0 || payloadSize % 2) code = 4;
        else output.remove(0, pcmHeader.size());
    }
    if (failure.isEmpty() && (code || output.isEmpty())) {
        failure = code == 2 ? u"Input or output exceeds the model limit. Try a shorter passage."_s
                : code == 3 ? u"The model is unsupported or unavailable. Check Settings."_s
                : code == 5 ? u"The app-private runtime is missing. Repair the installation."_s
                            : u"Processing failed or returned invalid output. Try another input or model."_s;
    }
    if (!failure.isEmpty()) output.clear();
    if (auto callback = std::exchange(done, {}))
        callback(std::exchange(output, {}), std::exchange(failure, {}));
}

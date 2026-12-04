#include "fixture_protocol.h"
#include "shortcut.h"
#include "processing.h"
#include "audio_player.h"
#include "models.h"

#include <QApplication>
#include <QClipboard>
#include <QCommandLineParser>
#include <QDir>
#include <QDialog>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QLockFile>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include <csignal>
#include <sys/stat.h>
#include <sys/resource.h>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;

namespace {

bool privateSocket(const QString &path) {
    const QFileInfo info(path);
    if (!info.isAbsolute() || info.canonicalFilePath() != path) return false;
    struct stat directory{}, socket{};
    return ::stat(QFile::encodeName(info.absolutePath()).constData(), &directory) == 0
        && S_ISDIR(directory.st_mode) && directory.st_uid == ::getuid() && !(directory.st_mode & 0077)
        && ::lstat(QFile::encodeName(path).constData(), &socket) == 0
        && S_ISSOCK(socket.st_mode) && socket.st_uid == ::getuid() && !(socket.st_mode & 0077);
}

class Picker final : public QDialog {
public:
    Picker(Mode mode, const QString &captured, const QString &notice = {}) {
        const bool manual = captured.isEmpty();
        setWindowTitle(mode == Mode::Text ? u"Text-to-Text"_s : u"Text-to-Audio"_s);
        resize(500, 300);
        auto *layout = new QVBoxLayout(this);
        explanation = new QLabel(!notice.isEmpty() ? notice : manual ? u"Type or paste text."_s : u"Captured selected text."_s);
        explanation->setWordWrap(true);
        layout->addWidget(explanation);
        input = new QPlainTextEdit(captured);
        input->setAccessibleName(manual ? u"Input text"_s : u"Captured text"_s);
        input->setReadOnly(!manual);
        layout->addWidget(input);
        prompts = new QListWidget;
        prompts->setAccessibleName(u"Prompt"_s);
        const auto add = [this](const QString &label, Prompt prompt) {
            auto *item = new QListWidgetItem(label, prompts);
            item->setData(Qt::UserRole, static_cast<int>(prompt));
        };
        if (mode == Mode::Text) {
            add(u"Proofread"_s, Prompt::Proofread);
            add(u"Rewrite"_s, Prompt::Rewrite);
        } else {
            add(u"Normal Read"_s, Prompt::NormalRead);
            add(u"Summary Read"_s, Prompt::SummaryRead);
        }
        prompts->setCurrentRow(0);
        prompts->installEventFilter(this);
        layout->addWidget(prompts);
        submit = new QPushButton(u"Run Prompt"_s);
        submit->setAutoDefault(false);
        submit->setEnabled(!manual);
        layout->addWidget(submit);
        connect(input, &QPlainTextEdit::textChanged, this, [this] {
            submit->setEnabled(!input->toPlainText().trimmed().isEmpty());
        });
        auto *submitKeys = new QShortcut(QKeySequence(u"Ctrl+Return"_s), this);
        submitKeys->setKeys({QKeySequence(u"Ctrl+Return"_s), QKeySequence(u"Ctrl+Enter"_s)});
        connect(submitKeys, &QShortcut::activated, submit, &QPushButton::click);
        if (manual) input->setFocus();
        else prompts->setFocus();
    }

    void showResult(const QString &result) {
        explanation->setText(u"Result"_s);
        input->setReadOnly(true);
        input->setAccessibleName(u"Result text"_s);
        input->setPlainText(result);
        prompts->hide();
        submit->hide();
        auto *copy = new QPushButton(u"Copy"_s);
        copy->setAutoDefault(false);
        qobject_cast<QVBoxLayout *>(layout())->addWidget(copy);
        connect(copy, &QPushButton::clicked, this, [this] {
            QApplication::clipboard()->setText(input->toPlainText());
        });
        copy->setFocus();
    }

    QPlainTextEdit *input;
    QListWidget *prompts;
    QPushButton *submit;

private:
    bool eventFilter(QObject *object, QEvent *event) override {
        if (object == prompts && event->type() == QEvent::KeyPress) {
            const auto key = static_cast<QKeyEvent *>(event)->key();
            if (key == Qt::Key_Return || key == Qt::Key_Enter) {
                submit->click();
                return true;
            }
        }
        return QDialog::eventFilter(object, event);
    }

    QLabel *explanation;
};

class Assistant final : public QObject {
public:
    Assistant(QString fixturePath, bool debugAppend, bool controlled)
        : fixture(std::move(fixturePath)), debugAppend(debugAppend), controlled(controlled) {
        tray.setIcon(QApplication::windowIcon());
        tray.setToolTip(u"Lang Ass"_s);
        tray.setContextMenu(&menu);
        for (const auto mode : {Mode::Text, Mode::Audio})
            connect(menu.addAction(mode == Mode::Text ? u"Text-to-Text"_s : u"Text-to-Audio"_s),
                    &QAction::triggered, this, [this, mode] {
                if (state == State::Idle) { requestMode = mode; open({}); }
            });
        connect(menu.addAction(u"Settings"_s), &QAction::triggered, this, &Assistant::openSettings);
        cancel = menu.addAction(u"Cancel processing"_s);
        cancel->setVisible(false);
        connect(cancel, &QAction::triggered, this, [this] { stage.cancel(); });
        connect(menu.addAction(u"Quit"_s), &QAction::triggered, qApp, &QApplication::quit);
        connect(&shortcut, &Shortcut::activated, this, [this](Mode mode, const QString &) {
            auto &allowed = shortcutPress[static_cast<unsigned>(mode)];
            allowed = state == State::Idle;
            if (state == State::Picking || state == State::Result || state == State::Playing) finish();
        });
        connect(&shortcut, &Shortcut::released, this, [this](Mode mode, const QString &token) {
            if (!std::exchange(shortcutPress[static_cast<unsigned>(mode)], false) || state != State::Idle) return;
            requestMode = mode;
            activation = token;
            if (!fixture.isEmpty()) activate(token);
            else if (this->controlled) beginClipboardCapture(token);
            else open({}, u"Safe selection capture is unavailable. Type or paste text."_s);
        });
        connect(&shortcut, &Shortcut::selectionCopied, this, [this](const QString &text) {
            if (state != State::Capturing) return;
            if (text.isEmpty()) {
                open({}, u"No fresh selected text was copied. Type or paste text."_s);
            } else {
                open(text);
            }
        });
        connect(&shortcut, &Shortcut::automationNotice, this, [this](const QString &message) {
            tray.showMessage(u"Lang Ass"_s, message);
        });
        connect(&shortcut, &Shortcut::changed, this, &Assistant::updateSettings);
        deadline.setSingleShot(true);
        connect(&deadline, &QTimer::timeout, this, &Assistant::socketEnded);
        tray.show();
    }

    ~Assistant() override { finish(); delete settings; }

private:
    enum class State { Idle, Capturing, Picking, Processing, Applying, Result, Playing };

    void beginClipboardCapture(const QString &token) {
        if (state != State::Idle) return;
        if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE"))
            qInfo() << "[DEBUG-a4f2] capture trigger: released"
                    << "app owns focus:" << (QGuiApplication::focusWindow() != nullptr);
        if (!shortcut.automationReady()) {
            shortcut.enableAutomation();
            open({}, u"Keyboard and clipboard access is unavailable. Type or paste text, or retry the shortcut after granting access."_s);
            return;
        }
        state = State::Capturing;
        activation = token;
        QTimer::singleShot(250, this, [this] {
            if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE"))
                qInfo() << "[DEBUG-a4f2] before copy; app owns focus:" << (QGuiApplication::focusWindow() != nullptr);
            if (shortcut.automationReady()) shortcut.copySelection();
            else open({}, u"Clipboard access was lost. Type or paste text."_s);
        });
    }

    void activate(const QString &token) {
        if (state != State::Idle) return;
        activation = token;
        if (!privateSocket(fixture)) {
            open({}, u"The development editor is unavailable. Type or paste text."_s);
            return;
        }
        state = State::Capturing;
        socket = new QLocalSocket(this);
        socket->setReadBufferSize(FixtureProtocol::maxFrame);
        connect(socket, &QLocalSocket::connected, this, [this] {
            if (!FixtureProtocol::send(*socket, {{u"op"_s, u"capture"_s}})) socketEnded();
        });
        connect(socket, &QLocalSocket::readyRead, this, &Assistant::readFixture);
        connect(socket, &QLocalSocket::disconnected, this, &Assistant::socketEnded);
        connect(socket, &QLocalSocket::errorOccurred, this, &Assistant::socketEnded);
        deadline.start(FixtureProtocol::captureMs);
        socket->connectToServer(fixture);
    }

    void readFixture() {
        if (!socket) return;
        const auto frame = FixtureProtocol::receive(*socket);
        if (!frame) return;
        if (state == State::Capturing && frame->value(u"op"_s).toString() == "captured"_L1) {
            auto text = frame->value(u"text"_s).toString();
            auto key = frame->value(u"target"_s).toString();
            if (!text.isEmpty() && !key.isEmpty() && key.size() <= 64 && !socket->bytesAvailable()) {
                deadline.stop();
                target = std::move(key);
                open(std::move(text));
                return;
            }
        }
        if (state == State::Applying && frame->value(u"op"_s).toString() == "applied"_L1) {
            finish();
            return;
        }
        socketEnded();
    }

    void closeSocket() {
        deadline.stop();
        if (!socket) return;
        socket->disconnect(this);
        socket->abort();
        socket->deleteLater();
        socket = nullptr;
    }

    void socketEnded() {
        closeSocket();
        target.clear();
        if (state == State::Capturing) open({}, u"Could not capture from the development editor. Type or paste text."_s);
        else if (state == State::Applying) showResult(std::exchange(fixtureResult, {}));
    }

    void open(QString captured, const QString &notice = {}) {
        if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE"))
            qInfo() << "[DEBUG-a4f2] opening picker; captured:" << !captured.isEmpty();
        state = State::Picking;
        fixtureInput = !captured.isEmpty();
        picker = new Picker(requestMode, captured, notice);
        connect(picker, &QDialog::finished, this, &Assistant::finish);
        connect(picker->submit, &QPushButton::clicked, this, &Assistant::submit);
        Shortcut::showPicker(*picker, std::exchange(activation, {}));
    }

    void showResult(const QString &result) {
        state = State::Result;
        picker->showResult(result);
        Shortcut::showPicker(*picker, {});
    }

    void submit() {
        if (state != State::Picking) return;
        auto input = picker->input->toPlainText();
        if (input.isEmpty()) return;
        const auto prompt = static_cast<Prompt>(picker->prompts->currentItem()->data(Qt::UserRole).toInt());
        const bool fixed = fixtureInput && !fixture.isEmpty() && debugAppend && requestMode == Mode::Text;
        const auto textModel = fixed || prompt == Prompt::NormalRead ? QString{} : models.selection(prompt == Prompt::Proofread);
        const auto speechModel = requestMode == Mode::Audio ? models.speech() : QString{};
        if ((!fixed && prompt != Prompt::NormalRead && textModel.isEmpty()) || (requestMode == Mode::Audio && speechModel.isEmpty())) {
            const auto detail = requestMode == Mode::Audio && speechModel.isEmpty() ? u"Install or repair Libra TTS."_s
                               : u"Install and select a compatible text model for this Prompt."_s;
            if (QMessageBox::question(picker, u"Setup needed"_s, detail + u" Open Model Setup?"_s) == QMessageBox::Yes)
                Shortcut::showPicker(models, {});
            return;
        }
        state = State::Processing;
        models.setBusy(true);
        cancel->setVisible(true);
        tray.setToolTip(u"Lang Ass: processing"_s);
        picker->hide();
        picker->input->clear();
        QTimer::singleShot(0, this, [this, input = std::move(input), prompt, fixed, textModel, speechModel] {
            if (state != State::Processing) return;
            if (fixed) { deliver(input + u"a quick brown fox jumps over the lazy dog"_s); return; }
            if (prompt == Prompt::NormalRead) { synthesize(speechModel, input); return; }
            stage.start(prompt, textModel, models.grammar(textModel), input,
                        [this, prompt, speechModel](QByteArray bytes, const QString &error) {
                if (state != State::Processing) return;
                if (!error.isEmpty()) { failed(error); return; }
                QStringDecoder decode(QStringDecoder::Utf8);
                const QString text = decode(bytes);
                if (decode.hasError() || text.contains(QChar::Null) || text.trimmed().isEmpty()) {
                    failed(u"The text runtime returned invalid output."_s);
                    return;
                }
                if (prompt == Prompt::SummaryRead) synthesize(speechModel, text);
                else deliver(text);
            });
        });
    }

    void failed(const QString &error) {
        tray.showMessage(u"Lang Ass"_s, error);
        finish();
    }

    void synthesize(const QString &model, const QString &text) {
        stage.start(Prompt::NormalRead, model, false, text, [this](QByteArray pcm, const QString &error) {
            if (state != State::Processing) return;
            if (!error.isEmpty()) { failed(error); return; }
            endProcessing();
            closeSocket();
            player = new AudioPlayer(std::move(pcm));
            state = State::Playing;
            connect(player, &QDialog::finished, this, &Assistant::finish);
            Shortcut::showPicker(*player, {});
            player->start();
        });
    }

    void endProcessing() {
        cancel->setVisible(false);
        tray.setToolTip(u"Lang Ass"_s);
        models.setBusy(false);
    }

    void deliver(const QString &result) {
        endProcessing();
        if (!fixtureInput) {
            showResult(result);
        } else if (fixture.isEmpty()) {
            state = State::Applying;
            QTimer::singleShot(150, this, [this, result] {
                if (state != State::Applying) return;
                shortcut.pasteSelection(result, [this, result](bool sent) {
                    if (state != State::Applying) return;
                    if (sent) finish();
                    else showResult(result);
                });
            });
        } else if (socket && !target.isEmpty()) {
            state = State::Applying;
            fixtureResult = result;
            deadline.start(FixtureProtocol::focusMs + FixtureProtocol::captureMs);
            if (!FixtureProtocol::send(*socket, {{u"op"_s, u"apply"_s},
                                                 {u"target"_s, std::exchange(target, {})},
                                                 {u"text"_s, result}})) socketEnded();
        } else {
            showResult(result);
        }
    }

    void finish() {
        endProcessing();
        closeSocket();
        target.clear();
        fixtureResult.clear();
        activation.clear();
        if (picker) {
            picker->hide();
            picker->input->clear();
            picker->deleteLater();
            picker = nullptr;
        }
        if (player) {
            player->reset();
            player->hide();
            player->deleteLater();
            player = nullptr;
        }
        state = State::Idle;
    }

    void openSettings() {
        if (!settings) {
            settings = new QDialog;
            settings->setWindowTitle(u"Settings"_s);
            settings->setAttribute(Qt::WA_DeleteOnClose);
            auto *layout = new QVBoxLayout(settings);
            binding = new QLabel;
            layout->addWidget(binding);
            configure = new QPushButton(u"Configure Shortcut..."_s);
            layout->addWidget(configure);
            connect(configure, &QPushButton::clicked, &shortcut, &Shortcut::configure);
            auto *setup = new QPushButton(u"Model Setup..."_s);
            layout->addWidget(setup);
            connect(setup, &QPushButton::clicked, this, [this] { Shortcut::showPicker(models, {}); });
            connect(settings, &QObject::destroyed, this, [this] { settings = nullptr; });
        }
        updateSettings();
        shortcut.refresh();
        Shortcut::showPicker(*settings, {});
    }

    void updateSettings() {
        if (!settings) return;
        binding->setTextFormat(Qt::PlainText);
        binding->setText(u"Text-to-Text shortcut: "_s + shortcut.binding(Mode::Text)
                         + u"\nText-to-Audio shortcut: "_s + shortcut.binding(Mode::Audio));
        configure->setEnabled(shortcut.configurable());
    }

    const QString fixture;
    const bool debugAppend;
    const bool controlled;
    Mode requestMode = Mode::Text;
    std::array<bool, 2> shortcutPress{};
    State state = State::Idle;
    bool fixtureInput = false;
    QMenu menu;
    QSystemTrayIcon tray;
    Models models;
    Stage stage;
    QAction *cancel = nullptr;
    AudioPlayer *player = nullptr;
    Shortcut shortcut;
    QTimer deadline;
    QLocalSocket *socket = nullptr;
    QString target, activation, fixtureResult;
    Picker *picker = nullptr;
    QDialog *settings = nullptr;
    QLabel *binding = nullptr;
    QPushButton *configure = nullptr;
};
}

int main(int argc, char **argv) {
    std::signal(SIGPIPE, SIG_IGN); // A clipboard reader may close its pipe early.
    const rlimit core{0, 0};
    if (setrlimit(RLIMIT_CORE, &core) != 0) return 1;
    QApplication app(argc, argv);
    app.setApplicationName(u"lang-ass"_s);
    app.setOrganizationName(u"lang-ass"_s);
    app.setDesktopFileName(QString::fromLatin1(appId));
    app.setWindowIcon(QIcon(u":/icons/lang-ass-icon.png"_s));
    app.setQuitOnLastWindowClosed(false);
    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption fixture(u"fixture-socket"_s, u"Enable the development editor adapter."_s, u"path"_s);
    parser.addOption(fixture);
    const QCommandLineOption debugAppend(u"debug-append"_s, u"Append fixed text to captured fixture selections."_s);
    parser.addOption(debugAppend);
    const QCommandLineOption controlled(u"controlled-clipboard"_s, u"Opt into development clipboard capture and focused-window paste."_s);
    parser.addOption(controlled);
    parser.process(app);
    if (!app.platformName().startsWith("wayland"_L1)) {
        qCritical("Lang Ass requires native Wayland.");
        return 1;
    }
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) return 1;
    QLockFile lock(QDir(runtime).filePath(QString::fromLatin1(appId) + u".lock"_s));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(0)) return 1;
    if (parser.isSet(controlled) && parser.isSet(fixture)) parser.showHelp(1);
    if (parser.isSet(debugAppend) && !parser.isSet(fixture)) parser.showHelp(1);
    const bool enableControlled = parser.isSet(controlled) && QMessageBox::warning(nullptr, u"Controlled clipboard workflow"_s,
        u"This development workflow can overwrite the clipboard, including text copied during processing, and paste into whichever field has focus. Clipboard managers may retain text and sync may expose it. Enable for this launch?"_s,
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
    Assistant assistant(parser.value(fixture), parser.isSet(debugAppend), enableControlled);
    return app.exec();
}

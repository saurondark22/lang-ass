#include "fixture_protocol.h"
#include "shortcut.h"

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
#include <QPlainTextEdit>
#include <QPushButton>
#include <QShortcut>
#include <QStandardPaths>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include <csignal>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
enum class Prompt { Proofread, Rewrite };

QString process(const QString &, Prompt prompt) {
    return prompt == Prompt::Proofread ? u"This is the fixed proofread result."_s
                                       : u"This is the fixed rewrite result."_s;
}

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
    explicit Picker(const QString &captured) {
        const bool manual = captured.isEmpty();
        setWindowTitle(u"Text-to-Text"_s);
        resize(500, 300);
        auto *layout = new QVBoxLayout(this);
        explanation = new QLabel(manual ? u"Type or paste text."_s : u"Captured selected text."_s);
        explanation->setWordWrap(true);
        layout->addWidget(explanation);
        input = new QPlainTextEdit(captured);
        input->setAccessibleName(manual ? u"Input text"_s : u"Captured text"_s);
        input->setReadOnly(!manual);
        layout->addWidget(input);
        prompts = new QListWidget;
        prompts->setAccessibleName(u"Prompt"_s);
        prompts->addItems({u"Proofread"_s, u"Rewrite"_s});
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
    explicit Assistant(QString fixturePath, bool debugAppend)
        : fixture(std::move(fixturePath)), debugAppend(debugAppend) {
        auto icon = QIcon::fromTheme(u"accessories-text-editor"_s);
        if (icon.isNull()) icon = QApplication::style()->standardIcon(QStyle::SP_FileIcon);
        tray.setIcon(icon);
        tray.setToolTip(u"Lang Ass"_s);
        tray.setContextMenu(&menu);
        connect(menu.addAction(u"Open Picker"_s), &QAction::triggered, this, [this] {
            if (state == State::Idle) open({});
            else if (picker && picker->isVisible()) Shortcut::showPicker(*picker, {});
        });
        connect(menu.addAction(u"Settings"_s), &QAction::triggered, this, &Assistant::openSettings);
        connect(menu.addAction(u"Quit"_s), &QAction::triggered, qApp, &QApplication::quit);
        connect(&shortcut, &Shortcut::activated, this, [this](const QString &token) {
            if (!fixture.isEmpty()) activate(token);
        });
        connect(&shortcut, &Shortcut::released, this, [this](const QString &token) {
            if (fixture.isEmpty()) beginClipboardCapture(token);
        });
        connect(&shortcut, &Shortcut::selectionCopied, this, [this](const QString &text) {
            if (state != State::Capturing) return;
            if (text.isEmpty()) {
                tray.showMessage(u"Lang Ass"_s, u"No fresh selected text was copied."_s);
                finish();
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
    enum class State { Idle, Capturing, Picking, Processing, Applying, Result };

    void beginClipboardCapture(const QString &token) {
        if (state != State::Idle) return;
        if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE"))
            qInfo() << "[DEBUG-a4f2] capture trigger: released"
                    << "app owns focus:" << (QGuiApplication::focusWindow() != nullptr);
        if (!shortcut.automationReady()) {
            shortcut.enableAutomation();
            return;
        }
        state = State::Capturing;
        activation = token;
        QTimer::singleShot(250, this, [this] {
            if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE"))
                qInfo() << "[DEBUG-a4f2] before copy; app owns focus:" << (QGuiApplication::focusWindow() != nullptr);
            if (shortcut.automationReady()) shortcut.copySelection();
            else finish();
        });
    }

    void activate(const QString &token) {
        if (state != State::Idle) return;
        activation = token;
        if (!privateSocket(fixture)) {
            open({});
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
        // An apply response ends the request regardless of whether the edit was accepted.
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
        if (state == State::Capturing) open({});
        else if (state == State::Applying) finish();
        // Preserve the visible captured text after a disconnect; never switch its delivery to manual.
    }

    void open(QString captured) {
        if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE"))
            qInfo() << "[DEBUG-a4f2] opening picker; captured:" << !captured.isEmpty();
        state = State::Picking;
        fixtureInput = !captured.isEmpty();
        picker = new Picker(captured);
        connect(picker, &QDialog::finished, this, &Assistant::finish);
        connect(picker->submit, &QPushButton::clicked, this, &Assistant::submit);
        Shortcut::showPicker(*picker, std::exchange(activation, {}));
    }

    void submit() {
        if (state != State::Picking) return;
        auto input = picker->input->toPlainText();
        if (input.isEmpty()) return;
        const auto prompt = picker->prompts->currentRow() == 0 ? Prompt::Proofread : Prompt::Rewrite;
        state = State::Processing;
        picker->hide();
        picker->input->clear();
        QTimer::singleShot(0, this, [this, input = std::move(input), prompt] {
            const auto result = fixtureInput && (fixture.isEmpty() || debugAppend)
                ? input + u"a quick brown fox jumps over the lazy dog"_s
                : process(input, prompt);
            if (!fixtureInput) {
                state = State::Result;
                picker->showResult(result);
                Shortcut::showPicker(*picker, {});
            } else if (fixture.isEmpty()) {
                state = State::Applying;
                QTimer::singleShot(150, this, [this, result] {
                    shortcut.pasteSelection(result);
                    finish();
                });
            } else if (socket && !target.isEmpty()) {
                state = State::Applying;
                deadline.start(FixtureProtocol::focusMs + FixtureProtocol::captureMs);
                if (!FixtureProtocol::send(*socket, {{u"op"_s, u"apply"_s},
                                                     {u"target"_s, std::exchange(target, {})},
                                                     {u"text"_s, result}})) finish();
            } else {
                finish();
            }
        });
    }

    void finish() {
        closeSocket();
        target.clear();
        activation.clear();
        if (picker) {
            picker->hide();
            picker->input->clear();
            picker->deleteLater();
            picker = nullptr;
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
            connect(settings, &QObject::destroyed, this, [this] { settings = nullptr; });
        }
        updateSettings();
        shortcut.refresh();
        Shortcut::showPicker(*settings, {});
    }

    void updateSettings() {
        if (!settings) return;
        binding->setTextFormat(Qt::PlainText);
        binding->setText(u"Text-to-Text shortcut: "_s + shortcut.binding());
        configure->setEnabled(shortcut.configurable());
    }

    const QString fixture;
    const bool debugAppend;
    State state = State::Idle;
    bool fixtureInput = false;
    QMenu menu;
    QSystemTrayIcon tray;
    Shortcut shortcut;
    QTimer deadline;
    QLocalSocket *socket = nullptr;
    QString target, activation;
    Picker *picker = nullptr;
    QDialog *settings = nullptr;
    QLabel *binding = nullptr;
    QPushButton *configure = nullptr;
};
}

int main(int argc, char **argv) {
    std::signal(SIGPIPE, SIG_IGN); // A clipboard reader may close its pipe early.
    QApplication app(argc, argv);
    app.setApplicationName(u"lang-ass"_s);
    app.setDesktopFileName(QString::fromLatin1(appId));
    app.setQuitOnLastWindowClosed(false);
    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption fixture(u"fixture-socket"_s, u"Enable the development editor adapter."_s, u"path"_s);
    parser.addOption(fixture);
    const QCommandLineOption debugAppend(u"debug-append"_s, u"Append fixed text to captured fixture selections."_s);
    parser.addOption(debugAppend);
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
    Assistant assistant(parser.value(fixture), parser.isSet(debugAppend));
    return app.exec();
}

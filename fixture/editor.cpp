#include "../fixture_protocol.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QLocalServer>
#include <QPlainTextEdit>
#include <QPointer>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextStream>
#include <QTimer>
#include <QUuid>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
class Editor final : public QPlainTextEdit {
public:
    Editor() {
        setWindowTitle(u"Lang Ass Development Fixture"_s);
        setPlainText(u"Select this draft.\nSelect this draft.\nTry changing the selection before applying."_s);
        resize(600, 350);
        connect(this, &QPlainTextEdit::textChanged, this, [this] { ++generation; });
        connect(this, &QPlainTextEdit::selectionChanged, this, [this] { ++generation; });
        connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] { ++generation; });
        connect(&server, &QLocalServer::newConnection, this, &Editor::acceptConnection);
        expiry.setSingleShot(true);
        expiry.setTimerType(Qt::PreciseTimer);
        connect(&expiry, &QTimer::timeout, this, [this] { end({}); });
        wait.setInterval(25);
        connect(&wait, &QTimer::timeout, this, &Editor::applyWhenFocused);
        server.setSocketOptions(QLocalServer::UserAccessOption);
    }

    ~Editor() override { end({}); }

    bool listen(const QString &path) { return server.listen(path); }

private:
    enum class Stage { Capture, Target, Apply };

    void acceptConnection() {
        while (auto *peer = server.nextPendingConnection()) {
            if (socket) {
                peer->abort();
                peer->deleteLater();
                continue;
            }
            socket = peer;
            stage = Stage::Capture;
            socket->setReadBufferSize(FixtureProtocol::maxFrame);
            connect(socket, &QLocalSocket::readyRead, this, &Editor::read);
            connect(socket, &QLocalSocket::disconnected, this, [this] { end({}); });
            connect(socket, &QLocalSocket::errorOccurred, this, [this] { end({}); });
            expiry.start(FixtureProtocol::captureMs);
            if (socket->bytesAvailable()) read();
        }
    }

    bool editableAndFocused() const {
        return isActiveWindow() && QApplication::focusWidget() == this && hasFocus()
            && isEnabled() && !isReadOnly();
    }

    void read() {
        if (!socket) return;
        const auto frame = FixtureProtocol::receive(*socket);
        if (!frame) return;
        const auto op = frame->value(u"op"_s).toString();
        if (socket->bytesAvailable()) {
            end({});
        } else if (stage == Stage::Capture && op == "capture"_L1) {
            capture();
        } else if (stage == Stage::Target && op == "apply"_L1
                   && frame->value(u"target"_s).toString() == target
                   && frame->value(u"text"_s).isString()) {
            stage = Stage::Apply;
            target.clear(); // The first valid apply consumes the capability before waiting.
            replacement = frame->value(u"text"_s).toString();
            focusAge.start();
            wait.start();
            applyWhenFocused();
        } else {
            end({});
        }
    }

    void capture() {
        const auto cursor = textCursor();
        if (!editableAndFocused() || !cursor.hasSelection()) {
            end({{u"op"_s, u"unavailable"_s}});
            return;
        }
        target = QUuid::createUuid().toString(QUuid::Id128);
        capturedGeneration = generation;
        capturedDocument = document();
        start = cursor.selectionStart();
        endPosition = cursor.selectionEnd();
        auto text = cursor.selectedText();
        text.replace(QChar::ParagraphSeparator, u'\n');
        stage = Stage::Target;
        targetAge.start();
        expiry.start(FixtureProtocol::targetMs);
        if (!FixtureProtocol::send(*socket, {{u"op"_s, u"captured"_s}, {u"text"_s, text},
                                            {u"target"_s, target}})) end({});
    }

    void applyWhenFocused() {
        const auto cursor = textCursor();
        if (!socket || socket->state() != QLocalSocket::ConnectedState || socket->bytesAvailable()
            || capturedDocument != document() || generation != capturedGeneration
            || cursor.selectionStart() != start || cursor.selectionEnd() != endPosition
            || targetAge.hasExpired(FixtureProtocol::targetMs)
            || focusAge.hasExpired(FixtureProtocol::focusMs)) {
            end({{u"op"_s, u"rejected"_s}});
            return;
        }
        if (!editableAndFocused()) return;
        auto edit = cursor;
        edit.insertText(replacement);
        setTextCursor(edit);
        end({{u"op"_s, u"applied"_s}});
    }

    void end(const QJsonObject &reply) {
        expiry.stop();
        wait.stop();
        target.clear();
        replacement.clear();
        capturedDocument.clear();
        if (!socket) return;
        auto *peer = std::exchange(socket, nullptr);
        peer->disconnect(this);
        if (!reply.isEmpty() && peer->state() == QLocalSocket::ConnectedState
            && FixtureProtocol::send(*peer, reply)) {
            // Keep this bounded: final messages are tiny and the client also has a deadline.
            connect(peer, &QLocalSocket::disconnected, peer, &QObject::deleteLater);
            QTimer::singleShot(FixtureProtocol::captureMs, peer, [peer] {
                peer->abort();
                peer->deleteLater();
            });
            peer->disconnectFromServer();
        } else {
            peer->abort();
            peer->deleteLater();
        }
    }

    QLocalServer server;
    QLocalSocket *socket = nullptr;
    QTimer expiry, wait;
    QElapsedTimer targetAge, focusAge;
    Stage stage = Stage::Capture;
    QString target, replacement;
    QPointer<QTextDocument> capturedDocument;
    quint64 generation = 0, capturedGeneration = 0;
    int start = 0, endPosition = 0;
};
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    if (!app.platformName().startsWith("wayland"_L1)) return 1;
    const auto runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtime.isEmpty()) return 1;
    QTemporaryDir directory(QDir(runtime).filePath(u"lang-ass-XXXXXX"_s));
    if (!directory.isValid()) return 1;
    const auto socket = QDir(directory.path()).canonicalPath() + u"/editor.sock"_s;
    Editor editor;
    if (!editor.listen(socket)) return 1;
    QTextStream(stdout) << socket << Qt::endl;
    editor.show();
    return app.exec();
}

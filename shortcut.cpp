#include "shortcut.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QDBusUnixFileDescriptor>
#include <QElapsedTimer>
#include <QProcess>
#include <QStringDecoder>
#include <QTimer>
#include <QUuid>
#include <QWidget>
#include <QWindow>
#include <fcntl.h>
#include <memory>
#include <optional>
#include <poll.h>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;
using ShortcutEntry = QPair<QString, QVariantMap>;
using ShortcutEntries = QList<ShortcutEntry>;

namespace {
const auto service = u"org.freedesktop.portal.Desktop"_s;
const auto desktop = u"/org/freedesktop/portal/desktop"_s;
const auto shortcuts = u"org.freedesktop.portal.GlobalShortcuts"_s;
const auto requestInterface = u"org.freedesktop.portal.Request"_s;
const auto sessionInterface = u"org.freedesktop.portal.Session"_s;
const auto action = u"text-to-text"_s;
const auto audioAction = u"text-to-audio"_s;
const auto remoteDesktop = u"org.freedesktop.portal.RemoteDesktop"_s;
const auto clipboard = u"org.freedesktop.portal.Clipboard"_s;
const auto plainUtf8 = u"text/plain;charset=utf-8"_s;
constexpr qsizetype maxText = 512 * 1024;

std::optional<QByteArray> readLocalClipboard() {
    QProcess reader;
    reader.setStandardErrorFile(QProcess::nullDevice());
    reader.start(u"wl-paste"_s, {u"--no-newline"_s, u"--type"_s, u"text"_s});
    if (!reader.waitForFinished(200)) {
        if (reader.state() == QProcess::NotRunning) return std::nullopt;
        reader.kill();
        reader.waitForFinished(100);
        return std::nullopt;
    }
    // An empty or non-text clipboard can still be replaced by a fresh copy.
    if (reader.exitCode() != 0) return QByteArray{};
    return reader.readAllStandardOutput();
}

bool localChord(int key) {
    QProcess injector;
    const auto code = QString::number(key);
    injector.start(u"ydotool"_s, {u"key"_s, u"--key-delay=12"_s, u"29:1"_s,
                                     code + u":1"_s, code + u":0"_s, u"29:0"_s});
    return injector.waitForFinished(400) && injector.exitStatus() == QProcess::NormalExit && injector.exitCode() == 0;
}

QDBusMessage call(const QString &path, const QString &interface, const QString &method,
                  const QVariantList &args = {}) {
    auto message = QDBusMessage::createMethodCall(service, path, interface, method);
    message.setArguments(args);
    return message;
}

QString uniqueToken() {
    return "langass_"_L1 + QUuid::createUuid().toString(QUuid::Id128);
}

bool transfer(int fd, QByteArray &bytes, bool writing) {
    const int flags = fcntl(fd, F_GETFL);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) return false;
    QElapsedTimer age;
    age.start();
    qsizetype offset = 0;
    char buffer[8192];
    while (age.elapsed() < 200) {
        if (writing && offset == bytes.size()) return true;
        pollfd item{fd, short(writing ? POLLOUT : POLLIN), 0};
        if (poll(&item, 1, int(qMax<qint64>(0, 200 - age.elapsed()))) <= 0) return false;
        const auto count = writing ? ::write(fd, bytes.constData() + offset, bytes.size() - offset)
                                   : ::read(fd, buffer, sizeof buffer);
        if (count < 0) return false;
        if (count == 0) return !writing;
        if (writing) offset += count;
        else {
            if (bytes.size() + count > maxText) return false;
            bytes.append(buffer, count);
        }
    }
    return false;
}
}

Shortcut::Shortcut(QObject *parent) : QObject(parent) {
    qDBusRegisterMetaType<ShortcutEntry>();
    qDBusRegisterMetaType<ShortcutEntries>();
    bus.connect(service, desktop, shortcuts, u"Activated"_s, this,
                SLOT(shortcutActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
    bus.connect(service, desktop, shortcuts, u"Deactivated"_s, this,
                SLOT(shortcutReleased(QDBusObjectPath,QString,qulonglong,QVariantMap)));
    bus.connect(service, desktop, clipboard, u"SelectionOwnerChanged"_s, this,
                SLOT(clipboardChanged(QDBusObjectPath,QVariantMap)));
    bus.connect(service, desktop, clipboard, u"SelectionTransfer"_s, this,
                SLOT(clipboardTransfer(QDBusObjectPath,QString,uint)));
    bus.connect(service, desktop, shortcuts, u"ShortcutsChanged"_s, this,
                SLOT(shortcutsChanged(QDBusObjectPath,QDBusMessage)));
    auto *owner = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(owner, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &previous, const QString &current) {
        if (!previous.isEmpty()) {
            portalLost = true;
            reset();
        }
        if (portalLost && !current.isEmpty()) {
            portalLost = false;
            start();
        }
    });
    QTimer::singleShot(0, this, &Shortcut::start);
}

Shortcut::~Shortcut() {
    if (!requestPath.isEmpty()) bus.asyncCall(call(requestPath, requestInterface, u"Close"_s));
    if (!session.isEmpty()) bus.asyncCall(call(session, sessionInterface, u"Close"_s));
    if (!remoteSession.isEmpty()) bus.asyncCall(call(remoteSession, sessionInterface, u"Close"_s));
}

void Shortcut::start() {
    const auto generation = ++epoch;
    auto *registration = new QDBusPendingCallWatcher(bus.asyncCall(call(desktop,
        u"org.freedesktop.host.portal.Registry"_s, u"Register"_s,
        {QString::fromLatin1(appId), QVariantMap{}})), this);
    connect(registration, &QDBusPendingCallWatcher::finished, this, [this, generation](auto *watcher) {
        const QDBusPendingReply<> reply = *watcher;
        watcher->deleteLater();
        if (generation != epoch) return;
        if (reply.isError()) {
            qWarning() << "Shortcut portal registration failed:" << reply.error();
            return;
        }
        request(u"CreateSession"_s, {}, {{u"session_handle_token"_s, uniqueToken()}});
    });
}

void Shortcut::request(const QString &method, QVariantList args, QVariantMap options, bool remote) {
    auto sender = bus.baseService().mid(1);
    sender.replace(u'.', u'_');
    const auto token = uniqueToken();
    requestPath = u"/org/freedesktop/portal/desktop/request/"_s + sender + u'/' + token;
    operation = method;
    remoteRequest = remote;
    bindingChangedDuringList = false;
    options.insert(u"handle_token"_s, token);
    args.append(options);
    // Subscribe before sending: immediate portal responses can precede the method reply.
    if (!bus.connect(service, requestPath, requestInterface, u"Response"_s, this,
                     SLOT(response(uint,QVariantMap,QDBusMessage)))) {
        clearRequest();
        if (remote) automationEnded();
        emit changed();
        return;
    }
    const auto path = requestPath;
    auto *pending = new QDBusPendingCallWatcher(bus.asyncCall(call(desktop, remote ? remoteDesktop : shortcuts, method, args)), this);
    connect(pending, &QDBusPendingCallWatcher::finished, this, [this, path, remote](auto *watcher) {
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (path == requestPath && (reply.isError() || reply.value().path() != path)) {
            clearRequest();
            if (remote) automationEnded();
            emit changed();
        }
    });
    emit changed();
}

void Shortcut::clearRequest() {
    if (!requestPath.isEmpty())
        bus.disconnect(service, requestPath, requestInterface, u"Response"_s, this,
                       SLOT(response(uint,QVariantMap,QDBusMessage)));
    requestPath.clear();
    operation.clear();
}

void Shortcut::reset() {
    ++epoch;
    clearRequest();
    if (!session.isEmpty())
        bus.disconnect(service, session, sessionInterface, u"Closed"_s, this, SLOT(sessionClosed(QDBusMessage)));
    session.clear();
    automationEnded();
    status.fill(u"Unavailable"_s);
    activationTokens = {};
    emit changed();
}

void Shortcut::response(uint code, const QVariantMap &results, const QDBusMessage &message) {
    if (message.path() != requestPath) return;
    const auto method = operation;
    clearRequest();
    if (remoteRequest) {
        if (code == 0 && method == "CreateSession"_L1) {
            const auto handle = results.value(u"session_handle"_s);
            remoteSession = handle.metaType() == QMetaType::fromType<QDBusObjectPath>()
                ? handle.value<QDBusObjectPath>().path() : handle.toString();
            if (!remoteSession.isEmpty()) {
                bus.connect(service, remoteSession, sessionInterface, u"Closed"_s, this, SLOT(sessionClosed(QDBusMessage)));
                request(u"SelectDevices"_s, {QVariant::fromValue(QDBusObjectPath(remoteSession))}, {{u"types"_s, 1u}}, true);
                return;
            }
        } else if (code == 0 && method == "SelectDevices"_L1) {
            const auto handle = QVariant::fromValue(QDBusObjectPath(remoteSession));
            if (bus.call(call(desktop, clipboard, u"RequestClipboard"_s, {handle, QVariantMap{}}), QDBus::Block, 500).type() == QDBusMessage::ReplyMessage) {
                request(u"Start"_s, {handle, QString{}}, {}, true);
                return;
            }
        } else if (code == 0 && method == "Start"_L1 && (results.value(u"devices"_s).toUInt() & 1u)
                   && results.value(u"clipboard_enabled"_s).toBool()) {
            automation = true;
            emit automationNotice(u"Keyboard and clipboard access enabled. Press the shortcut again in your editor."_s);
            emit changed();
            return;
        }
        automationEnded();
        return;
    }
    if (method == "CreateSession"_L1 && code == 0) {
        session = results.value(u"session_handle"_s).toString();
        if (!session.isEmpty()) {
            bus.connect(service, session, sessionInterface, u"Closed"_s, this, SLOT(sessionClosed(QDBusMessage)));
            const ShortcutEntries entries{{action, {{u"description"_s, u"Text-to-Text"_s},
                                                     {u"preferred_trigger"_s, u"ALT+q"_s}}},
                                          {audioAction, {{u"description"_s, u"Text-to-Audio"_s}}}};
            request(u"BindShortcuts"_s, {QVariant::fromValue(QDBusObjectPath(session)),
                                        QVariant::fromValue(entries), QString{}});
            return;
        }
    } else if (code == 0 && !(method == "ListShortcuts"_L1 && bindingChangedDuringList)) {
        updateBinding(results.value(u"shortcuts"_s));
    } else if (method == "BindShortcuts"_L1 && code == 1) {
        status.fill(u"Unbound"_s);
    }
    emit changed();
}

void Shortcut::updateBinding(const QVariant &value) {
    status.fill(u"Unbound"_s);
    for (const auto &[id, info] : qdbus_cast<ShortcutEntries>(value)) {
        if (id != action && id != audioAction) continue;
        const auto trigger = info.value(u"trigger_description"_s).toString();
        if (!trigger.isEmpty()) status[id == audioAction] = trigger;
    }
}

void Shortcut::shortcutsChanged(const QDBusObjectPath &handle, const QDBusMessage &message) {
    if (handle.path() != session || message.arguments().size() != 2) return;
    if (operation == "ListShortcuts"_L1) bindingChangedDuringList = true;
    updateBinding(message.arguments().at(1));
    emit changed();
}

void Shortcut::shortcutActivated(const QDBusObjectPath &handle, const QString &id,
                                 qulonglong, const QVariantMap &options) {
    if (handle.path() == session && (id == action || id == audioAction)) {
        const auto index = id == audioAction;
        activationTokens[index] = options.value(u"activation_token"_s).toString();
        emit activated(index ? Mode::Audio : Mode::Text, activationTokens[index]);
    }
}

void Shortcut::shortcutReleased(const QDBusObjectPath &handle, const QString &id,
                                qulonglong, const QVariantMap &options) {
    if (handle.path() == session && (id == action || id == audioAction)) {
        const auto index = id == audioAction;
        emit released(index ? Mode::Audio : Mode::Text,
                      options.value(u"activation_token"_s, std::exchange(activationTokens[index], {})).toString());
    }
}

void Shortcut::sessionClosed(const QDBusMessage &message) {
    if (message.path() == session) reset();
    else if (message.path() == remoteSession) automationEnded();
}

void Shortcut::enableAutomation() {
    if (!automation && requestPath.isEmpty() && !session.isEmpty())
        request(u"CreateSession"_s, {}, {{u"session_handle_token"_s, uniqueToken()}}, true);
}

void Shortcut::automationEnded() {
    if (!remoteSession.isEmpty()) {
        bus.disconnect(service, remoteSession, sessionInterface, u"Closed"_s, this, SLOT(sessionClosed(QDBusMessage)));
        bus.asyncCall(call(remoteSession, sessionInterface, u"Close"_s));
        remoteSession.clear();
        emit automationNotice(u"Keyboard or clipboard access unavailable."_s);
    }
    automation = false;
    pasteData.clear();
    ++clipboardJob;
    if (std::exchange(copying, false)) emit selectionCopied({});
    emit changed();
}

void Shortcut::chord(int key, std::function<void(bool)> done) {
    struct Chord { int pending = 4; bool valid = true; };
    auto result = std::make_shared<Chord>();
    const auto handle = QVariant::fromValue(QDBusObjectPath(remoteSession));
    constexpr int control = 0xffe3; // XKB Control_L keysym.
    for (const auto [symbol, state] : {std::pair{control, 1u}, {key, 1u}, {key, 0u}, {control, 0u}}) {
        auto *pending = new QDBusPendingCallWatcher(bus.asyncCall(call(desktop, remoteDesktop,
            u"NotifyKeyboardKeysym"_s, {handle, QVariantMap{}, symbol, state}), 500), this);
        connect(pending, &QDBusPendingCallWatcher::finished, this, [result, done](auto *watcher) {
            result->valid &= !watcher->isError();
            if (watcher->isError()) qWarning() << "Keyboard portal rejected input:" << watcher->error().name();
            watcher->deleteLater();
            if (--result->pending == 0 && done) done(result->valid);
        });
    }
}

void Shortcut::copySelection() {
    if (!automationReady() || copying) return;
    copying = true;
    const auto job = ++clipboardJob;
    if (localTools) {
        waitingForCopyOffer = false;
        clipboardWatch.disconnect(this);
        connect(&clipboardWatch, &QProcess::readyReadStandardOutput, this, [this, job] {
            clipboardWatch.readAllStandardOutput();
            if (!copying || job != clipboardJob) return;
            if (!waitingForCopyOffer) {
                // Ignore the initial offer. Arm capture before sending Ctrl+C.
                waitingForCopyOffer = true;
                if (!localChord(46)) finishLocalCopy();
                return;
            }
            const auto current = readLocalClipboard();
            if (!current || current->size() > maxText) return;
            QStringDecoder decode(QStringDecoder::Utf8);
            const QString text = decode(*current);
            if (!decode.hasError() && !text.trimmed().isEmpty()) finishLocalCopy(text);
        });
        clipboardWatch.setStandardErrorFile(QProcess::nullDevice());
        clipboardWatch.start(u"wl-paste"_s, {u"--type"_s, u"text"_s, u"--watch"_s,
            u"sh"_s, u"-c"_s, u"wc -c >/dev/null; printf '\\n'"_s});
        QTimer::singleShot(1200, this, [this, job] {
            if (copying && job == clipboardJob) finishLocalCopy();
        });
        return;
    }
    chord('c');
    QTimer::singleShot(1000, this, [this, job] {
        if (job == clipboardJob && std::exchange(copying, false)) {
            if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE")) qInfo() << "[DEBUG-a4f2] capture timed out";
            emit selectionCopied({});
        }
    });
}

void Shortcut::finishLocalCopy(const QString &text) {
    copying = false;
    if (clipboardWatch.state() != QProcess::NotRunning) {
        clipboardWatch.kill();
        clipboardWatch.waitForFinished(100);
    }
    if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE"))
        qInfo() << "[DEBUG-a4f2] local copy produced fresh text:" << !text.isEmpty();
    emit selectionCopied(text);
}

void Shortcut::clipboardChanged(const QDBusObjectPath &handle, const QVariantMap &options) {
    if (handle.path() != remoteSession || options.value(u"session_is_owner"_s).toBool()) return;
    pasteData.clear();
    if (!copying) return;
    const auto types = qdbus_cast<QStringList>(options.value(u"mime_types"_s));
    if (qEnvironmentVariableIsSet("LANG_ASS_TRACE_CAPTURE"))
        qInfo() << "[DEBUG-a4f2] clipboard offer; supported text format:"
                << (types.contains(plainUtf8) || types.contains(u"UTF8_STRING"_s) || types.contains(u"text/plain"_s));
    for (const auto &type : {plainUtf8, u"UTF8_STRING"_s, u"text/plain"_s}) {
        if (!types.contains(type)) continue;
        const QDBusReply<QDBusUnixFileDescriptor> reply = bus.call(call(desktop, clipboard, u"SelectionRead"_s,
            {QVariant::fromValue(handle), type}), QDBus::Block, 250);
        QByteArray bytes;
        if (!reply.isValid()) qWarning() << "Clipboard portal rejected read:" << reply.error().name();
        else if (transfer(reply.value().fileDescriptor(), bytes, false)) {
            QStringDecoder decode(QStringDecoder::Utf8);
            const QString text = decode(bytes);
            if (!decode.hasError() && !text.trimmed().isEmpty()) {
                copying = false;
                emit selectionCopied(text);
                return;
            }
        }
    }
}

void Shortcut::pasteSelection(const QString &text, std::function<void(bool)> done) {
    if (localTools) {
        if (clipboardSource.state() != QProcess::NotRunning) {
            clipboardSource.kill();
            clipboardSource.waitForFinished(100);
        }
        clipboardSource.start(u"wl-copy"_s, {u"--foreground"_s, u"--sensitive"_s, u"--type"_s, plainUtf8});
        if (!clipboardSource.waitForStarted(150)) {
            done(false);
            return;
        }
        clipboardSource.write(text.toUtf8());
        clipboardSource.closeWriteChannel();
        const auto job = ++clipboardJob;
        QTimer::singleShot(150, this, [this, job, done] {
            done(job == clipboardJob && clipboardSource.state() != QProcess::NotRunning && localChord(47));
        });
        const auto source = clipboardSource.processId();
        QTimer::singleShot(1500, this, [this, source] {
            if (source && source == clipboardSource.processId()) clipboardSource.kill();
        });
        return;
    }
    if (!automation) {
        done(false);
        return;
    }
    pasteData = text.toUtf8();
    const auto job = ++clipboardJob;
    const auto reply = bus.call(call(desktop, clipboard, u"SetSelection"_s,
        {QVariant::fromValue(QDBusObjectPath(remoteSession)), QVariantMap{{u"mime_types"_s, QStringList{plainUtf8, u"text/plain"_s}}}}), QDBus::Block, 500);
    if (reply.type() == QDBusMessage::ReplyMessage) chord('v', std::move(done));
    else { pasteData.clear(); done(false); }
    QTimer::singleShot(1000, this, [this, job] { if (job == clipboardJob) pasteData.clear(); });
}

void Shortcut::clipboardTransfer(const QDBusObjectPath &handle, const QString &type, uint serial) {
    if (handle.path() != remoteSession) return;
    const auto id = QVariant::fromValue(handle);
    bool ok = false;
    if (!pasteData.isEmpty() && (type == plainUtf8 || type == "text/plain"_L1)) {
        const QDBusReply<QDBusUnixFileDescriptor> reply = bus.call(call(desktop, clipboard, u"SelectionWrite"_s,
            {id, serial}), QDBus::Block, 250);
        ok = reply.isValid() && transfer(reply.value().fileDescriptor(), pasteData, true);
    }
    bus.asyncCall(call(desktop, clipboard, u"SelectionWriteDone"_s, {id, serial, ok}));
}

void Shortcut::configure() {
    if (!configurable()) return;
    bus.asyncCall(call(desktop, shortcuts, u"ConfigureShortcuts"_s,
                      {QVariant::fromValue(QDBusObjectPath(session)), QString{}, QVariantMap{}}));
}

void Shortcut::refresh() {
    if (configurable()) request(u"ListShortcuts"_s, {QVariant::fromValue(QDBusObjectPath(session))});
}

void Shortcut::showPicker(QWidget &picker, const QString &token) {
    if (token.isEmpty()) {
        const bool alreadyVisible = picker.isVisible();
        picker.show();
        if (alreadyVisible)
            if (auto *window = picker.windowHandle()) window->requestActivate();
        return;
    }
    // Qt's xdg-shell integration consumes this token on show/activation.
    const auto previous = qgetenv("XDG_ACTIVATION_TOKEN");
    qputenv("XDG_ACTIVATION_TOKEN", token.toUtf8());
    picker.show();
    if (qgetenv("XDG_ACTIVATION_TOKEN") == token.toUtf8())
        if (auto *window = picker.windowHandle()) window->requestActivate();
    if (previous.isNull()) qunsetenv("XDG_ACTIVATION_TOKEN");
    else qputenv("XDG_ACTIVATION_TOKEN", previous);
}

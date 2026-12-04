#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QProcess>
#include <QStandardPaths>
#include <array>
#include <functional>

inline constexpr auto appId = "io.github.lang_ass.LangAss";

class QWidget;
enum class Mode { Text, Audio };

class Shortcut final : public QObject {
    Q_OBJECT
public:
    explicit Shortcut(QObject *parent = nullptr);
    ~Shortcut() override;
    QString binding(Mode mode = Mode::Text) const { return status[static_cast<unsigned>(mode)]; }
    bool configurable() const { return !session.isEmpty() && requestPath.isEmpty(); }
    void configure();
    void refresh();
    bool automationReady() const { return localTools; }
    void copySelection();
    void pasteSelection(const QString &text, std::function<void(bool)> done);
    static void showPicker(QWidget &picker, const QString &token);

signals:
    void changed();
    void activated(Mode mode, const QString &token);
    void released(Mode mode, const QString &token);
    void selectionCopied(const QString &text);
    void automationNotice(const QString &message);

private slots:
    void response(uint code, const QVariantMap &results, const QDBusMessage &message);
    void shortcutsChanged(const QDBusObjectPath &handle, const QDBusMessage &message);
    void shortcutActivated(const QDBusObjectPath &handle, const QString &id,
                           qulonglong timestamp, const QVariantMap &options);
    void sessionClosed(const QDBusMessage &message);
    void shortcutReleased(const QDBusObjectPath &, const QString &, qulonglong, const QVariantMap &);
    void clipboardChanged(const QDBusObjectPath &, const QVariantMap &);
    void clipboardTransfer(const QDBusObjectPath &, const QString &, uint);

private:
    void start();
    void request(const QString &method, QVariantList args, QVariantMap options = {}, bool remote = false);
    void automationEnded();
    void chord(int key, std::function<void(bool)> done = {});
    void finishLocalCopy(const QString &text = {});
    void clearRequest();
    void reset();
    void updateBinding(const QVariant &shortcuts);

    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("lang-ass-shortcuts"));
    QString session, requestPath, operation;
    std::array<QString, 2> status{QStringLiteral("Unavailable"), QStringLiteral("Unavailable")};
    unsigned epoch = 0;
    bool portalLost = false;
    bool bindingChangedDuringList = false;
    QString remoteSession;
    std::array<QString, 2> activationTokens;
    QByteArray pasteData;
    QProcess clipboardWatch;
    bool waitingForCopyOffer = false;
    QProcess clipboardSource;
    const bool localTools = !QStandardPaths::findExecutable(QStringLiteral("ydotool")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("wl-copy")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("wl-paste")).isEmpty();
    unsigned clipboardJob = 0;
    bool automation = false, copying = false, remoteRequest = false;
};

#pragma once
#include <QDialog>
#include <QNetworkAccessManager>
#include <QSettings>
#include <QTemporaryDir>
#include <QCryptographicHash>
#include <QFile>
#include <QJsonObject>
#include <memory>
#include <functional>

class QListWidget;
class QLabel;
class QPushButton;

class Models final : public QDialog {
public:
    explicit Models(QWidget *parent = nullptr);
    QString selection(bool proofread) const;
    QString speech() const;
    bool grammar(const QString &path) const;
    void setBusy(bool busy);
private:
    void showEvent(QShowEvent *event) override;
    struct Asset { QString file; qint64 size; QByteArray digest; };
    struct Install { QString repo, revision; QList<Asset> files; QString role; };
    static Install defaults(int index);
    QString identity(const Install &install) const;
    bool valid(const QString &dir, const Install &install, bool hash) const;
    void catalog(const QString &reference);
    void request(const QUrl &url, std::function<void(QByteArray)> done);
    void start(Install install);
    void next();
    void finish(const QString &message);
    void refresh();
    void assign(bool proofread);
    void remove();
    QString root;
    QSettings settings;
    QNetworkAccessManager network;
    QNetworkReply *reply = nullptr;
    std::unique_ptr<QTemporaryDir> staging;
    QFile target;
    QCryptographicHash digest{QCryptographicHash::Sha256};
    Install current;
    int part = 0;
    qint64 received = 0;
    bool busy = false, transferring = false;
    QListWidget *inventory;
    QLabel *status, *speechLabel;
    QPushButton *cancel;
    QList<QPushButton *> actions;
};

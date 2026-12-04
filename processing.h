#pragma once

#include <QProcess>
#include <QTimer>
#include <functional>

enum class Prompt { Proofread, Rewrite, NormalRead, SummaryRead };

class Stage final : public QObject {
public:
    Stage();
    ~Stage() override;
    void start(Prompt prompt, const QString &model, bool grammar, const QString &text,
               std::function<void(QByteArray, QString)> completed);
    void cancel();
    static constexpr qsizetype maxPcm = 24000 * 2 * 300;

private:
    void drain();
    void finish(int code);
    QProcess process;
    QTimer timer;
    QByteArray input, output;
    QString failure;
    qsizetype limit = 0;
    bool speech = false;
    std::function<void(QByteArray, QString)> done;
};

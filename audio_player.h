#pragma once

#include <QAudioSink>
#include <QBuffer>
#include <QDialog>
#include <QLabel>
#include <QMediaDevices>
#include <QPushButton>
#include <QVBoxLayout>

class AudioPlayer final : public QDialog {
public:
    explicit AudioPlayer(QByteArray pcm) {
        setWindowTitle(tr("Audio result"));
        auto *layout = new QVBoxLayout(this);
        auto *status = new QLabel(tr("Ready"));
        layout->addWidget(status);
        auto *play = new QPushButton(tr("Play"));
        auto *pause = new QPushButton(tr("Pause"));
        auto *stop = new QPushButton(tr("Stop"));
        for (auto *button : {play, pause, stop}) layout->addWidget(button);
        QAudioFormat format;
        format.setSampleRate(24000);
        format.setChannelCount(1);
        format.setSampleFormat(QAudioFormat::Int16);
        const auto device = QMediaDevices::defaultAudioOutput();
        if (device.isNull() || !device.isFormatSupported(format) || pcm.isEmpty() || pcm.size() % 2) {
            status->setText(tr("Cannot play this result. Check the default audio device and try again."));
            for (auto *button : {play, pause, stop}) button->setEnabled(false);
            return;
        }
        buffer.setData(std::move(pcm));
        buffer.open(QIODevice::ReadOnly);
        sink = std::make_unique<QAudioSink>(device, format);
        connect(play, &QPushButton::clicked, this, &AudioPlayer::start);
        connect(pause, &QPushButton::clicked, this, [this] { if (sink->state() == QtAudio::ActiveState) sink->suspend(); });
        connect(stop, &QPushButton::clicked, this, &AudioPlayer::reset);
        connect(sink.get(), &QAudioSink::stateChanged, this, [this, status](QtAudio::State state) {
            if (sink->error() != QtAudio::NoError)
                status->setText(tr("Playback failed. Check the default audio device and try Play again."));
            else if (state == QtAudio::ActiveState) status->setText(tr("Playing"));
            else if (state == QtAudio::SuspendedState) status->setText(tr("Paused"));
            else if (state == QtAudio::IdleState) status->setText(tr("Ready to replay"));
            else status->setText(tr("Stopped"));
        });
    }

    void start() {
        if (!sink || sink->state() == QtAudio::ActiveState) return;
        if (sink->state() == QtAudio::SuspendedState) sink->resume();
        else { reset(); sink->start(&buffer); }
    }

    void reset() {
        if (sink) sink->reset();
        if (buffer.isOpen()) buffer.seek(0);
    }

private:
    QBuffer buffer;
    std::unique_ptr<QAudioSink> sink;
};

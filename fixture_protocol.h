#pragma once

#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <optional>

namespace FixtureProtocol {
inline constexpr qint64 maxFrame = 512 * 1024;
inline constexpr int captureMs = 300;
inline constexpr int focusMs = 800;
inline constexpr int targetMs = 120000;

inline bool send(QLocalSocket &socket, const QJsonObject &message) {
    auto frame = QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n';
    return frame.size() <= maxFrame && socket.write(frame) == frame.size();
}

// Return an empty object for malformed frames and nullopt for incomplete frames.
inline std::optional<QJsonObject> receive(QLocalSocket &socket) {
    if (!socket.canReadLine()) {
        if (socket.bytesAvailable() >= maxFrame) return QJsonObject{};
        return std::nullopt;
    }
    const auto frame = socket.readLine(maxFrame + 1);
    if (frame.size() > maxFrame || !frame.endsWith('\n')) return QJsonObject{};
    return QJsonDocument::fromJson(frame).object();
}
}

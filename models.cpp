#include "models.h"
#include <QDir>
#include <QDataStream>
#include <QFileInfo>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QVBoxLayout>
#include <QShowEvent>
#include <fcntl.h>
#include <linux/fs.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
const auto hub = u"https://huggingface.co/"_s;
const auto proof = u"models/proofread"_s;
const auto general = u"models/general"_s;
const QRegularExpression repoSyntax(u"^[A-Za-z0-9_][A-Za-z0-9_.-]*/[A-Za-z0-9_][A-Za-z0-9_.-]*$"_s);
const QRegularExpression revisionSyntax(u"^[a-f0-9]{40}$"_s);
const QRegularExpression hashSyntax(u"^[a-f0-9]{64}$"_s);
const QRegularExpression fileSyntax(u"^[A-Za-z0-9_][A-Za-z0-9_.-]*\\.gguf$"_s, QRegularExpression::CaseInsensitiveOption);
const QRegularExpression splitSyntax(u"-[0-9]+-of-[0-9]+\\.gguf$"_s, QRegularExpression::CaseInsensitiveOption);
bool singleFile(const QString &name) {
    for (const auto &part : name.split(u'/')) {
        static const QRegularExpression component(u"^[A-Za-z0-9_][A-Za-z0-9_.-]*$"_s);
        if (!component.match(part).hasMatch()) return false;
    }
    return fileSyntax.match(name.section(u'/', -1)).hasMatch() && !splitSyntax.match(name).hasMatch()
        && !name.section(u'/', -1).startsWith(u"mmproj", Qt::CaseInsensitive);
}
QNetworkRequest https(const QUrl &url) {
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(5);
    req.setTransferTimeout(30000);
    return req;
}

// Inspect only bounded GGUF metadata; never load tensors in the tray process.
bool chatGguf(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.read(4) != "GGUF") return false;
    QDataStream in(&file);
    in.setByteOrder(QDataStream::LittleEndian);
    quint32 version;
    quint64 tensors, count;
    in >> version >> tensors >> count;
    if ((version != 2 && version != 3) || !tensors || count > 65536) return false;
    constexpr qint64 cap = 64 * 1024 * 1024;
    auto skip = [&](quint64 bytes) {
        return file.pos() <= cap && file.pos() <= file.size()
               && bytes <= quint64(cap - file.pos()) && bytes <= quint64(file.size() - file.pos())
               && file.seek(file.pos() + qint64(bytes));
    };
    auto string = [&](QByteArray *value) {
        quint64 size;
        in >> size;
        if (!value) return in.status() == QDataStream::Ok && skip(size);
        if (in.status() != QDataStream::Ok || size > 65536) return false;
        *value = file.read(qint64(size));
        return quint64(value->size()) == size;
    };
    constexpr quint64 widths[]{1, 1, 2, 2, 4, 4, 4, 1, 0, 0, 8, 8, 8};
    QByteArray arch, tmpl;
    for (quint64 i = 0; i < count && file.pos() < cap; ++i) {
        QByteArray key;
        quint32 type;
        if (!string(&key)) return false;
        in >> type;
        if (in.status() != QDataStream::Ok || type >= std::size(widths)) return false;
        if (key.startsWith("split.") || key.startsWith("clip.")) return false;
        if (type == 8) {
            if (!string(key == "general.architecture" ? &arch : key == "tokenizer.chat_template" ? &tmpl : nullptr)) return false;
        } else if (type == 9) {
            quint32 item;
            quint64 entries;
            in >> item >> entries;
            if (in.status() != QDataStream::Ok || item >= std::size(widths) || item == 9 || entries > 4000000) return false;
            if (item == 8) {
                for (quint64 j = 0; j < entries; ++j) if (!string(nullptr)) return false;
            } else if (!skip(entries * widths[item])) return false;
        } else if (!skip(widths[type])) return false;
    }
    return file.pos() < cap && !tmpl.trimmed().isEmpty() && !arch.isEmpty()
        && arch != "t5" && arch != "t5encoder" && arch != "clip";
}
}

Models::Install Models::defaults(int index) {
    if (index == 0) return {u"nirajr/coedit-small-gguf"_s, u"f3824382ade5f6d91f644807ffe6e30e847eaff4"_s,
        {{u"coedit-small-q8_0.gguf"_s, 82867072, "b1cea50cb880e6525fd05f08f9b15104229ecabbbdda7023bce790ce057c3658"}}, proof};
    if (index == 1) return {u"unsloth/SmolLM2-360M-Instruct-GGUF"_s, u"391ed11137586e383b1be0fab9acf01d282c2e11"_s,
        {{u"SmolLM2-360M-Instruct-Q5_K_M.gguf"_s, 289944160, "0d3040f47b83cd279fc653877059829cbd6e17f972f82a03f686f7d5f3834440"}}, general};
    return {u"Hansda/Libra-TTS-INT8-ONNX"_s, u"c067e27d673c3cb59c0d47772bffb3a71f990fb5"_s, {
        {u"LICENSE"_s, 11357, "c71d239df91726fc519c6eb72d318ec65820627232b2f796219e87dcf35d0ab4"},
        {u"config.json"_s, 5117, "d303cca62a64645eab90a33701efeb4a8651bcc1f0cb8a9f1938a8d072a27bab"},
        {u"tokenizer.json"_s, 11424108, "21cbba93fc2b3723c68db44ba5a8ff1a22a3f7bed34a5adbd5a165e17fff551c"},
        {u"onnx/talker.onnx"_s, 427610659, "da37b73f3edf30284b62e7c03590d0d72edcc163793af3fff7d43b4a8cbf8c63"},
        {u"onnx/predictor.onnx"_s, 104548272, "e2d270b8180ac8df434b2b9181108671de945de7b25d72f0d5587fdcb40a0f21"},
        {u"onnx/decoder.onnx"_s, 227371791, "00c46a866d781ce2e3f865909994d8da8ba3154e2f849f5bcca8185e42ff7ce8"},
        {u"frontend/en_acronyms.txt"_s, 10494, "7c2c2340b237d12e6afe6dafbb389936900879468817cc155ff01b35ece6b78a"},
        {u"frontend/en_lexicon.tsv"_s, 10847, "38bef48d028c75d0a2ac140d5411d90ce4efc58ac9f79a9ccb0506e060f749f3"},
        {u"frontend/zh_rare_tokens.json"_s, 118848, "87edf2f08cdb9db1b3632b5004fcb7dd449d364b7c9766967f790985a9cf2cd3"},
        {u"README.md"_s, 1698, "f863f48eb4213e230388e614a0990a437e07355c0bf2b2c618ddadb725a3171c"}}, {}};
}

Models::Models(QWidget *parent) : QDialog(parent), root(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + u"/models"_s) {
    setWindowTitle(tr("Model Setup"));
    resize(620, 380);
    network.setProxy(QNetworkProxy::NoProxy);
    QDir().mkpath(root);
    for (const auto &entry : QDir(root).entryInfoList({u".stage-*"_s}, QDir::Dirs | QDir::Hidden | QDir::NoSymLinks))
        QDir(entry.absoluteFilePath()).removeRecursively();
    auto *layout = new QVBoxLayout(this);
    speechLabel = new QLabel;
    layout->addWidget(speechLabel);
    for (const auto &[label, index] : {std::pair{tr("Download Proofread default"), 0},
            {tr("Download Rewrite and Summary Read default"), 1}, {tr("Download or repair Libra TTS"), 2}}) {
        auto *button = new QPushButton(label);
        layout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, index] { start(defaults(index)); });
    }
    auto *custom = new QPushButton(tr("Download public Hugging Face model..."));
    layout->addWidget(custom);
    connect(custom, &QPushButton::clicked, this, [this] {
        if (reply || transferring) return;
        bool ok = false;
        const auto ref = QInputDialog::getText(this, tr("Model reference"), tr("owner/repo or owner/repo:filename.gguf"),
                                              QLineEdit::Normal, {}, &ok);
        if (ok) catalog(ref.trimmed());
    });
    layout->addWidget(new QLabel(tr("Installed Models")));
    inventory = new QListWidget;
    layout->addWidget(inventory);
    for (const auto &[label, action] : {std::pair{tr("Use for Proofread"), 0},
            {tr("Use for Rewrite and Summary Read"), 1}, {tr("Remove"), 2}, {tr("Repair"), 3}}) {
        auto *button = new QPushButton(label);
        layout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, action] {
            if (action < 2) assign(action == 0);
            else if (action == 2) remove();
            else if (auto *item = inventory->currentItem()) {
                const auto record = item->data(Qt::UserRole + 1).toJsonObject();
                start({record.value(u"repo"_s).toString(), record.value(u"revision"_s).toString(),
                       {{record.value(u"file"_s).toString(), record.value(u"size"_s).toInteger(),
                         record.value(u"digest"_s).toString().toLatin1()}}, {}});
            }
        });
        actions.append(button);
    }
    status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    cancel = new QPushButton(tr("Cancel download"));
    cancel->setEnabled(false);
    layout->addWidget(cancel);
    connect(cancel, &QPushButton::clicked, this, [this] { finish(tr("Cancelled. Choose Download again to retry.")); });
    connect(inventory, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        const bool ready = item && item->data(Qt::UserRole + 2).toBool();
        actions[0]->setEnabled(ready);
        actions[1]->setEnabled(ready && item->data(Qt::UserRole).toString() != identity(defaults(0)));
        actions[2]->setEnabled(item && !busy && !transferring);
        actions[3]->setEnabled(item && !busy && !transferring);
    });
    refresh();
}

QString Models::identity(const Install &install) const {
    const auto key = (install.repo + u'/' + install.revision + u'/' + install.files.first().file).toUtf8()
                   + install.files.first().digest;
    return QString::fromLatin1(QCryptographicHash::hash(key, QCryptographicHash::Sha256).toHex());
}

bool Models::valid(const QString &dir, const Install &install, bool hash) const {
    if (QFileInfo(dir).canonicalFilePath() != dir) return false;
    for (const auto &asset : install.files) {
        const auto path = dir + u'/' + asset.file;
        const QFileInfo info(path);
        if (!info.isFile() || info.canonicalFilePath() != path || info.size() != asset.size) return false;
        if (hash) {
            QFile data(path);
            QCryptographicHash sha(QCryptographicHash::Sha256);
            if (!data.open(QIODevice::ReadOnly) || !sha.addData(&data) || sha.result().toHex() != asset.digest) return false;
        }
    }
    return true;
}

QString Models::speech() const {
    const auto def = defaults(2);
    const auto dir = root + u'/' + identity(def);
    return valid(dir, def, true) ? dir : QString{};
}

QString Models::selection(bool forProofread) const {
    const auto key = settings.value(forProofread ? proof : general).toString();
    if (!hashSyntax.match(key).hasMatch()) return {};
    const auto dir = root + u'/' + key;
    QFile meta(dir + u"/install.json"_s);
    if (!meta.open(QIODevice::ReadOnly)) return {};
    const auto o = QJsonDocument::fromJson(meta.read(16384)).object();
    const auto file = o.value(u"file"_s).toString();
    if (!singleFile(file)) return {};
    Install model{o.value(u"repo"_s).toString(), o.value(u"revision"_s).toString(),
        {{file, o.value(u"size"_s).toInteger(), o.value(u"digest"_s).toString().toLatin1()}}, {}};
    if (!forProofread && key == identity(defaults(0))) return {};
    if (identity(model) != key || !valid(dir, model, true)) return {};
    return dir + u'/' + file;
}

bool Models::grammar(const QString &path) const {
    return path == root + u'/' + identity(defaults(0)) + u'/' + defaults(0).files.first().file;
}

void Models::setBusy(bool value) {
    busy = value;
    actions[2]->setEnabled(inventory->currentItem() && !busy && !transferring);
    actions[3]->setEnabled(inventory->currentItem() && !busy && !transferring);
}

void Models::showEvent(QShowEvent *event) {
    QDialog::showEvent(event);
    refresh();
}

void Models::request(const QUrl &url, std::function<void(QByteArray)> done) {
    reply = network.get(https(url));
    reply->setReadBufferSize(1024 * 1024 + 1);
    auto *r = reply;
    connect(r, &QNetworkReply::readyRead, this, [r] { if (r->bytesAvailable() > 1024 * 1024) r->abort(); });
    connect(r, &QNetworkReply::finished, this, [this, r, done = std::move(done)] {
        reply = nullptr;
        const auto bytes = r->error() == QNetworkReply::NoError && r->bytesAvailable() <= 1024 * 1024
                         ? r->readAll() : QByteArray{};
        r->deleteLater();
        done(bytes);
    });
}

void Models::catalog(const QString &reference) {
    const auto repo = reference.section(u':', 0, 0);
    const auto wanted = reference.section(u':', 1);
    if (!repoSyntax.match(repo).hasMatch() || (reference.contains(u':') && !singleFile(wanted))) {
        finish(tr("Enter a public repository or a single GGUF filename."));
        return;
    }
    status->setText(tr("Resolving repository..."));
    cancel->setEnabled(true);
    request(QUrl(hub + u"api/models/"_s + repo), [this, repo, wanted](const QByteArray &metadata) {
        const auto revision = QJsonDocument::fromJson(metadata).object().value(u"sha"_s).toString();
        if (!revisionSyntax.match(revision).hasMatch()) { finish(tr("Could not resolve the public repository. Try again.")); return; }
        request(QUrl(hub + u"api/models/"_s + repo + u"/tree/"_s + revision + u"?recursive=true&limit=1000"_s),
                [this, repo, revision, wanted](const QByteArray &tree) {
            QList<Asset> files;
            QStringList options;
            const auto entries = QJsonDocument::fromJson(tree).array();
            if (entries.size() >= 1000) { finish(tr("This catalog is too large to enumerate.")); return; }
            for (const auto &value : entries) {
                const auto entry = value.toObject();
                const auto file = entry.value(u"path"_s).toString();
                if (entry.value(u"type"_s).toString() != u"file" || !singleFile(file) || (!wanted.isEmpty() && wanted != file)) continue;
                const auto lfs = entry.value(u"lfs"_s).toObject();
                const auto size = lfs.value(u"size"_s).toInteger();
                const auto sha = lfs.value(u"oid"_s).toString();
                if (size <= 0 || !hashSyntax.match(sha).hasMatch()) continue;
                files.append({file, size, sha.toLatin1()});
                options.append(file + u" ("_s + locale().formattedDataSize(size) + u')');
            }
            if (files.isEmpty()) { finish(tr("No matching single-file GGUF with a verified LFS digest was found.")); return; }
            int index = 0;
            if (files.size() > 1) {
                bool ok = false;
                const auto choice = QInputDialog::getItem(this, tr("Download model"), tr("Choose a GGUF file"), options, 0, false, &ok);
                if (!ok) { finish(tr("Cancelled.")); return; }
                index = options.indexOf(choice);
            }
            start({repo, revision, {files.at(index)}, {}});
        });
    });
}

void Models::start(Install install) {
    if (reply || transferring) return;
    if (!repoSyntax.match(install.repo).hasMatch() || !revisionSyntax.match(install.revision).hasMatch()
        || install.files.isEmpty()) { finish(tr("Invalid model metadata.")); return; }
    qint64 total = 0;
    for (const auto &file : install.files) {
        if (file.size <= 0 || file.size > (1LL << 40) || !hashSyntax.match(QString::fromLatin1(file.digest)).hasMatch()
            || (install.files.size() == 1 && !singleFile(file.file))) { finish(tr("Invalid asset metadata.")); return; }
        total += file.size;
    }
    const auto published = root + u'/' + identity(install);
    if (valid(published, install, true)) {
        if (!install.role.isEmpty() && settings.value(install.role).toString().isEmpty()) settings.setValue(install.role, identity(install));
        finish(tr("Already installed."));
        return;
    }
    if (busy && QFileInfo::exists(published)) { finish(tr("Close the current request before repairing assets.")); return; }
    const QStorageInfo storage(root);
    if (!storage.isReady() || storage.bytesAvailable() < total + 1048576) { finish(tr("Not enough disk space for this download.")); return; }
    staging = std::make_unique<QTemporaryDir>(root + u"/.stage-XXXXXX"_s);
    if (!staging->isValid()) { finish(tr("Could not create model staging directory.")); return; }
    current = std::move(install);
    transferring = true;
    part = 0;
    cancel->setEnabled(true);
    next();
}

void Models::next() {
    if (part == current.files.size()) {
        const auto key = identity(current);
        const auto dest = root + u'/' + key;
        if (current.files.size() == 1) {
            const auto &a = current.files.first();
            if (key != identity(defaults(0)) && !chatGguf(staging->filePath(a.file))) {
                finish(tr("Unsupported GGUF. Choose a single-file text model with a chat template.")); return;
            }
            QFile meta(staging->filePath(u"install.json"_s));
            const auto record = QJsonDocument(QJsonObject{{u"repo"_s, current.repo}, {u"revision"_s, current.revision},
                {u"file"_s, a.file}, {u"size"_s, a.size}, {u"digest"_s, QString::fromLatin1(a.digest)}, {u"identity"_s, key}}).toJson();
            if (!meta.open(QIODevice::WriteOnly) || meta.write(record) != record.size() || !meta.flush()) {
                finish(tr("Could not write install metadata.")); return;
            }
        }
        const bool replacing = QFileInfo::exists(dest);
        if (replacing && busy) { finish(tr("Close active requests before repairing assets.")); return; }
        // Exchange whole directories; staging cleanup removes the old install only after publication.
        const auto from = QFile::encodeName(staging->path()), to = QFile::encodeName(dest);
        if (::syscall(SYS_renameat2, AT_FDCWD, from.constData(), AT_FDCWD, to.constData(),
                      replacing ? RENAME_EXCHANGE : RENAME_NOREPLACE) != 0) {
            finish(tr("Could not publish verified assets. Retry the download."));
            return;
        }
        if (!current.role.isEmpty() && settings.value(current.role).toString().isEmpty()) settings.setValue(current.role, key);
        finish(tr("Installed."));
        return;
    }
    const auto a = current.files.at(part);
    const auto path = staging->filePath(a.file);
    QDir().mkpath(QFileInfo(path).absolutePath());
    target.setFileName(path);
    if (!target.open(QIODevice::WriteOnly)) { finish(tr("Could not write the download.")); return; }
    received = 0;
    digest.reset();
    status->setText(tr("Downloading %1 (%2)").arg(a.file, locale().formattedDataSize(a.size)));
    reply = network.get(https(QUrl(hub + current.repo + u"/resolve/"_s + current.revision + u'/' + a.file)));
    reply->setReadBufferSize(65536);
    auto *r = reply;
    const auto consume = [this, r, a] {
        while (r->bytesAvailable()) {
            const auto bytes = r->read(65536);
            if (bytes.isEmpty()) break;
            if (bytes.size() > a.size - received || target.write(bytes) != bytes.size()) return false;
            received += bytes.size();
            digest.addData(bytes);
        }
        return true;
    };
    connect(r, &QNetworkReply::readyRead, this, [this, consume] {
        if (!consume()) finish(tr("Download exceeded its expected size or could not be written."));
    });
    connect(r, &QNetworkReply::downloadProgress, this, [this, a](qint64 bytes, qint64) {
        status->setText(tr("Downloading %1: %2 of %3").arg(a.file, locale().formattedDataSize(bytes), locale().formattedDataSize(a.size)));
    });
    connect(r, &QNetworkReply::finished, this, [this, r, a, consume] {
        reply = nullptr;
        const bool ok = r->error() == QNetworkReply::NoError && consume() && received == a.size
                        && digest.result().toHex() == a.digest && target.flush();
        r->deleteLater();
        target.close();
        if (!ok) { finish(tr("Download failed size or digest verification. Retry the download.")); return; }
        ++part;
        next();
    });
}

void Models::finish(const QString &message) {
    if (reply) {
        auto *r = std::exchange(reply, nullptr);
        r->disconnect(this);
        r->abort();
        r->deleteLater();
    }
    target.close();
    staging.reset();
    transferring = false;
    status->setText(message);
    cancel->setEnabled(false);
    refresh();
}

void Models::refresh() {
    inventory->clear();
    for (auto *button : actions) button->setEnabled(false);
    speechLabel->setText(speech().isEmpty() ? tr("Libra TTS is not ready") : tr("Libra TTS assets verified"));
    const auto p = settings.value(proof).toString(), g = settings.value(general).toString();
    for (const auto &dir : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
        const auto key = dir.fileName();
        if (!hashSyntax.match(key).hasMatch()) continue;
        QFile meta(dir.absoluteFilePath() + u"/install.json"_s);
        if (!meta.open(QIODevice::ReadOnly)) continue;
        const auto o = QJsonDocument::fromJson(meta.read(16384)).object();
        const auto file = o.value(u"file"_s).toString();
        if (!singleFile(file)) continue;
        const auto size = o.value(u"size"_s).toInteger();
        auto label = o.value(u"repo"_s).toString() + u" / "_s + file + u" ("_s + locale().formattedDataSize(size) + u')';
        Install record{o.value(u"repo"_s).toString(), o.value(u"revision"_s).toString(),
            {{file, size, o.value(u"digest"_s).toString().toLatin1()}}, {}};
        const bool ready = identity(record) == key && valid(dir.absoluteFilePath(), record, isVisible());
        if (!ready) label += tr(" [unavailable]");
        if (key == p) label += tr(" [Proofread]");
        if (key == g) label += tr(" [Rewrite and Summary Read]");
        auto *item = new QListWidgetItem(label, inventory);
        item->setData(Qt::UserRole, key);
        item->setData(Qt::UserRole + 1, o);
        item->setData(Qt::UserRole + 2, ready);
    }
}

void Models::assign(bool forProofread) {
    auto *item = inventory->currentItem();
    if (!item) return;
    const auto key = item->data(Qt::UserRole).toString();
    if (!forProofread && key == identity(defaults(0))) { status->setText(tr("CoEdIT is Proofread-only.")); return; }
    const auto role = forProofread ? proof : general;
    const auto previous = settings.value(role);
    settings.setValue(role, key);
    if (selection(forProofread).isEmpty()) {
        settings.setValue(role, previous);
        status->setText(tr("This model is unavailable or corrupt. Repair it first."));
    } else status->setText(tr("Model selected for the next request."));
    refresh();
}

void Models::remove() {
    auto *item = inventory->currentItem();
    if (!item) return;
    if (busy || transferring) { status->setText(tr("Close the active request or download before removing a model.")); return; }
    const auto key = item->data(Qt::UserRole).toString();
    if (QMessageBox::question(this, tr("Remove model"), tr("Remove this model and clear its assignments?")) != QMessageBox::Yes || busy || transferring) return;
    if (!QDir(root + u'/' + key).removeRecursively()) { status->setText(tr("Could not remove this model.")); return; }
    for (const auto &role : {proof, general}) if (settings.value(role).toString() == key) settings.remove(role);
    status->setText(tr("Removed."));
    refresh();
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#pragma once
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QVariant>
#include <functional>

namespace luvarek {
// Embedded "nvim --embed" process and its msgpack-rpc channel.
class NvimClient : public QObject {
    Q_OBJECT
public:
    using Reply = std::function<void(const QVariant &result, const QString &error)>;
    explicit NvimClient(QObject *parent = nullptr);
    ~NvimClient() override;
    bool start(const QStringList &files);
    void request(const QString &method, const QVariantList &params, Reply reply = {});
    void lua(const QString &code, const QVariantList &args = {}, Reply reply = {});
    void input(const QString &keys) { request("nvim_input", {keys}); }
signals:
    void notification(const QString &method, const QVariantList &params);
    void exited();
private:
    void read();
    QProcess proc_;
    QByteArray buf_;
    QHash<quint32, Reply> pending_;
    quint32 nextId_ = 0;
};
}

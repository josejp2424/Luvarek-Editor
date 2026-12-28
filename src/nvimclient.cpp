// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#include "nvimclient.h"
#include "msgpack.h"
#include <QProcessEnvironment>
#include <pwd.h>
#include <unistd.h>
#include <sys/stat.h>

namespace luvarek {

NvimClient::NvimClient(QObject *parent) : QObject(parent)
{
    proc_.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(&proc_, &QProcess::readyReadStandardOutput, this, &NvimClient::read);
    connect(&proc_, &QProcess::finished, this, &NvimClient::exited);
}

NvimClient::~NvimClient()
{
    proc_.disconnect(this);
    if (proc_.state() != QProcess::NotRunning) {
        proc_.closeWriteChannel();
        if (!proc_.waitForFinished(1500)) proc_.kill();
    }
}

bool NvimClient::start(const QStringList &files)
{
    QStringList args{"--embed", "--cmd", "set shortmess+=I"};
    if (geteuid()==0) {
        // Inherit visual settings only: do not execute a normal user's init.lua
        // as root simply because a graphical privilege launcher preserved HOME.
        auto env=QProcessEnvironment::systemEnvironment();
        struct stat homeStat {};
        const QByteArray home=env.value("HOME").toLocal8Bit();
        if (home.isEmpty() || stat(home.constData(),&homeStat)!=0 || homeStat.st_uid!=0) {
            if(const passwd *root=getpwuid(0);root&&root->pw_dir)
                env.insert("HOME",QString::fromLocal8Bit(root->pw_dir));
        }
        for (const char *name:{"XDG_CONFIG_HOME","XDG_DATA_HOME","XDG_STATE_HOME","XDG_CACHE_HOME"}) {
            const QByteArray path=env.value(QString::fromLatin1(name)).toLocal8Bit();
            struct stat info {};
            if (!path.isEmpty() && (stat(path.constData(),&info)!=0 || info.st_uid!=0))
                env.remove(QString::fromLatin1(name));
        }
        env.remove("VIMINIT");
        env.remove("EXINIT");
        proc_.setProcessEnvironment(env);
    }
    if (!files.isEmpty()) args << "--" << files;
    proc_.start("nvim", args);
    return proc_.waitForStarted(5000);
}

void NvimClient::request(const QString &method, const QVariantList &params, Reply reply)
{
    const quint32 id = ++nextId_;
    if (reply) pending_.insert(id, std::move(reply));
    QByteArray out;
    mp::encode(out, QVariantList{0, id, method, params});
    proc_.write(out);
}

void NvimClient::lua(const QString &code, const QVariantList &args, Reply reply)
{
    request("nvim_exec_lua", {code, args}, std::move(reply));
}

void NvimClient::read()
{
    buf_ += proc_.readAllStandardOutput();
    // One message is removed before it is dispatched: a callback may open a
    // dialog, and the nested event loop then re-enters this function safely.
    for (;;) {
        qsizetype pos = 0;
        QVariant v;
        const mp::Result r = mp::decode(buf_, pos, v);
        if (r == mp::Result::Incomplete) return;
        if (r == mp::Result::Invalid) { qWarning("invalid data from nvim"); proc_.kill(); return; }
        buf_.remove(0, pos);
        const QVariantList m = v.toList();
        if (m.size() == 3 && m[0].toInt() == 2) {
            emit notification(m[1].toString(), m[2].toList());
        } else if (m.size() == 4 && m[0].toInt() == 1) {
            const Reply cb = pending_.take(m[1].toUInt());
            const QString err = m[2].isNull() ? QString() : m[2].toList().value(1).toString();
            if (!err.isEmpty()) qWarning("nvim: %s", qPrintable(err));
            if (cb) cb(m[3], err);
        }
    }
}
}

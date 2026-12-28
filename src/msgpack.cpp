// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#include "msgpack.h"
#include <QtEndian>
#include <cstring>

namespace luvarek::mp {

static void head(QByteArray &o, quint8 tag, quint64 v, int bytes)
{
    o.append(char(tag));
    for (int i = bytes - 1; i >= 0; --i) o.append(char((v >> (8 * i)) & 0xff));
}

void encode(QByteArray &o, const QVariant &v)
{
    switch (v.metaType().id()) {
    case QMetaType::UnknownType: o.append(char(0xc0)); break;
    case QMetaType::Bool: o.append(char(v.toBool() ? 0xc3 : 0xc2)); break;
    case QMetaType::Int: case QMetaType::LongLong:
    case QMetaType::UInt: case QMetaType::ULongLong:
        head(o, 0xd3, quint64(v.toLongLong()), 8); break;
    case QMetaType::QVariantList: {
        const QVariantList l = v.toList();
        head(o, 0xdd, quint32(l.size()), 4);
        for (const QVariant &e : l) encode(o, e);
        break;
    }
    case QMetaType::QVariantMap: {
        const QVariantMap m = v.toMap();
        head(o, 0xdf, quint32(m.size()), 4);
        for (auto it = m.cbegin(); it != m.cend(); ++it) { encode(o, it.key()); encode(o, it.value()); }
        break;
    }
    default: {
        const QByteArray s = v.metaType().id() == QMetaType::QByteArray ? v.toByteArray()
                                                                        : v.toString().toUtf8();
        head(o, 0xdb, quint32(s.size()), 4);
        o.append(s);
    }
    }
}

namespace {
struct Reader {
    const uchar *d; qsizetype n, p; int depth = 0;
    bool need(quint64 k) const { return k <= quint64(n - p); }
    bool num(int bytes, quint64 &v) {
        if (!need(bytes)) return false;
        v = 0;
        for (int i = 0; i < bytes; ++i) v = (v << 8) | d[p++];
        return true;
    }
    Result str(quint64 len, QVariant &out) {
        if (!need(len)) return Result::Incomplete;
        out = QString::fromUtf8(reinterpret_cast<const char *>(d + p), qsizetype(len));
        p += qsizetype(len);
        return Result::Ok;
    }
    Result seq(quint64 count, bool map, QVariant &out) {
        if (++depth > 64) return Result::Invalid;
        QVariantList l; QVariantMap m;
        for (quint64 i = 0; i < count; ++i) {
            QVariant k, v;
            Result r = value(k);
            if (r != Result::Ok) return r;
            if (!map) { l.append(k); continue; }
            if ((r = value(v)) != Result::Ok) return r;
            m.insert(k.toString(), v);
        }
        --depth;
        out = map ? QVariant(m) : QVariant(l);
        return Result::Ok;
    }
    Result value(QVariant &out) {
        if (!need(1)) return Result::Incomplete;
        const quint8 t = d[p++];
        quint64 v = 0;
        out = QVariant();
        if (t <= 0x7f) { out = qlonglong(t); return Result::Ok; }
        if (t >= 0xe0) { out = qlonglong(qint8(t)); return Result::Ok; }
        if ((t & 0xe0) == 0xa0) return str(t & 0x1f, out);
        if ((t & 0xf0) == 0x90) return seq(t & 0x0f, false, out);
        if ((t & 0xf0) == 0x80) return seq(t & 0x0f, true, out);
        auto len = [&](int bytes) { return num(bytes, v); };
        const auto inc = Result::Incomplete;
        switch (t) {
        case 0xc0: return Result::Ok;
        case 0xc2: out = false; return Result::Ok;
        case 0xc3: out = true; return Result::Ok;
        case 0xc4: case 0xd9: return len(1) ? str(v, out) : inc;
        case 0xc5: case 0xda: return len(2) ? str(v, out) : inc;
        case 0xc6: case 0xdb: return len(4) ? str(v, out) : inc;
        case 0xca: { if (!len(4)) return inc; quint32 u = quint32(v); float f;
                     std::memcpy(&f, &u, 4); out = double(f); return Result::Ok; }
        case 0xcb: { if (!len(8)) return inc; double f;
                     std::memcpy(&f, &v, 8); out = f; return Result::Ok; }
        case 0xcc: case 0xcd: case 0xce: case 0xcf:
            if (!len(1 << (t - 0xcc))) return inc;
            out = qlonglong(v); return Result::Ok;
        case 0xd0: if (!len(1)) return inc; out = qlonglong(qint8(v)); return Result::Ok;
        case 0xd1: if (!len(2)) return inc; out = qlonglong(qint16(v)); return Result::Ok;
        case 0xd2: if (!len(4)) return inc; out = qlonglong(qint32(v)); return Result::Ok;
        case 0xd3: if (!len(8)) return inc; out = qlonglong(v); return Result::Ok;
        case 0xdc: return len(2) ? seq(v, false, out) : inc;
        case 0xdd: return len(4) ? seq(v, false, out) : inc;
        case 0xde: return len(2) ? seq(v, true, out) : inc;
        case 0xdf: return len(4) ? seq(v, true, out) : inc;
        case 0xd4: case 0xd5: case 0xd6: case 0xd7: case 0xd8:   // ext: skipped
            return str(1 + (1 << (t - 0xd4)), out);
        case 0xc7: case 0xc8: case 0xc9:
            return len(1 << (t - 0xc7)) ? str(v + 1, out) : inc;
        default: return Result::Invalid;
        }
    }
};
}

Result decode(const QByteArray &in, qsizetype &pos, QVariant &out)
{
    Reader r{reinterpret_cast<const uchar *>(in.constData()), in.size(), pos};
    const Result res = r.value(out);
    if (res == Result::Ok) pos = r.p;
    return res;
}
}

// SPDX-License-Identifier: GPL-3.0-or-later
#include "msgpack.h"
#include <cstdio>
using namespace luvarek::mp;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d\n", __LINE__); return 1; } } while (0)

int main()
{
    const QVariant v = QVariantList{qlonglong(-5), QString::fromUtf8("añ<"), true, QVariant(),
                                    QVariantMap{{"k", qlonglong(70000)}}};
    QByteArray b;
    encode(b, v);
    qsizetype pos = 0;
    QVariant out;
    CHECK(decode(b, pos, out) == Result::Ok && pos == b.size() && out == v);
    for (int n = 0; n < b.size(); ++n) {          // every truncation waits for more data
        pos = 0;
        CHECK(decode(b.left(n), pos, out) == Result::Incomplete && pos == 0);
    }
    pos = 0;
    CHECK(decode(QByteArray(1, char(0xc1)), pos, out) == Result::Invalid);
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#pragma once
#include <QByteArray>
#include <QVariant>

namespace luvarek::mp {
// Appends v (nil, bool, integer, string, list, map) to out.
void encode(QByteArray &out, const QVariant &v);
enum class Result { Ok, Incomplete, Invalid };
// Decodes one value starting at pos; pos advances only on Ok.
Result decode(const QByteArray &in, qsizetype &pos, QVariant &out);
}

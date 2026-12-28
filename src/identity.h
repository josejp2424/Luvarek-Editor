// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#pragma once

#include <QIcon>
#include <QPalette>
#include <QString>

namespace luvarek {
QIcon applicationIcon();
QIcon actionIcon(const QString &name, const QPalette &palette);
}

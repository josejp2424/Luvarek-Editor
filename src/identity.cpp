// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#include "identity.h"
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <initializer_list>

namespace luvarek {
QIcon applicationIcon()
{
    QIcon icon;
    for (const int size : {16, 22, 24, 32, 48, 64, 96, 128, 256})
        icon.addFile(QStringLiteral(":/icons/%1.png").arg(size), QSize(size, size));
    return icon;
}

// A small set of monochrome, palette-aware fallbacks for sessions without
// a complete icon theme. Prefer the user's installed theme whenever possible.
static void drawAction(QPainter &p, const QString &name)
{
    if (name == "document-new") {
        p.drawRoundedRect(QRectF(5, 3, 14, 18), 2, 2);
        p.drawLine(QPointF(9, 12), QPointF(15, 12));
        p.drawLine(QPointF(12, 9), QPointF(12, 15));
    } else if (name == "document-open") {
        QPainterPath folder;
        folder.moveTo(3, 19); folder.lineTo(3, 6); folder.lineTo(10, 6);
        folder.lineTo(12, 8); folder.lineTo(21, 8); folder.lineTo(21, 10);
        folder.moveTo(3, 19); folder.lineTo(7, 11); folder.lineTo(22, 11);
        folder.lineTo(18, 19); folder.closeSubpath();
        p.drawPath(folder);
    } else if (name == "document-save" || name == "document-save-all") {
        if (name == "document-save-all") {
            p.drawLine(QPointF(1.5, 6), QPointF(1.5, 21));
            p.drawLine(QPointF(1.5, 21), QPointF(17, 21));
            p.translate(2, -1);
        }
        QPainterPath disk;
        disk.moveTo(4, 4); disk.lineTo(16, 4); disk.lineTo(20, 8);
        disk.lineTo(20, 20); disk.lineTo(4, 20); disk.closeSubpath();
        p.drawPath(disk);
        p.drawRect(QRectF(8, 4, 7, 5));
        p.drawRect(QRectF(8, 13, 8, 7));
    } else if (name == "list-add") {
        p.drawLine(QPointF(5,12),QPointF(19,12));
        p.drawLine(QPointF(12,5),QPointF(12,19));
    } else if (name == "edit-find-replace") {
        p.drawEllipse(QRectF(3,3,10,10));
        p.drawLine(QPointF(12,12),QPointF(18,18));
        p.drawLine(QPointF(13,4),QPointF(21,4));
        p.drawLine(QPointF(17,2),QPointF(21,4));
        p.drawLine(QPointF(17,6),QPointF(21,4));
    } else if (name == "edit-find") {
        p.drawEllipse(QRectF(3.5, 3.5, 11, 11));
        p.drawLine(QPointF(13, 13), QPointF(20, 20));
    } else if (name == "open-menu-symbolic") {
        p.setBrush(p.pen().color());
        p.setPen(Qt::NoPen);
        for (int x : {5, 12, 19}) p.drawEllipse(QPointF(x, 12), 1.7, 1.7);
    } else if (name == "edit-undo" || name == "edit-redo") {
        if (name == "edit-redo") { p.translate(24, 0); p.scale(-1, 1); }
        QPainterPath path;
        path.moveTo(4, 10); path.lineTo(12, 10);
        path.cubicTo(22, 10, 22, 20, 12, 20);
        p.drawPath(path);
        QPainterPath head;
        head.moveTo(10, 4); head.lineTo(4, 10); head.lineTo(10, 16);
        p.drawPath(head);
    }
}

QIcon actionIcon(const QString &name, const QPalette &palette)
{
    const QIcon themed = QIcon::fromTheme(name);
    if (!themed.isNull()) return themed;

    QIcon fallback;
    for (const int size : {20, 40, 60}) {
        for (const auto mode : {QIcon::Normal, QIcon::Disabled}) {
            QPixmap pix(size, size);
            pix.fill(Qt::transparent);
            QPainter p(&pix);
            p.setRenderHint(QPainter::Antialiasing);
            p.scale(size / 24.0, size / 24.0);
            p.setPen(QPen(palette.color(mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active,
                                        QPalette::ButtonText), 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            drawAction(p, name);
            p.end();
            fallback.addPixmap(pix, mode);
        }
    }
    return fallback;
}
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#include "identity.h"
#include "inheritedpalette.hpp"
#include <QApplication>
#include <QImage>
#include <QTranslator>
#include <initializer_list>
#include <QDebug>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QPalette snapshot = app.palette();
    QPalette roundTrip;
    if (!luvarek::snapshot::apply(roundTrip, luvarek::snapshot::encode(snapshot)) ||
        roundTrip.color(QPalette::Window)!=snapshot.color(QPalette::Window) ||
        luvarek::snapshot::apply(roundTrip,QStringLiteral("invalid")))
        return 1;
    const QIcon logo = luvarek::applicationIcon();
    for (const int size : {16, 22, 24, 32, 48, 64, 96, 128, 256}) {
        const QImage image(QStringLiteral(":/icons/%1.png").arg(size));
        if (image.size() != QSize(size, size) || !image.hasAlphaChannel() ||
            qAlpha(image.pixel(0, 0)) != 0 || logo.pixmap(size, size).isNull()) {
            qCritical() << "Invalid embedded icon:" << size;
            return 1;
        }
    }
    for (const char *name : {"tab-close-light.png", "tab-close-dark.png"}) {
        if (QImage(QStringLiteral(":/icons/") + QString::fromLatin1(name)).isNull())
            return 1;
    }
    for (const char *lang : {"ar", "ca", "de", "es", "fr", "hu", "it", "ja", "pt", "ru", "zh"}) {
        QTranslator translator;
        const QString catalog = QStringLiteral(":/i18n/luvarek-editor_%1.qm").arg(QString::fromLatin1(lang));
        if (!translator.load(catalog) ||
            translator.translate("luvarek::MainWindow", "Open").isEmpty() ||
            translator.translate("Application", "Files to open").isEmpty() ||
            translator.translate("luvarek::MainWindow", "New document").isEmpty() ||
            translator.translate("luvarek::SearchDialog","Replace all").isEmpty()) {
            qCritical() << "Invalid translation:" << lang;
            return 1;
        }
    }
    QIcon::setThemeName(QStringLiteral("luvarek-test-missing-theme"));
    QIcon::setFallbackThemeName(QStringLiteral("luvarek-test-no-fallback"));
    for (const char *name : {"document-new", "document-open", "document-save",
                            "document-save-all", "edit-undo", "edit-redo", "edit-find", "edit-find-replace", "list-add", "open-menu-symbolic"}) {
        if (luvarek::actionIcon(QString::fromLatin1(name), app.palette()).pixmap(20, 20).isNull()) {
            qCritical() << "Invalid toolbar icon:" << name;
            return 1;
        }
    }
    return 0;
}

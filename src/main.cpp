// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#include "mainwindow.h"
#include "identity.h"
#include "sessionappearance.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setOrganizationName("luvarek");
    app.setApplicationName("luvarek-editor");
    app.setApplicationDisplayName("Luvarek Editor");
    app.setApplicationVersion(LUVAREK_EDITOR_VERSION);
    app.setDesktopFileName("luvarek-editor");
    app.setWindowIcon(luvarek::applicationIcon());

    QTranslator qtTranslator;
    QTranslator editorTranslator;
    const QLocale locale = QLocale::system();
    app.setLayoutDirection(locale.textDirection());
    if (qtTranslator.load(locale, QStringLiteral("qtbase"), QStringLiteral("_"),
                          QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qtTranslator);
    if (editorTranslator.load(locale, QStringLiteral("luvarek-editor"), QStringLiteral("_"),
                              QStringLiteral(":/i18n")))
        app.installTranslator(&editorTranslator);

    QCommandLineParser cli;
    cli.addHelpOption();
    cli.addVersionOption();
    cli.addPositionalArgument("files", QCoreApplication::translate("Application", "Files to open"), "[FILE...]");
    cli.process(app);

    luvarek::inheritDesktopAppearance(app);
    luvarek::MainWindow w;
    if (!w.start(cli.positionalArguments())) {
        QMessageBox::critical(nullptr, "Luvarek Editor", QCoreApplication::translate("Application", "Could not start Neovim (nvim 0.9 or newer)."));
        return 1;
    }
    w.show();
    return app.exec();
}

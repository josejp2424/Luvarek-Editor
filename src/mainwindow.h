// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#pragma once
#include <QMainWindow>
#include <QList>
#include <QVariant>
#include <QHash>
#include <functional>

class QAction;
class QLabel;
class QLineEdit;
class QStackedWidget;
class QToolBar;
class QToolButton;
class QMenu;
class QPushButton;
class QTabBar;
class QScrollBar;

namespace luvarek {
class EditorView;
class NvimClient;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    bool start(const QStringList &files);
protected:
    void closeEvent(QCloseEvent *) override;
    void changeEvent(QEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
private:
    using Done = std::function<void()>;
    void notification(const QString &method, const QVariantList &p);
    bool shortcut(QKeyEvent *e);
    void newDocument();
    void openFiles();
    QWidget *createWelcome();
    void showWelcome(bool visible);
    void updateDocumentActions();
    void updateChrome();
    void findText(bool forward);
    void showSearch(bool replacing);
    void populateLanguages(QMenu *menu);
    void updateScrollbars(const QVariantList &p);
    void goToLine();
    void populateMoreMenu(QMenu *menu);
    void openPath(const QString &path);
    void save(int buf, const Done &then = {});
    void saveAs(int buf, const Done &then = {});
    void saveAllRequested();
    void renameDocument();
    void saveAll(QList<int> bufs, const Done &then = {});
    void closeDoc(int buf);
    void copy(bool cut);
    void contextMenu(const QPoint &pos);
    void pushTheme();
    void about();
    QString docName(int buf) const;

    NvimClient *nvim_ = nullptr;
    EditorView *view_ = nullptr;
    QTabBar *tabs_ = nullptr;
    QLabel *status_ = nullptr;
    QLabel *metadata_ = nullptr;
    QLabel *modeLabel_ = nullptr;
    QToolButton *languageButton_ = nullptr;
    QScrollBar *verticalScroll_ = nullptr;
    QScrollBar *horizontalScroll_ = nullptr;
    int searchFlags_ = 0;
    QStackedWidget *pages_ = nullptr;
    QWidget *welcome_ = nullptr;
    QWidget *editorPane_ = nullptr;
    QToolBar *toolbar_ = nullptr;
    QLineEdit *search_ = nullptr;
    QAction *searchIcon_ = nullptr;
    QToolButton *moreButton_ = nullptr;
    QAction *saveAction_ = nullptr;
    QAction *saveAllAction_ = nullptr;
    QAction *undoAction_ = nullptr;
    QAction *redoAction_ = nullptr;
    QList<QAction *> documentActions_;
    QHash<QString,QAction *> languageActions_;
    bool showingWelcome_ = true;
    bool applyingChrome_ = false;
    bool started_ = false;
    QList<QAction *> toolActions_;
    QHash<int, QString> paths_;
    QList<int> modified_;
    int current_ = 0;
    bool quitting_ = false, syncing_ = false;
};
}

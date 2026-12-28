// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#include "mainwindow.h"
#include "editorview.h"
#include "identity.h"
#include "nvimclient.h"
#include "searchdialog.h"
#include <QApplication>
#include <QAction>
#include <QActionGroup>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QGridLayout>
#include <QPointer>
#include <QDir>
#include <QClipboard>
#include <QCursor>
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QInputDialog>
#include <QKeySequence>
#include <QPushButton>
#include <QStackedWidget>
#include <QFrame>
#include <QHBoxLayout>
#include <QFont>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QSettings>
#include <QScreen>
#include <QSizePolicy>
#include <QStatusBar>
#include <QStringList>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace luvarek {

MainWindow::MainWindow()
{
    nvim_ = new NvimClient(this);
    view_ = new EditorView(nvim_);
    tabs_ = new QTabBar;
    tabs_->setDocumentMode(true);
    tabs_->setTabsClosable(true);
    tabs_->setExpanding(false);
    tabs_->setUsesScrollButtons(true);
    tabs_->setElideMode(Qt::ElideMiddle);
    tabs_->setFocusPolicy(Qt::NoFocus);
    tabs_->setAccessibleName(tr("Open documents"));

    tabs_->setObjectName("editorTabs");
    editorPane_ = new QWidget;
    editorPane_->setObjectName("editorPane");
    auto *lay = new QVBoxLayout(editorPane_);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    auto *tabRow = new QWidget(editorPane_);
    auto *tabLayout = new QHBoxLayout(tabRow);
    tabLayout->setContentsMargins(0,0,6,0);
    tabLayout->setSpacing(4);
    tabLayout->addWidget(tabs_,1);
    auto *newTab = new QToolButton(tabRow);
    newTab->setObjectName("newTabButton");
    newTab->setIcon(actionIcon("list-add", palette()));
    newTab->setToolTip(tr("New document"));
    newTab->setAutoRaise(true);
    connect(newTab,&QToolButton::clicked,this,&MainWindow::newDocument);
    tabLayout->addWidget(newTab);
    lay->addWidget(tabRow);

    auto *editing = new QWidget(editorPane_);
    auto *editorGrid = new QGridLayout(editing);
    editorGrid->setContentsMargins(0,0,0,0);
    editorGrid->setSpacing(0);
    verticalScroll_ = new QScrollBar(Qt::Vertical,editing);
    horizontalScroll_ = new QScrollBar(Qt::Horizontal,editing);
    verticalScroll_->setFocusPolicy(Qt::NoFocus);
    horizontalScroll_->setFocusPolicy(Qt::NoFocus);
    verticalScroll_->setObjectName("editorVerticalScroll");
    horizontalScroll_->setObjectName("editorHorizontalScroll");
    editorGrid->addWidget(view_,0,0);
    editorGrid->addWidget(verticalScroll_,0,1);
    editorGrid->addWidget(horizontalScroll_,1,0);
    editorGrid->setRowStretch(0,1);
    editorGrid->setColumnStretch(0,1);
    horizontalScroll_->hide();
    connect(verticalScroll_,&QScrollBar::valueChanged,this,[this](int value) {
        if(started_ && !showingWelcome_) nvim_->lua("luvarek.scroll_to(...)",{value+1});
    });
    connect(horizontalScroll_,&QScrollBar::valueChanged,this,[this](int value) {
        if(started_ && !showingWelcome_) nvim_->lua("luvarek.scroll_left(...)",{value});
    });
    lay->addWidget(editing, 1);
    pages_ = new QStackedWidget;
    welcome_ = createWelcome();
    pages_->addWidget(welcome_);
    pages_->addWidget(editorPane_);
    setCentralWidget(pages_);

    toolbar_ = addToolBar(tr("Main toolbar"));
    auto *bar = toolbar_;
    bar->setObjectName("mainToolbar");
    bar->setMovable(false);
    bar->setFloatable(false);
    bar->setAllowedAreas(Qt::TopToolBarArea);
    bar->setMinimumHeight(54);
    bar->setIconSize(QSize(20, 20));
    bar->setToolButtonStyle(Qt::ToolButtonIconOnly);

    QAction *aboutAction = bar->addAction(applicationIcon(), tr("About Luvarek Editor"));
    if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(aboutAction)))
        button->setObjectName("brandButton");
    connect(aboutAction, &QAction::triggered, this, &MainWindow::about);
    bar->addSeparator();

    auto add = [&](const char *icon, const QString &text, const QString &key, bool showText, auto fn) {
        QAction *a = bar->addAction(actionIcon(QString::fromLatin1(icon), palette()), text);
        a->setProperty("themeIcon", QString::fromLatin1(icon));
        if (!key.isEmpty()) {
            a->setShortcut(QKeySequence::fromString(key, QKeySequence::PortableText));
            a->setToolTip(text + QStringLiteral(" (%1)").arg(key));
        }
        toolActions_.append(a);
        if (showText) {
            if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(a)))
                button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        }
        connect(a, &QAction::triggered, this, [this, fn] { fn(); if (!showingWelcome_) view_->setFocus(); });
        return a;
    };
    add("document-new", tr("New"), "Ctrl+N", false, [this] { newDocument(); });
    add("document-open", tr("Open"), "Ctrl+O", false, [this] { openFiles(); });
    saveAction_ = add("document-save", tr("Save"), "Ctrl+S", true, [this] { save(current_); });
    if (auto *button = qobject_cast<QToolButton *>(bar->widgetForAction(saveAction_)))
        button->setObjectName("saveButton");
    saveAllAction_ = add("document-save-all", tr("Save all"), "Ctrl+Shift+S", false, [this] { saveAllRequested(); });
    bar->addSeparator();
    undoAction_ = add("edit-undo", tr("Undo"), "Ctrl+Z", false, [this] { nvim_->input("<Cmd>silent! undo<CR>"); });
    redoAction_ = add("edit-redo", tr("Redo"), "Ctrl+Y", false, [this] { nvim_->input("<Cmd>silent! redo<CR>"); });
    auto *replaceAction = add("edit-find-replace",tr("Find and replace"),"Ctrl+H",false,[this]{showSearch(true);});
    documentActions_.append(replaceAction);
    bar->addSeparator();

    search_ = new QLineEdit(bar);
    search_->setObjectName("quickSearch");
    search_->setPlaceholderText(tr("Search…"));
    search_->setAccessibleName(tr("Search…"));
    search_->setToolTip(tr("Search…") + QStringLiteral(" (Ctrl+K)"));
    search_->setClearButtonEnabled(true);
    search_->setMinimumWidth(100);
    search_->setMaximumWidth(240);
    search_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    searchIcon_ = search_->addAction(actionIcon("edit-find", palette()), QLineEdit::LeadingPosition);
    connect(search_, &QLineEdit::returnPressed, this, [this] { findText(true); });
    connect(search_, &QLineEdit::textEdited, this, [this] { searchFlags_=0; });
    bar->addWidget(search_);

    auto *spacer = new QWidget(bar);
    spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    bar->addWidget(spacer);

    moreButton_ = new QToolButton(bar);
    auto *more = moreButton_;
    more->setObjectName("moreButton");
    more->setText(tr("More…"));
    more->setIcon(actionIcon("open-menu-symbolic", palette()));
    more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    more->setPopupMode(QToolButton::InstantPopup);
    auto *menu = new QMenu(more);
    populateMoreMenu(menu);
    more->setMenu(menu);
    bar->addWidget(more);

    status_ = new QLabel;
    metadata_ = new QLabel;
    modeLabel_ = new QLabel;
    modeLabel_->setObjectName("editorMode");
    languageButton_ = new QToolButton;
    languageButton_->setObjectName("editorLanguage");
    languageButton_->setToolButtonStyle(Qt::ToolButtonTextOnly);
    languageButton_->setAutoRaise(true);
    languageButton_->setPopupMode(QToolButton::InstantPopup);
    languageButton_->setToolTip(tr("Language"));
    auto *languages = new QMenu(languageButton_);
    populateLanguages(languages);
    languageButton_->setMenu(languages);
    status_->setTextFormat(Qt::PlainText);
    metadata_->setTextFormat(Qt::PlainText);
    status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    metadata_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    statusBar()->setObjectName("editorStatus");
    statusBar()->setMinimumHeight(26);
    statusBar()->addWidget(status_, 1);
    statusBar()->addPermanentWidget(metadata_);
    statusBar()->addPermanentWidget(modeLabel_);
    statusBar()->addPermanentWidget(languageButton_);
    showWelcome(true);
    updateChrome();

    connect(tabs_, &QTabBar::currentChanged, this, [this](int i) {
        if (!syncing_ && i >= 0 && !showingWelcome_) {
            nvim_->lua("luvarek.switch(...)", {tabs_->tabData(i)});
            view_->setFocus();
        }
    });
    connect(tabs_, &QTabBar::tabCloseRequested, this,
            [this](int i) { closeDoc(tabs_->tabData(i).toInt()); });
    connect(nvim_, &NvimClient::notification, this, &MainWindow::notification);
    connect(nvim_, &NvimClient::exited, this, [this] { quitting_ = true; close(); });
    view_->keyHook = [this](QKeyEvent *e) { return shortcut(e); };
    view_->menuHook = [this](const QPoint &p) { contextMenu(p); };

    setAcceptDrops(true);
    setWindowTitle("Luvarek Editor");
    setWindowIcon(applicationIcon());
    if (!restoreGeometry(QSettings().value("window/geometry").toByteArray())) {
        QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen) screen = QGuiApplication::primaryScreen();
        if (screen) {
            const QRect area = screen->availableGeometry();
            resize(QSize(800, 600).boundedTo(area.size()));
            move(area.center() - rect().center());
        } else {
            resize(800, 600);
        }
    }
}

QWidget *MainWindow::createWelcome()
{
    auto *page = new QWidget;
    page->setObjectName("editorWelcome");
    page->setAttribute(Qt::WA_StyledBackground, true);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(24, 28, 24, 28);
    outer->setSpacing(0);
    outer->addStretch(1);

    auto *panel = new QWidget(page);
    auto *content = new QVBoxLayout(panel);
    content->setContentsMargins(0, 0, 0, 0);
    content->setSpacing(10);
    auto *logo = new QLabel(panel);
    logo->setPixmap(applicationIcon().pixmap(68, 68));
    logo->setAlignment(Qt::AlignCenter);
    content->addWidget(logo, 0, Qt::AlignHCenter);
    content->addSpacing(5);

    auto label = [&](const QString &text, const char *name) {
        auto *l = new QLabel(text, panel);
        l->setObjectName(QString::fromLatin1(name));
        l->setAlignment(Qt::AlignCenter);
        l->setWordWrap(true);
        l->setTextFormat(Qt::PlainText);
        content->addWidget(l);
        return l;
    };
    auto *title = label(QStringLiteral("Luvarek Editor"), "welcomeTitle");
    QFont titleFont = title->font();
    titleFont.setPointSizeF(qMax(14.0, titleFont.pointSizeF() + 8.0));
    titleFont.setWeight(QFont::DemiBold);
    title->setFont(titleFont);
    label(tr("Text and code editor"), "welcomeSubtitle");
    label(QStringLiteral("%1").arg(QCoreApplication::applicationVersion()), "welcomeVersion");
    content->addSpacing(5);
    label(tr("Open a file or create a new document."), "welcomePrompt");
    content->addSpacing(4);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(9);
    auto *newButton = new QPushButton(tr("New document"), panel);
    auto *openButton = new QPushButton(tr("Open file"), panel);
    newButton->setObjectName("welcomePrimary");
    openButton->setObjectName("welcomeSecondary");
    newButton->setMinimumSize(142, 40);
    openButton->setMinimumSize(142, 40);
    connect(newButton, &QPushButton::clicked, this, &MainWindow::newDocument);
    connect(openButton, &QPushButton::clicked, this, &MainWindow::openFiles);
    buttons->addStretch(1);
    buttons->addWidget(newButton);
    buttons->addWidget(openButton);
    buttons->addStretch(1);
    content->addLayout(buttons);

    outer->addWidget(panel);
    outer->addStretch(1);
    return page;
}

void MainWindow::showWelcome(bool visible)
{
    showingWelcome_ = visible;
    pages_->setCurrentWidget(visible ? welcome_ : editorPane_);
    updateDocumentActions();
    if (visible) {
        setWindowTitle(QStringLiteral("Luvarek Editor"));
        if (status_) status_->setText(QStringLiteral("Luvarek Editor"));
        if (metadata_) metadata_->clear();
        if (modeLabel_) modeLabel_->hide();
        if (languageButton_) languageButton_->hide();
        if (search_) search_->clear();
        if (auto *button = welcome_->findChild<QPushButton *>(QStringLiteral("welcomePrimary")))
            button->setFocus(Qt::OtherFocusReason);
    } else {
        if (modeLabel_) modeLabel_->show();
        if (languageButton_) languageButton_->show();
        view_->setFocus();
    }
}

void MainWindow::updateDocumentActions()
{
    const bool editing = !showingWelcome_;
    if (saveAction_) saveAction_->setEnabled(editing && current_ > 0);
    if (saveAllAction_) saveAllAction_->setEnabled(editing && !modified_.isEmpty());
    if (undoAction_) undoAction_->setEnabled(editing);
    if (redoAction_) redoAction_->setEnabled(editing);
    if (search_) search_->setEnabled(editing);
    if (languageButton_) languageButton_->setEnabled(editing);
    for (auto *action : documentActions_) action->setEnabled(editing);
}

static QColor blend(const QColor &a, const QColor &b, qreal amount)
{
    return QColor::fromRgbF(a.redF() * (1 - amount) + b.redF() * amount,
                           a.greenF() * (1 - amount) + b.greenF() * amount,
                           a.blueF() * (1 - amount) + b.blueF() * amount);
}

// Scoped, theme-derived styling for the editor's own chrome. No global
// style override, fixed dark background or replacement of user Qt palettes.
void MainWindow::updateChrome()
{
    if (applyingChrome_) return;
    applyingChrome_ = true;
    const QPalette pal = palette();
    const QColor surface = pal.color(QPalette::Window);
    const QColor fg = pal.color(QPalette::WindowText);
    const QColor accent = pal.color(QPalette::Highlight);
    const QColor subtle = blend(surface, fg, 0.11);
    const QColor stroke = blend(surface, fg, 0.19);
    const QColor button = blend(surface, fg, 0.07);
    const QColor hover = blend(surface, fg, 0.16);
    const QColor muted = blend(fg, surface, 0.36);
    const QColor disabled = pal.color(QPalette::Disabled, QPalette::WindowText);
    const QColor input = blend(surface, pal.color(QPalette::Base), 0.55);
    const QString style = QStringLiteral(R"(
        QToolBar#mainToolbar { background: %1; border: none; border-bottom: 1px solid %3;
            spacing: 5px; padding: 6px 9px; }
        QToolBar#mainToolbar::separator { background: %3; width: 1px; margin: 4px 5px; }
        QToolBar#mainToolbar QToolButton { color: %2; background: %4; border: 1px solid %3;
            border-radius: 7px; padding: 3px 7px; min-width: 20px; min-height: 27px; }
        QToolBar#mainToolbar QToolButton:hover { background: %5; border-color: %6; }
        QToolBar#mainToolbar QToolButton:pressed { background: %7; }
        QToolBar#mainToolbar QToolButton:disabled { color: %8; background: transparent; border-color: transparent; }
        QToolBar#mainToolbar QToolButton#brandButton { background: transparent; border-color: transparent; }
        QToolBar#mainToolbar QToolButton#brandButton:hover { background: %5; }
        QToolBar#mainToolbar QToolButton#saveButton:enabled { border-color: %6; }
        QToolBar#mainToolbar QToolButton#moreButton { padding-right: 17px; }
        QLineEdit#quickSearch { background: %9; color: %2; border: 1px solid %3;
            border-radius: 7px; padding: 5px 7px; min-height: 22px; }
        QLineEdit#quickSearch:focus { border-color: %6; }
        QLineEdit#quickSearch:disabled { background: transparent; color: %8; border-color: transparent; }
        QWidget#editorWelcome { background: %1; }
        QLabel#welcomeTitle { color: %2; }
        QLabel#welcomeSubtitle, QLabel#welcomeVersion, QLabel#welcomePrompt { color: %10; }
        QPushButton#welcomePrimary, QPushButton#welcomeSecondary {
            margin: 0px; padding: 5px 12px; border-radius: 7px; color: %2;
            background: %7; border: 1px solid %3; font-weight: 600; }
        QPushButton#welcomePrimary { border-color: %6; }
        QPushButton#welcomePrimary:hover, QPushButton#welcomeSecondary:hover { background: %5; }
        QPushButton#welcomePrimary:focus, QPushButton#welcomeSecondary:focus { border-color: %6; }
        QTabBar#editorTabs::tab { background: %4; color: %2; padding: 7px 12px;
            border: 1px solid %3; border-bottom: none; border-top-left-radius: 6px;
            border-top-right-radius: 6px; margin-right: 3px; }
        QTabBar#editorTabs::tab:selected { background: %9; border-top: 2px solid %6; }
        QTabBar#editorTabs::tab:hover:!selected { background: %5; }
        QTabBar#editorTabs::tab-bar { left: 5px; }
        QTabBar#editorTabs::close-button { image: url(:/icons/%11); width: 15px; height: 15px;
            border-radius: 4px; }
        QTabBar#editorTabs::close-button:hover { background: %5; }
        QStatusBar#editorStatus { background: %1; border-top: 1px solid %3; padding-left: 6px; }
        QStatusBar#editorStatus::item { border: none; }
        QLabel#editorMode { color: %6; padding: 0 6px; font-weight: 600; }
        QToolButton#editorLanguage { color: %6; border: none; padding: 2px 8px; }
        QToolButton#editorLanguage:hover, QToolButton#newTabButton:hover { background: %5; border-radius: 5px; }
        QToolButton#newTabButton { background: transparent; border: none; padding: 5px; }
        QScrollBar#editorVerticalScroll { width: 12px; background: %9; margin: 0; }
        QScrollBar#editorHorizontalScroll { height: 12px; background: %9; margin: 0; }
        QScrollBar#editorVerticalScroll::handle, QScrollBar#editorHorizontalScroll::handle {
            background: %3; border-radius: 5px; }
        QScrollBar#editorVerticalScroll::handle { min-height: 24px; }
        QScrollBar#editorHorizontalScroll::handle { min-width: 24px; }
        QScrollBar#editorVerticalScroll::handle:hover, QScrollBar#editorHorizontalScroll::handle:hover { background: %5; }
        QScrollBar#editorVerticalScroll::add-line, QScrollBar#editorVerticalScroll::sub-line { height: 0px; }
        QScrollBar#editorHorizontalScroll::add-line, QScrollBar#editorHorizontalScroll::sub-line { width: 0px; }
        QScrollBar#editorVerticalScroll::add-page, QScrollBar#editorVerticalScroll::sub-page,
        QScrollBar#editorHorizontalScroll::add-page, QScrollBar#editorHorizontalScroll::sub-page { background: transparent; }
        QMenu { background: %4; color: %2; border: 1px solid %3; padding: 5px; border-radius: 7px; }
        QMenu::item { padding: 6px 24px 6px 26px; border-radius: 4px; }
        QMenu::item:selected { background: %5; color: %2; }
        QMenu::item:disabled { color: %8; background: transparent; }
        QMenu::separator { height: 1px; background: %3; margin: 4px 6px; }
    )").arg(surface.name()).arg(fg.name()).arg(stroke.name()).arg(button.name())
        .arg(hover.name()).arg(accent.name()).arg(subtle.name()).arg(disabled.name())
        .arg(input.name()).arg(muted.name())
        .arg(surface.lightness() < 128 ? QStringLiteral("tab-close-light.png") : QStringLiteral("tab-close-dark.png"));
    if (styleSheet() != style) setStyleSheet(style);
    applyingChrome_ = false;
}

void MainWindow::newDocument()
{
    showWelcome(false);
    nvim_->lua("luvarek.new()");
}

void MainWindow::findText(bool forward)
{
    if (showingWelcome_ || search_->text().isEmpty()) return;
    nvim_->lua("return luvarek.find(...)", {search_->text(), searchFlags_, forward, false},
        [this](const QVariant &result, const QString &error) {
            if (!error.isEmpty() || result.isNull())
                statusBar()->showMessage(tr("Search failed"), 2500);
            else if (!result.toBool())
                statusBar()->showMessage(tr("No matches found"), 2500);
            else
                view_->setFocus();
        });
}

void MainWindow::showSearch(bool replacing)
{
    if (showingWelcome_) return;
    nvim_->lua("return luvarek.sel_text()",{},[this,replacing](const QVariant &selection,const QString &err) {
        if (!err.isEmpty() || showingWelcome_) return;
        const QString selected=selection.toString();
        const bool haveSelection=!selection.isNull() && !selected.isEmpty();
        const QString initial=haveSelection && !selected.contains(QLatin1Char('\n')) ? selected : search_->text();
        auto *dialog = new SearchDialog(nvim_,replacing,initial,searchFlags_,haveSelection,this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog,&QDialog::finished,this,[this,dialog](int){
            search_->setText(dialog->query());
            searchFlags_=dialog->flags();
            if (!showingWelcome_) view_->setFocus();
        });
        // Do not block QProcess::readyRead with a nested dialog event loop:
        // the dialog itself needs to receive asynchronous Neovim RPC replies.
        dialog->open();
    });
}

void MainWindow::populateLanguages(QMenu *menu)
{
    auto *group=new QActionGroup(menu);
    group->setExclusive(true);
    const QList<QPair<QString,QString>> types{
        {QStringLiteral("auto"),tr("Automatic")},{QStringLiteral(""),tr("Plain text")},
        {"c","C"},{"cpp","C++"},{"cmake","CMake"},{"make","Makefile"},{"sh","Shell"},
        {"python","Python"},{"lua","Lua"},{"rust","Rust"},{"go","Go"},{"java","Java"},
        {"javascript","JavaScript"},{"typescript","TypeScript"},{"html","HTML"},{"css","CSS"},
        {"json","JSON"},{"yaml","YAML"},{"toml","TOML"},{"xml","XML"},{"markdown","Markdown"},
        {"conf","INI/Conf"},{"sql","SQL"},{"diff","Diff"}
    };
    for(const auto &entry:types){
        auto *a=menu->addAction(entry.second);
        a->setCheckable(true);
        group->addAction(a);
        a->setData(entry.first);
        languageActions_.insert(entry.first,a);
        connect(a,&QAction::triggered,this,[this,entry]{
            if(!showingWelcome_) nvim_->lua("luvarek.set_filetype(...)",{entry.first});
        });
    }
    languageActions_.value(QStringLiteral("auto"))->setChecked(true);
}

void MainWindow::updateScrollbars(const QVariantList &p)
{
    if (!verticalScroll_ || !horizontalScroll_) return;
    const int total=qMax(1,p.value(1).toInt());
    const int top=qMax(1,p.value(10).toInt());
    const int page=qMax(1,p.value(11).toInt()-top+1);
    const int width=qMax(1,p.value(14).toInt());
    const int maxWidth=p.value(13).toInt();
    const bool wrap=p.value(15).toBool();
    const QSignalBlocker v(verticalScroll_), h(horizontalScroll_);
    verticalScroll_->setPageStep(page);
    verticalScroll_->setRange(0,qMax(0,total-page));
    verticalScroll_->setValue(qBound(0,top-1,verticalScroll_->maximum()));
    const bool needHorizontal=!wrap && maxWidth>width;
    horizontalScroll_->setVisible(needHorizontal);
    if(needHorizontal){
        horizontalScroll_->setSingleStep(4);
        horizontalScroll_->setPageStep(width);
        horizontalScroll_->setRange(0,qMax(0,maxWidth+1-width));
        horizontalScroll_->setValue(qBound(0,p.value(12).toInt(),horizontalScroll_->maximum()));
    }
}

void MainWindow::goToLine()
{
    if (showingWelcome_) return;
    nvim_->lua("return vim.api.nvim_buf_line_count(0)", {}, [this](const QVariant &count, const QString &err) {
        if (!err.isEmpty()) return;
        bool ok = false;
        const int line = QInputDialog::getInt(this, tr("Go to line"), tr("Line number:"), 1,
                                             1, qMax(1, count.toInt()), 1, &ok);
        if (ok) {
            nvim_->lua("luvarek.goto_line(...)", {line});
            view_->setFocus();
        }
    });
}

void MainWindow::populateMoreMenu(QMenu *menu)
{
    auto document = [&](const QString &name, auto fn) {
        auto *action = menu->addAction(name, this, fn);
        documentActions_.append(action);
        return action;
    };
    document(tr("Save"),[this]{ save(current_); });
    document(tr("Save as"),[this]{ saveAs(current_); });
    document(tr("Save all"),[this]{ saveAllRequested(); });
    document(tr("Rename…"),[this]{ renameDocument(); });
    menu->addSeparator();
    document(tr("Find…"),[this]{ showSearch(false); });
    document(tr("Find and replace"),[this]{ showSearch(true); });
    document(tr("Find next"), [this] { findText(true); });
    document(tr("Find previous"), [this] { findText(false); });
    document(tr("Go to line"), [this] { goToLine(); });
    menu->addSeparator();
    auto *wrap = menu->addAction(tr("Word wrap"));
    documentActions_.append(wrap);
    wrap->setCheckable(true);
    wrap->setChecked(QSettings().value("editor/wrap", false).toBool());
    connect(wrap, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("editor/wrap", on);
        nvim_->lua("luvarek.set_wrap(...)", {on});
    });
    auto *numbers = menu->addAction(tr("Line numbers"));
    documentActions_.append(numbers);
    numbers->setCheckable(true);
    numbers->setChecked(QSettings().value("editor/numbers", true).toBool());
    connect(numbers, &QAction::toggled, this, [this](bool on) {
        QSettings().setValue("editor/numbers", on);
        nvim_->lua("luvarek.set_numbers(...)", {on});
    });
    auto *syntax = menu->addAction(tr("Syntax highlighting"));
    syntax->setCheckable(true);
    syntax->setChecked(QSettings().value("editor/syntax",true).toBool());
    connect(syntax,&QAction::toggled,this,[this](bool on){
        QSettings().setValue("editor/syntax",on);
        if(started_) nvim_->lua("luvarek.set_syntax(...)",{on});
    });
    menu->addSeparator();
    document(tr("Close document"), [this] { closeDoc(current_); });
    auto *quit = menu->addAction(tr("Quit"), this, &MainWindow::close);
    quit->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
    addAction(quit);
}

bool MainWindow::start(const QStringList &files)
{
    if (!nvim_->start(files)) return false;
    started_ = true;
    view_->attach();
    nvim_->request("nvim_subscribe", {"luvarek_state"});
    nvim_->request("nvim_subscribe", {"luvarek_pos"});
    nvim_->request("nvim_command", {"if &mouse ==# '' | set mouse=a | endif"});
    QFile f(":/prelude.lua");
    if (!f.open(QIODevice::ReadOnly)) return false;
    nvim_->lua(QString::fromUtf8(f.readAll()));
    pushTheme();
    nvim_->lua("luvarek.set_wrap(...)", {QSettings().value("editor/wrap", false).toBool()});
    nvim_->lua("luvarek.set_numbers(...)", {QSettings().value("editor/numbers", true).toBool()});
    nvim_->lua("luvarek.set_easy(true)");
    nvim_->lua("luvarek.set_syntax(...)",{QSettings().value("editor/syntax",true).toBool()});
    showWelcome(files.isEmpty());
    return true;
}

QString MainWindow::docName(int buf) const
{
    const QString p = paths_.value(buf);
    return p.isEmpty() ? tr("Untitled") : QFileInfo(p).fileName();
}

void MainWindow::notification(const QString &method, const QVariantList &p)
{
    if (method == "redraw") {
        view_->redraw(p);
    } else if (method == "luvarek_state") {
        current_ = p.value(0).toInt();
        syncing_ = true;
        while (tabs_->count()) tabs_->removeTab(0);
        paths_.clear();
        modified_.clear();
        for (const QVariant &v : p.value(1).toList()) {
            const QVariantList d = v.toList();
            const int buf = d.value(0).toInt();
            paths_.insert(buf, d.value(1).toString());
            const bool mod = d.value(2).toInt();
            if (mod) modified_ << buf;
            const int i = tabs_->addTab((mod ? "• " : "") + docName(buf).replace('&', "&&"));
            tabs_->setTabData(i, buf);
            tabs_->setTabToolTip(i, d.value(1).toString());
            if (buf == current_) tabs_->setCurrentIndex(i);
        }
        syncing_ = false;
        if (showingWelcome_ && !p.value(2).toBool())
            showWelcome(false);
        updateDocumentActions();
        if (showingWelcome_) {
            setWindowTitle(QStringLiteral("Luvarek Editor"));
            return;
        }
        const QString dir = paths_.value(current_).isEmpty() ? QString() :
            QStringLiteral(" — ") + QFileInfo(paths_.value(current_)).absolutePath();
        setWindowTitle(docName(current_) + (modified_.contains(current_) ? " •" : "") + dir + " — Luvarek Editor");
        status_->setText(docName(current_));
        status_->setToolTip(paths_.value(current_));
    } else if (method == "luvarek_pos") {
        if (showingWelcome_) return;
        QString position = tr("Line %1 / %2   Col %3")
            .arg(p.value(0).toInt()).arg(p.value(1).toInt()).arg(p.value(2).toInt() + 1);
        if (p.value(3).toInt() > 0)
            position += QStringLiteral("   ·   ") + tr("Selected: %1").arg(p.value(3).toInt());
        const QString type = p.value(8).toString();
        const QString ff = p.value(6).toString();
        const QString ending = ff=="dos" ? "CRLF" : ff=="mac" ? "CR" : "LF";
        metadata_->setText(QStringList{position,p.value(7).toString().toUpper(),ending}.join(QStringLiteral("  ·  ")));
        const QString mode = p.value(16).toString();
        modeLabel_->setText(mode.startsWith('i') ? QStringLiteral("INS") :
            mode.startsWith('R') ? QStringLiteral("REP") :
            mode.startsWith('v') || mode.startsWith('s') || mode == "V" || mode == "S" ? QStringLiteral("SEL") : QStringLiteral("NOR"));
        QAction *language=languageActions_.value(type,nullptr);
        languageButton_->setText(language?language->text():(type.isEmpty()?tr("Plain text"):type));
        if (language) language->setChecked(true);
        updateScrollbars(p);
    }
}

// Only these keys belong to the window; everything else goes to Neovim.
bool MainWindow::shortcut(QKeyEvent *e)
{
    if (e->key() == Qt::Key_F3) {
        findText(!(e->modifiers() & Qt::ShiftModifier));
        return true;
    }
    if (!(e->modifiers() & Qt::ControlModifier) || (e->modifiers() & Qt::AltModifier)) return false;
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    switch (e->key()) {
    case Qt::Key_N: newDocument(); return true;
    case Qt::Key_O: openFiles(); return true;
    case Qt::Key_S: if (shift) saveAllRequested(); else if(current_>0) save(current_); return true;
    case Qt::Key_W: closeDoc(current_); return true;
    case Qt::Key_F: showSearch(false); return true;
    case Qt::Key_H: case Qt::Key_R: showSearch(true); return true;
    case Qt::Key_K: search_->setFocus(); search_->selectAll(); return true;
    case Qt::Key_G: case Qt::Key_L: goToLine(); return true;
    case Qt::Key_Q: close(); return true;
    case Qt::Key_Z: nvim_->input("<Cmd>silent! undo<CR>"); return true;
    case Qt::Key_Y: nvim_->input("<Cmd>silent! redo<CR>"); return true;
    case Qt::Key_A: nvim_->lua("luvarek.select_all()"); return true;
    case Qt::Key_C: copy(false); return true;
    case Qt::Key_X: copy(true); return true;
    case Qt::Key_V: view_->paste(); return true;
    case Qt::Key_Tab: case Qt::Key_Backtab:
        if (tabs_->count())
            tabs_->setCurrentIndex((tabs_->currentIndex() + (shift ? tabs_->count() - 1 : 1)) % tabs_->count());
        return true;
    default: return false;
    }
}

void MainWindow::copy(bool cut)
{
    nvim_->lua("return luvarek.copy(...)", {cut}, [this, cut](const QVariant &r, const QString &) {
        if (r.isNull()) nvim_->input(cut ? "<C-x>" : "<C-c>");   // nothing selected: Vim meaning
        else QGuiApplication::clipboard()->setText(r.toString());
    });
}

void MainWindow::openPath(const QString &path)
{
    showWelcome(false);
    nvim_->lua("luvarek.edit(...)", {QFileInfo(path).absoluteFilePath()});
}

void MainWindow::openFiles()
{
    const QString dir = QFileInfo(paths_.value(current_)).absolutePath();
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Open"),
        paths_.value(current_).isEmpty() ? QString() : dir);
    for (const QString &f : files) openPath(f);
}

void MainWindow::save(int buf, const Done &then)
{
    nvim_->lua("return luvarek.save_buf(...)",{buf},
        [this,buf,then](const QVariant &r,const QString &err){
            const QString result=r.toString();
            if (err.isEmpty() && result=="ok") {
                if(then) then();
                return;
            }
            if(err.isEmpty() && result=="noname"){saveAs(buf,then);return;}
            QMessageBox::warning(this,tr("Save"),err.isEmpty()?result:err);
        });
}

void MainWindow::saveAs(int buf, const Done &then)
{
    const QString old=paths_.value(buf);
    const QString path=QFileDialog::getSaveFileName(this,tr("Save as"),old);
    if(path.isEmpty()) return;
    nvim_->lua("return luvarek.save_as(...)",{buf,QFileInfo(path).absoluteFilePath()},
        [this,path,then](const QVariant &r,const QString &err){
            if(!err.isEmpty() || r.toString()!="ok"){
                QMessageBox::warning(this,tr("Save"),tr("Could not write %1").arg(path) +
                    QStringLiteral("\n") + (err.isEmpty()?r.toString():err));
                return;
            }
            if(then) then();
        });
}

void MainWindow::saveAllRequested()
{
    nvim_->lua("return luvarek.modified_buffers()",{},[this](const QVariant &value,const QString &err){
        if(!err.isEmpty()){ QMessageBox::warning(this,tr("Save all"),err); return; }
        QList<int> bufs;
        for(const auto &v:value.toList()) bufs.append(v.toInt());
        const int count=bufs.size();
        saveAll(bufs,[this,count]{ statusBar()->showMessage(tr("Documents saved: %1").arg(count),2500); });
    });
}

void MainWindow::renameDocument()
{
    const QString old=paths_.value(current_);
    if(old.isEmpty()) return;
    bool accepted=false;
    const QString name=QInputDialog::getText(this,tr("Rename…"),tr("New file name:"),
        QLineEdit::Normal,QFileInfo(old).fileName(),&accepted);
    if(!accepted || name.isEmpty() || name==QFileInfo(old).fileName()) return;
    if(name=="." || name==".." || name.contains('/') || name.contains(QLatin1Char('\0'))){
        QMessageBox::warning(this,tr("Rename…"),tr("Enter a file name without a directory."));
        return;
    }
    const QString target=QFileInfo(old).absoluteDir().filePath(name);
    if(QFileInfo::exists(target) || QFileInfo(target).isSymLink()){
        QMessageBox::warning(this,tr("Rename…"),tr("Destination already exists"));
        return;
    }
    if(modified_.contains(current_) && QMessageBox::question(this,tr("Rename…"),
        tr("Rename and save all changes to this document?"))!=QMessageBox::Yes) return;
    nvim_->lua("return luvarek.rename(...)",{target},[this](const QVariant &r,const QString &err){
        if(!err.isEmpty() || r.toString()!="ok") QMessageBox::warning(this,tr("Rename…"),err.isEmpty()?r.toString():err);
    });
}

// One document after the other; stops at the first cancel or error.
void MainWindow::saveAll(QList<int> bufs, const Done &then)
{
    if (bufs.isEmpty()) { if (then) then(); return; }
    const int buf = bufs.takeFirst();
    save(buf, [this, bufs, then] { saveAll(bufs, then); });
}

void MainWindow::closeDoc(int buf)
{
    nvim_->lua("return luvarek.is_modified(...)", {buf}, [this, buf](const QVariant &m, const QString &) {
        const Done drop = [this, buf] {
            const bool last = paths_.size() <= 1;
            nvim_->lua("luvarek.close(...)", {buf}, [this, last](const QVariant &, const QString &err) {
                if (last && err.isEmpty()) showWelcome(true);
            });
        };
        if (!m.toBool()) { drop(); return; }
        const auto r = QMessageBox::warning(this, tr("Unsaved changes"),
            tr("Save the changes to %1?").arg(docName(buf)),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
        if (r == QMessageBox::Discard) drop();
        else if (r == QMessageBox::Save) save(buf, drop);
    });
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (quitting_) {
        QSettings().setValue("window/geometry", saveGeometry());
        e->accept();
        return;
    }
    e->ignore();   // ask Neovim first: the tab list may be a moment behind
    nvim_->lua("return luvarek.modified_buffers()", {}, [this](const QVariant &v, const QString &err) {
        if (!err.isEmpty()) return;
        QList<int> bufs;
        for (const auto &entry : v.toList()) bufs << entry.toInt();
        const Done quit = [this] { quitting_ = true; close(); };
        if (bufs.isEmpty()) { quit(); return; }
        const auto r = QMessageBox::warning(this, tr("Unsaved changes"),
            tr("Documents with unsaved changes: %1.").arg(bufs.size()),
            QMessageBox::SaveAll | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::SaveAll);
        if (r == QMessageBox::Discard) quit();
        else if (r == QMessageBox::SaveAll) saveAll(bufs, quit);
    });
}

void MainWindow::about()
{
    QMessageBox dialog(this);
    dialog.setWindowTitle(tr("About Luvarek Editor"));
    dialog.setIconPixmap(applicationIcon().pixmap(64, 64));
    dialog.setTextFormat(Qt::PlainText);
    dialog.setText(QStringLiteral("Luvarek Editor %1").arg(QCoreApplication::applicationVersion()));
    dialog.setInformativeText(tr("A lightweight Qt6 text editor powered by Neovim.") +
        QStringLiteral("\n\nEssora Project\nFreedom to Create. Freedom to Explore.\nGPL-3.0-or-later"));
    dialog.setStandardButtons(QMessageBox::Ok);
    dialog.exec();
    if (!showingWelcome_) view_->setFocus();
}

void MainWindow::contextMenu(const QPoint &pos)
{
    nvim_->lua("return luvarek.ctx()",{},[this,pos](const QVariant &v,const QString &err){
        if (!err.isEmpty() || showingWelcome_) return;
        const auto ctx=v.toList();
        if(ctx.size()<5) return;
        const bool selected=ctx[2].toBool(), editable=ctx[3].toBool(), named=ctx[4].toBool();
        QMenu menu(this);
        auto add=[&](const QString &name,bool enabled,auto fn){
            auto *action=menu.addAction(name,this,fn);action->setEnabled(enabled);
        };
        add(tr("Undo"),ctx[0].toBool()&&editable,[this]{nvim_->input("<Cmd>silent! undo<CR>");});
        add(tr("Redo"),ctx[1].toBool()&&editable,[this]{nvim_->input("<Cmd>silent! redo<CR>");});
        menu.addSeparator();
        add(tr("Cut"),selected&&editable,[this]{copy(true);});
        add(tr("Copy"),selected,[this]{copy(false);});
        add(tr("Paste"),editable,[this]{view_->paste();});
        add(tr("Delete"),editable,[this]{nvim_->input("<Del>");});
        add(tr("Select all"),true,[this]{nvim_->lua("luvarek.select_all()");});
        add(tr("Copy all"),true,[this]{nvim_->lua("return luvarek.all_text()",{},[](const QVariant&r,const QString&error){
            if(error.isEmpty())QGuiApplication::clipboard()->setText(r.toString());
        });});
        menu.addSeparator();
        add(tr("Find…"),true,[this]{showSearch(false);});
        add(tr("Find and replace"),editable,[this]{showSearch(true);});
        add(tr("Rename…"),named,[this]{renameDocument();});
        menu.exec(pos);
        if(!showingWelcome_)view_->setFocus();
    });
}

// Text colours follow the Qt palette (in a Luvarek session: the global theme).
void MainWindow::pushTheme()
{
    const QPalette pal = palette();
    auto rgb = [&](QPalette::ColorRole r) { return int(pal.color(r).rgb() & 0xffffff); };
    nvim_->lua("luvarek.set_theme(...)",
               {rgb(QPalette::Base), rgb(QPalette::Text), rgb(QPalette::Highlight),
                rgb(QPalette::HighlightedText), pal.color(QPalette::Base).lightness() < 128});
}

void MainWindow::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
    if ((e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationPaletteChange) && toolbar_) {
        if (!applyingChrome_) {
            for (QAction *action : toolActions_)
                action->setIcon(actionIcon(action->property("themeIcon").toString(), palette()));
            if (searchIcon_) searchIcon_->setIcon(actionIcon("edit-find", palette()));
            if (moreButton_) moreButton_->setIcon(actionIcon("open-menu-symbolic", palette()));
            updateChrome();
        }
    }
    if ((e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationPaletteChange) &&
        started_ && view_ && !quitting_ && !applyingChrome_)
        nvim_->lua("if _G.luvarek then local a={...} luvarek.set_theme(unpack(a)) end",
                   {int(palette().color(QPalette::Base).rgb() & 0xffffff),
                    int(palette().color(QPalette::Text).rgb() & 0xffffff),
                    int(palette().color(QPalette::Highlight).rgb() & 0xffffff),
                    int(palette().color(QPalette::HighlightedText).rgb() & 0xffffff),
                    palette().color(QPalette::Base).lightness() < 128});
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *e)
{
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile()) openPath(u.toLocalFile());
    e->acceptProposedAction();
}
}

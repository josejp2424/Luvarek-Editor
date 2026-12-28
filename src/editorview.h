// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#pragma once
#include <QColor>
#include <QFont>
#include <QHash>
#include <QTimer>
#include <QVector>
#include <QWidget>
#include <functional>

namespace luvarek {
class NvimClient;

// Neovim's text grid: drawing, keyboard, input methods and mouse.
class EditorView : public QWidget {
    Q_OBJECT
public:
    explicit EditorView(NvimClient *nvim, QWidget *parent = nullptr);
    void attach();
    void redraw(const QVariantList &events);
    void paste();
    // Returns true when the window consumed the key (application shortcuts).
    std::function<bool(QKeyEvent *)> keyHook;
    std::function<void(const QPoint &)> menuHook;
    QSize sizeHint() const override { return {cw_ * 90, ch_ * 28}; }
    QString rowText(int row) const;
protected:
    bool event(QEvent *e) override;
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void inputMethodEvent(QInputMethodEvent *) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery) const override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override { mousePressEvent(e); }
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    void focusInEvent(QFocusEvent *) override { update(); }
    void focusOutEvent(QFocusEvent *) override { endPress(); update(); }
    void hideEvent(QHideEvent *) override { endPress(); }
    bool focusNextPrevChild(bool) override { return false; }
private:
    struct Cell { QString text = QStringLiteral(" "); int hl = 0; };
    struct Hl {
        int fg = -1, bg = -1, sp = -1;
        bool reverse = false, bold = false, italic = false, underline = false,
             undercurl = false, strike = false;
    };
    struct Mode { int shape = 0, pct = 100, attr = 0; };
    void colors(int id, QColor &fg, QColor &bg, QColor &sp) const;
    int cellWidth(int row, int col) const;
    void sendText(const QString &s);
    void mouse(const QString &button, const QString &action, Qt::KeyboardModifiers m, int row, int col);
    void cellAt(const QPointF &p, int &row, int &col) const;
    // drag auto-scroll
    bool overflow(int &dx, int &dy, int &sx, int &sy) const;
    void updateAutoScroll();
    void horizontalStep(int cost);
    void tick();
    void stopAutoScroll();
    void endPress();

    NvimClient *nvim_;
    QFont font_;
    int cw_ = 8, ch_ = 16, ascent_ = 12;
    int cols_ = 0, rows_ = 0, curRow_ = 0, curCol_ = 0;
    QVector<Cell> cells_;
    QHash<int, Hl> hl_;
    QColor defFg_{0xd4, 0xd4, 0xd4}, defBg_{0x1e, 0x1e, 0x1e}, defSp_{0xd4, 0xd4, 0xd4};
    QVector<Mode> modes_;
    int mode_ = 0;
    bool attached_ = false;
    QString preedit_;
    Qt::MouseButton button_ = Qt::NoButton;
    QPointF pressPos_, dragPos_;
    int lastRow_ = -1, lastCol_ = -1, wheel_ = 0, hWait_ = 0;
    bool dragStarted_ = false, dragSent_ = false, hPending_ = false, hDrag_ = false;
    QTimer timer_;
};
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#include "editorview.h"
#include "nvimclient.h"
#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QInputMethod>
#include <QKeyEvent>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace luvarek {

// Same pacing as essora-editor 0.0.22.
static constexpr int kTickCost = 100, kDelay = 200, kMotionCost = 100;

EditorView::EditorView(NvimClient *nvim, QWidget *parent) : QWidget(parent), nvim_(nvim)
{
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setCursor(Qt::IBeamCursor);
    font_ = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const QString env = qEnvironmentVariable("LUVAREK_EDITOR_FONT");
    if (!env.isEmpty()) font_.setFamily(env);
    if (font_.pointSizeF() < 6) font_.setPointSize(11);
    font_.setKerning(false);
    font_.setStyleStrategy(QFont::PreferNoShaping);
    const QFontMetricsF fm(font_);
    const qreal adv = fm.horizontalAdvance(QLatin1Char('M'));
    cw_ = qMax(1, qRound(adv));
    ch_ = qMax(1, qCeil(fm.height()));
    ascent_ = qRound(fm.ascent());
    font_.setLetterSpacing(QFont::AbsoluteSpacing, cw_ - adv);  // runs stay on the grid
    setMinimumSize(cw_ * 20, ch_ * 5);
    timer_.setInterval(25);
    connect(&timer_, &QTimer::timeout, this, &EditorView::tick);
}

void EditorView::attach()
{
    const int c = qMax(width() / cw_, 20), r = qMax(height() / ch_, 5);
    nvim_->request("nvim_ui_attach", {c, r, QVariantMap{{"rgb", true}, {"ext_linegrid", true}}});
    attached_ = true;
}

void EditorView::resizeEvent(QResizeEvent *)
{
    if (attached_)
        nvim_->request("nvim_ui_try_resize", {qMax(width() / cw_, 1), qMax(height() / ch_, 1)});
}

void EditorView::redraw(const QVariantList &events)
{
    bool flush = false;
    for (const QVariant &ev : events) {
        const QVariantList e = ev.toList();
        const QString name = e.value(0).toString();
        if (name == "flush") { flush = true; continue; }
        for (int j = 1; j < e.size(); ++j) {
            const QVariantList a = e[j].toList();
            auto n = [&](int i) { return a.value(i).toInt(); };
            if (name == "grid_resize") {
                cols_ = n(1); rows_ = n(2);
                cells_ = QVector<Cell>(cols_ * rows_);
            } else if (name == "grid_clear") {
                cells_.fill(Cell());
            } else if (name == "grid_line") {
                const int row = n(1);
                int col = n(2), hl = 0;
                if (row < 0 || row >= rows_) continue;
                for (const QVariant &cv : a.value(3).toList()) {
                    const QVariantList c = cv.toList();
                    if (c.size() > 1) hl = c[1].toInt();
                    const int rep = c.size() > 2 ? c[2].toInt() : 1;
                    for (int k = 0; k < rep && col < cols_; ++k, ++col)
                        cells_[row * cols_ + col] = {c.value(0).toString(), hl};
                }
            } else if (name == "grid_scroll") {
                const int top = n(1), bot = n(2), left = n(3), right = n(4), d = n(5);
                if (top < 0 || bot > rows_ || left < 0 || right > cols_) continue;
                auto move = [&](int r) {
                    for (int c = left; c < right; ++c) cells_[r * cols_ + c] = cells_[(r + d) * cols_ + c];
                };
                if (d > 0) for (int r = top; r < bot - d; ++r) move(r);
                else for (int r = bot - 1; r >= top - d; --r) move(r);
            } else if (name == "grid_cursor_goto") {
                curRow_ = n(1); curCol_ = n(2);
            } else if (name == "hl_attr_define") {
                const QVariantMap m = a.value(1).toMap();
                Hl h;
                h.fg = m.value("foreground", -1).toInt();
                h.bg = m.value("background", -1).toInt();
                h.sp = m.value("special", -1).toInt();
                h.reverse = m.value("reverse").toBool();
                h.bold = m.value("bold").toBool();
                h.italic = m.value("italic").toBool();
                h.strike = m.value("strikethrough").toBool();
                h.underline = m.value("underline").toBool() || m.value("underdouble").toBool()
                    || m.value("underdotted").toBool() || m.value("underdashed").toBool();
                h.undercurl = m.value("undercurl").toBool();
                hl_.insert(n(0), h);
            } else if (name == "default_colors_set") {
                if (n(0) >= 0) defFg_ = QColor::fromRgb(QRgb(n(0)));
                if (n(1) >= 0) defBg_ = QColor::fromRgb(QRgb(n(1)));
                defSp_ = n(2) >= 0 ? QColor::fromRgb(QRgb(n(2))) : defFg_;
            } else if (name == "mode_info_set") {
                modes_.clear();
                for (const QVariant &mv : a.value(1).toList()) {
                    const QVariantMap m = mv.toMap();
                    const QString s = m.value("cursor_shape").toString();
                    modes_.append({s == "horizontal" ? 1 : s == "vertical" ? 2 : 0,
                                   m.value("cell_percentage", 100).toInt(), m.value("attr_id").toInt()});
                }
            } else if (name == "mode_change") {
                mode_ = n(1);
            }
        }
    }
    if (flush) {
        update();
        if (hasFocus()) QGuiApplication::inputMethod()->update(Qt::ImCursorRectangle);
    }
}

void EditorView::colors(int id, QColor &fg, QColor &bg, QColor &sp) const
{
    const Hl h = hl_.value(id);
    fg = h.fg >= 0 ? QColor::fromRgb(QRgb(h.fg)) : defFg_;
    bg = h.bg >= 0 ? QColor::fromRgb(QRgb(h.bg)) : defBg_;
    if (h.reverse) std::swap(fg, bg);
    sp = h.sp >= 0 ? QColor::fromRgb(QRgb(h.sp)) : fg;
}

int EditorView::cellWidth(int row, int col) const
{
    return (col + 1 < cols_ && cells_[row * cols_ + col + 1].text.isEmpty()) ? 2 : 1;
}

QString EditorView::rowText(int row) const
{
    QString s;
    for (int c = 0; c < cols_ && row >= 0 && row < rows_; ++c) s += cells_[row * cols_ + c].text;
    return s;
}

void EditorView::paintEvent(QPaintEvent *ev)
{
    QPainter p(this);
    p.fillRect(ev->rect(), defBg_);
    if (cells_.isEmpty()) return;
    const int r0 = qMax(ev->rect().top() / ch_, 0), r1 = qMin(ev->rect().bottom() / ch_ + 1, rows_);
    // Plain ASCII cells with the same highlight are drawn as one run.
    auto ascii = [](const QString &t) { return t.size() == 1 && t[0].unicode() >= 32 && t[0].unicode() < 127; };
    for (int r = r0; r < r1; ++r) {
        for (int c = 0; c < cols_;) {
            const Cell &first = cells_[r * cols_ + c];
            if (first.text.isEmpty()) { ++c; continue; }
            QString run = first.text;
            int w = cellWidth(r, c);
            if (w == 1 && ascii(first.text))
                while (c + w < cols_ && cells_[r * cols_ + c + w].hl == first.hl
                       && ascii(cells_[r * cols_ + c + w].text) && cellWidth(r, c + w) == 1) {
                    run += cells_[r * cols_ + c + w].text;
                    ++w;
                }
            QColor fg, bg, sp;
            colors(first.hl, fg, bg, sp);
            const Hl h = hl_.value(first.hl);
            const QRect box(c * cw_, r * ch_, w * cw_, ch_);
            if (bg != defBg_) p.fillRect(box, bg);
            QFont f = font_;
            f.setBold(h.bold);
            f.setItalic(h.italic);
            p.setFont(f);
            p.setPen(fg);
            p.drawText(box.left(), box.top() + ascent_, run);
            if (h.underline) p.fillRect(box.left(), box.bottom() - 1, box.width(), 1, sp);
            if (h.strike) p.fillRect(box.left(), box.center().y(), box.width(), 1, fg);
            if (h.undercurl) {
                QPainterPath path(QPointF(box.left(), box.bottom() - 1));
                for (int i = 0; i < box.width(); i += 2)
                    path.lineTo(box.left() + i + 2, box.bottom() - ((i / 2) % 2 ? 1 : 3));
                p.strokePath(path, QPen(sp, 1));
            }
            c += w;
        }
    }
    if (curRow_ < 0 || curRow_ >= rows_ || curCol_ < 0 || curCol_ >= cols_) return;
    const Mode m = modes_.value(mode_);
    const Cell &cell = cells_[curRow_ * cols_ + curCol_];
    QColor fg, bg, sp, cfg, cbg;
    colors(cell.hl, fg, bg, sp);
    if (m.attr) colors(m.attr, cfg, cbg, sp);
    else { cfg = bg; cbg = fg; }
    const QRect box(curCol_ * cw_, curRow_ * ch_, cellWidth(curRow_, curCol_) * cw_, ch_);
    p.setFont(font_);
    if (!preedit_.isEmpty()) {               // input method composition
        const QRect pre(box.left(), box.top(), QFontMetrics(font_).horizontalAdvance(preedit_), ch_);
        p.fillRect(pre, defBg_);
        p.setPen(defFg_);
        p.drawText(pre.left(), pre.top() + ascent_, preedit_);
        p.fillRect(pre.left(), pre.bottom() - 1, pre.width(), 1, defFg_);
    } else if (!hasFocus()) {
        p.setPen(cbg);
        p.drawRect(box.adjusted(0, 0, -1, -1));
    } else if (m.shape == 1) {
        const int hgt = qMax(1, ch_ * m.pct / 100);
        p.fillRect(box.left(), box.top() + ch_ - hgt, box.width(), hgt, cbg);
    } else if (m.shape == 2) {
        p.fillRect(box.left(), box.top(), qMax(1, cw_ * m.pct / 100), ch_, cbg);
    } else {
        p.fillRect(box, cbg);
        p.setPen(cfg);
        p.drawText(box.left(), box.top() + ascent_, cell.text);
    }
}

// ---------------------------------------------------------------- keyboard

bool EditorView::event(QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride) { e->accept(); return true; }
    return QWidget::event(e);
}

void EditorView::sendText(const QString &s)
{
    QString out = s;
    out.replace('<', "<lt>");
    nvim_->input(out);
}

void EditorView::paste()
{
    const QString t = QGuiApplication::clipboard()->text();
    if (!t.isEmpty()) nvim_->request("nvim_paste", {t, true, -1});
}

static QString specialKey(int k)
{
    switch (k) {
    case Qt::Key_Return: case Qt::Key_Enter: return "CR";
    case Qt::Key_Backspace: return "BS";
    case Qt::Key_Tab: case Qt::Key_Backtab: return "Tab";
    case Qt::Key_Escape: return "Esc";
    case Qt::Key_Up: return "Up";
    case Qt::Key_Down: return "Down";
    case Qt::Key_Left: return "Left";
    case Qt::Key_Right: return "Right";
    case Qt::Key_Home: return "Home";
    case Qt::Key_End: return "End";
    case Qt::Key_PageUp: return "PageUp";
    case Qt::Key_PageDown: return "PageDown";
    case Qt::Key_Insert: return "Insert";
    case Qt::Key_Delete: return "Del";
    default:
        if (k >= Qt::Key_F1 && k <= Qt::Key_F12) return QStringLiteral("F%1").arg(k - Qt::Key_F1 + 1);
        return {};
    }
}

void EditorView::keyPressEvent(QKeyEvent *e)
{
    if (keyHook && keyHook(e)) return;
    const bool ctrl = e->modifiers() & Qt::ControlModifier;
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    const bool alt = e->modifiers() & Qt::AltModifier;
    const int k = e->key();
    if (shift && !ctrl && !alt && k == Qt::Key_Insert) { paste(); return; }

    const QString mods = QString(ctrl ? "C-" : "") + (alt ? "A-" : "");
    const QString special = specialKey(k);
    if (!special.isEmpty()) {
        const bool s = shift || k == Qt::Key_Backtab;
        nvim_->input("<" + QString(s ? "S-" : "") + mods + special + ">");
        return;
    }
    if (ctrl || alt) {
        if (k < 0x20 || k > 0x7e) return;
        QString ch = QChar(k).toLower();
        if (k == ' ') ch = "Space";
        else if (k == '<') ch = "lt";
        else if (k == '\\') ch = "Bslash";
        else if (k == '|') ch = "Bar";
        nvim_->input("<" + mods + ch + ">");
        return;
    }
    if (!e->text().isEmpty() && e->text()[0].isPrint()) sendText(e->text());
    else QWidget::keyPressEvent(e);
}

void EditorView::inputMethodEvent(QInputMethodEvent *e)
{
    preedit_ = e->preeditString();
    if (!e->commitString().isEmpty()) sendText(e->commitString());
    update();
    e->accept();
}

QVariant EditorView::inputMethodQuery(Qt::InputMethodQuery q) const
{
    if (q == Qt::ImEnabled) return true;
    if (q == Qt::ImCursorRectangle) return QRect(curCol_ * cw_, curRow_ * ch_, cw_, ch_);
    return QWidget::inputMethodQuery(q);
}

// ------------------------------------------------------------------- mouse

static QString buttonName(Qt::MouseButton b)
{
    return b == Qt::LeftButton ? "left" : b == Qt::MiddleButton ? "middle" : "right";
}

void EditorView::mouse(const QString &button, const QString &action, Qt::KeyboardModifiers m,
                       int row, int col)
{
    const QString mods = QString(m & Qt::ControlModifier ? "C" : "")
        + (m & Qt::ShiftModifier ? "S" : "") + (m & Qt::AltModifier ? "A" : "");
    nvim_->request("nvim_input_mouse", {button, action, mods, 0, row, col});
}

void EditorView::cellAt(const QPointF &p, int &row, int &col) const
{
    col = qBound(0, int(p.x()) / cw_, qMax(cols_ - 1, 0));
    row = qBound(0, int(p.y()) / ch_, qMax(rows_ - 1, 0));
}

void EditorView::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    if (e->button() == Qt::RightButton && menuHook) { menuHook(e->globalPosition().toPoint()); return; }
    if (e->button() != Qt::LeftButton && e->button() != Qt::MiddleButton) return;
    stopAutoScroll();
    button_ = e->button();
    pressPos_ = dragPos_ = e->position();
    cellAt(e->position(), lastRow_, lastCol_);
    dragStarted_ = dragSent_ = false;
    mouse(buttonName(button_), "press", e->modifiers(), lastRow_, lastCol_);
}

void EditorView::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != button_) return;
    int row, col;
    if (hDrag_) {   // release where the selection is, not where the pointer is
        row = qBound(0, curRow_, qMax(rows_ - 1, 0));
        col = qBound(0, curCol_, qMax(cols_ - 1, 0));
    } else {
        cellAt(e->position(), row, col);
    }
    mouse(buttonName(button_), "release", e->modifiers(), row, col);
    endPress();
}

bool EditorView::overflow(int &dx, int &dy, int &sx, int &sy) const
{
    dx = dy = sx = sy = 0;
    const int right = qMin(width(), cols_ * cw_), bottom = qMin(height(), rows_ * ch_);
    if (!dragStarted_ || button_ != Qt::LeftButton || right <= 0 || bottom <= 0) return false;
    qreal dist = 0;
    if (dragPos_.x() <= 0) { dx = -1; dist = -dragPos_.x(); }
    else if (dragPos_.x() >= right - 2) { dx = 1; dist = qMax(0.0, dragPos_.x() - right); }
    if (dx) {       // horizontal drag never moves vertically
        sx = qBound(4, qMax(cols_ / 2, 4) + int(dist / cw_), 2000);
        return true;
    }
    if (dragPos_.y() <= 0) { dy = -1; dist = -dragPos_.y(); }
    else if (dragPos_.y() >= bottom - 2) { dy = 1; dist = qMax(0.0, dragPos_.y() - bottom); }
    if (dy) sy = qBound(1, 1 + int(dist / (2 * ch_)), 4);
    return dy != 0;
}

void EditorView::horizontalStep(int cost)
{
    hWait_ -= cost;
    if (hWait_ > 0 || hPending_) return;   // never queue a second step
    hWait_ = kDelay;
    int dx, dy, sx, sy;
    overflow(dx, dy, sx, sy);
    if (!dx) return;
    hPending_ = true;
    nvim_->lua("luvarek.extend_sel(...)", {dx > 0 ? sx : -sx},
               [this](const QVariant &, const QString &) { hPending_ = false; });
}

void EditorView::tick()
{
    int dx, dy, sx, sy;
    if (!overflow(dx, dy, sx, sy)) { stopAutoScroll(); return; }
    if (dx) { horizontalStep(kTickCost); return; }
    nvim_->input(QString(dy > 0 ? "<S-Down>" : "<S-Up>").repeated(sy));
}

void EditorView::updateAutoScroll()
{
    int dx, dy, sx, sy;
    if (!overflow(dx, dy, sx, sy)) { stopAutoScroll(); return; }
    if (dx && !hDrag_) {
        hDrag_ = true;
        hWait_ = 0;
        hPending_ = false;
        nvim_->lua("luvarek.begin_horizontal_drag()");
    } else if (!dx && hDrag_) {
        hDrag_ = false;
        nvim_->lua("luvarek.end_horizontal_drag()");
    }
    if (!timer_.isActive()) timer_.start();
}

void EditorView::stopAutoScroll()
{
    timer_.stop();
    if (!hDrag_) return;
    hDrag_ = false;
    nvim_->lua("luvarek.end_horizontal_drag()");
    lastRow_ = lastCol_ = -1;   // after scrolling a screen cell means other text
}

void EditorView::endPress()
{
    stopAutoScroll();
    button_ = Qt::NoButton;
    dragStarted_ = false;
}

void EditorView::mouseMoveEvent(QMouseEvent *e)
{
    if (button_ == Qt::NoButton) return;
    if (!(e->buttons() & button_)) { endPress(); return; }
    dragPos_ = e->position();
    if ((dragPos_ - pressPos_).manhattanLength() >= 3) dragStarted_ = true;
    int dx, dy, sx, sy, row, col;
    overflow(dx, dy, sx, sy);
    cellAt(dragPos_, row, col);
    if (dx) {
        if (!hDrag_) {   // take the selection to the edge; then the timer owns it
            row = qBound(0, lastRow_, qMax(rows_ - 1, 0));
            col = dx > 0 ? qMax(cols_ - 1, 0) : 0;
            mouse(buttonName(button_), "drag", e->modifiers(), row, col);
            lastRow_ = row; lastCol_ = col; dragSent_ = true;
        }
    } else if (row != lastRow_ || col != lastCol_ || (dragStarted_ && !dragSent_) || hDrag_) {
        lastRow_ = row; lastCol_ = col; dragSent_ = true;
        mouse(buttonName(button_), "drag", e->modifiers(), row, col);
    }
    updateAutoScroll();
    if (dx && hDrag_) horizontalStep(kMotionCost);
}

void EditorView::wheelEvent(QWheelEvent *e)
{
    const bool horiz = qAbs(e->angleDelta().x()) > qAbs(e->angleDelta().y());
    wheel_ += horiz ? e->angleDelta().x() : e->angleDelta().y();
    int row, col;
    cellAt(e->position(), row, col);
    for (; qAbs(wheel_) >= 120; wheel_ -= wheel_ > 0 ? 120 : -120)
        mouse("wheel", horiz ? (wheel_ > 0 ? "left" : "right") : (wheel_ > 0 ? "up" : "down"),
              e->modifiers(), row, col);
    e->accept();
}
}

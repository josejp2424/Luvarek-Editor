// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDialog>
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace luvarek {
class NvimClient;
// Native Qt frontend to the existing Neovim search/replace RPC helpers.
class SearchDialog final : public QDialog {
    Q_OBJECT
public:
    SearchDialog(NvimClient *nvim, bool replacing, const QString &text, int flags,
                 bool hasSelection, QWidget *parent);
    QString query() const;
    int flags() const;
private:
    void find(bool forward);
    void replace(bool andFind);
    void replaceAll();
    void findAll();
    void mark();
    void setBusy(bool busy);
    void feedback(const QString &message);
    QString scope() const;
    NvimClient *nvim_;
    QLineEdit *find_ = nullptr;
    QLineEdit *replace_ = nullptr;
    QCheckBox *matchCase_ = nullptr;
    QCheckBox *wholeWord_ = nullptr;
    QCheckBox *regex_ = nullptr;
    QComboBox *scope_ = nullptr;
    QLabel *feedback_ = nullptr;
    QTreeWidget *results_ = nullptr;
    QWidget *controls_ = nullptr;
};
}

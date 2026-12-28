// SPDX-License-Identifier: GPL-3.0-or-later
#include "searchdialog.h"
#include "nvimclient.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace luvarek {
SearchDialog::SearchDialog(NvimClient *nvim, bool replacing, const QString &text,
                           int initialFlags, bool hasSelection, QWidget *parent)
    : QDialog(parent), nvim_(nvim)
{
    setWindowTitle(replacing ? tr("Find and replace") : tr("Find"));
    setModal(true);
    resize(560, replacing ? 310 : 290);
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(18,18,18,14);
    outer->setSpacing(12);
    controls_ = new QWidget(this);
    auto *box = new QVBoxLayout(controls_);
    box->setContentsMargins(0,0,0,0);
    box->setSpacing(12);

    auto *form = new QFormLayout;
    find_ = new QLineEdit(text, controls_);
    find_->setObjectName("findText");
    find_->setClearButtonEnabled(true);
    form->addRow(tr("Search for:"),find_);
    if (replacing) {
        replace_ = new QLineEdit(controls_);
        replace_->setObjectName("replaceText");
        form->addRow(tr("Replace with:"),replace_);
    }
    box->addLayout(form);
    auto *opts = new QGridLayout;
    matchCase_ = new QCheckBox(tr("Match case"));
    wholeWord_ = new QCheckBox(tr("Whole words"));
    regex_ = new QCheckBox(tr("Regular expression"));
    matchCase_->setChecked(initialFlags & 1);
    wholeWord_->setChecked(initialFlags & 2);
    regex_->setChecked(initialFlags & 8);
    opts->addWidget(matchCase_,0,0);
    opts->addWidget(wholeWord_,0,1);
    opts->addWidget(regex_,1,0,1,2);
    box->addLayout(opts);
    auto *scopeForm = new QFormLayout;
    scope_ = new QComboBox;
    scope_->setObjectName("replacementScope");
    scope_->addItem(tr("Current document"),QStringLiteral("doc"));
    if (replacing && hasSelection)
        scope_->addItem(tr("Selection"),QStringLiteral("sel"));
    scope_->addItem(tr("All open documents"),QStringLiteral("session"));
    scopeForm->addRow(tr("Scope:"),scope_);
    box->addLayout(scopeForm);

    auto *buttons = new QGridLayout;
    auto add = [&](const QString &title, int row, int col, auto fn) {
        auto *b = new QPushButton(title);
        b->setAutoDefault(false);
        connect(b,&QPushButton::clicked,this,fn);
        buttons->addWidget(b,row,col);
        return b;
    };
    add(tr("Find previous"),0,0,[this]{find(false);});
    add(tr("Find next"),0,1,[this]{find(true);});
    if (replacing) {
        add(tr("Replace"),1,0,[this]{replace(false);});
        add(tr("Replace and find"),1,1,[this]{replace(true);});
        auto *all = add(tr("Replace all"),2,1,[this]{replaceAll();});
        all->setObjectName("replaceAllButton");
    } else {
        add(tr("Mark matches"),1,0,[this]{mark();});
        add(tr("Find all"),1,1,[this]{findAll();});
    }
    box->addLayout(buttons);
    outer->addWidget(controls_);
    feedback_ = new QLabel;
    feedback_->setWordWrap(true);
    feedback_->setTextFormat(Qt::PlainText);
    feedback_->setMinimumHeight(25);
    outer->addWidget(feedback_);
    if (!replacing) {
        results_ = new QTreeWidget;
        results_->setHeaderLabels({tr("Document"),tr("Line"),tr("Match")});
        results_->setRootIsDecorated(false);
        results_->setAlternatingRowColors(true);
        results_->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
        results_->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        results_->header()->setSectionResizeMode(2,QHeaderView::Stretch);
        results_->hide();
        outer->addWidget(results_,1);
        connect(results_,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem *item,int){
            const auto data=item->data(0,Qt::UserRole).toList();
            if(data.size()==3) nvim_->lua("luvarek.goto_pos(...)",data);
            accept();
        });
    }
    auto *bottom = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(bottom,&QDialogButtonBox::rejected,this,&QDialog::reject);
    outer->addWidget(bottom);
    connect(find_,&QLineEdit::returnPressed,this,[this]{ find(true); });
    find_->selectAll();
    find_->setFocus();
}
QString SearchDialog::query() const { return find_->text(); }
int SearchDialog::flags() const
{
    return (matchCase_->isChecked()?1:0) | (wholeWord_->isChecked()?2:0) | (regex_->isChecked()?8:0);
}
QString SearchDialog::scope() const { return scope_->currentData().toString(); }
void SearchDialog::setBusy(bool busy) { controls_->setEnabled(!busy); }
void SearchDialog::feedback(const QString &message) { feedback_->setText(message); }
void SearchDialog::find(bool forward)
{
    if(query().isEmpty()){feedback(tr("Enter text to search.")); return;}
    setBusy(true);
    QPointer<SearchDialog> self(this);
    nvim_->lua("return luvarek.find(...)",{query(),flags(),forward,false},
        [self](const QVariant &reply,const QString &error){
            if(!self) return;
            self->setBusy(false);
            self->feedback(!error.isEmpty()||reply.isNull()?self->tr("Search failed"):
                reply.toBool()?self->tr("Match selected"):self->tr("No matches found"));
        });
}
void SearchDialog::replace(bool andFind)
{
    if(query().isEmpty()){feedback(tr("Enter text to search."));return;}
    setBusy(true);
    QPointer<SearchDialog> self(this);
    nvim_->lua("return luvarek.replace(...)",{query(),replace_->text(),flags(),andFind},
        [self](const QVariant &reply,const QString &error) {
            if(!self) return;
            self->setBusy(false);
            const auto r=reply.toList();
            if(!error.isEmpty()||r.size()<2||r[0].toInt()<0) self->feedback(self->tr("Replacement failed"));
            else if(r[0].toInt()) self->feedback(self->tr("Replaced one match"));
            else self->feedback(r[1].toInt()?self->tr("Match selected"):self->tr("No matches found"));
        });
}
void SearchDialog::replaceAll()
{
    if(query().isEmpty()){feedback(tr("Enter text to search."));return;}
    const QString target=scope();
    if(target=="session" && QMessageBox::question(this,tr("Replace all"),
        tr("Replace matches in all open documents? Changes will not be saved automatically."))!=QMessageBox::Yes) return;
    setBusy(true);
    QPointer<SearchDialog> self(this);
    nvim_->lua("return luvarek.replace_all(...)",{query(),replace_->text(),flags(),target},
        [self](const QVariant &reply,const QString &error){
            if(!self) return;
            self->setBusy(false);
            const auto r=reply.toList();
            if(!error.isEmpty()||r.size()<2||r[0].toInt()<0) self->feedback(self->tr("Replacement failed"));
            else {
                QString message=self->tr("Replaced: %1 · Documents: %2").arg(r[0].toInt()).arg(r[1].toInt());
                if(r.value(2).toInt()>0) message+=QStringLiteral("\n")+
                    self->tr("Read-only or unavailable documents skipped: %1").arg(r.value(2).toInt());
                self->feedback(message);
            }
        });
}
void SearchDialog::findAll()
{
    if(query().isEmpty()){feedback(tr("Enter text to search."));return;}
    setBusy(true);
    QPointer<SearchDialog> self(this);
    nvim_->lua("return luvarek.find_all(...)",{query(),flags(),scope()},
        [self](const QVariant &reply,const QString &error){
            if(!self) return;
            self->setBusy(false);
            if(!error.isEmpty()||reply.isNull()){self->feedback(self->tr("Search failed"));return;}
            auto *list=self->results_;
            list->clear();
            for(const auto &v:reply.toList()){
                const auto row=v.toList();
                if(row.size()<5) continue;
                const QString name=row[1].toString();
                auto *item=new QTreeWidgetItem(list,{name.isEmpty()?self->tr("Untitled"):QFileInfo(name).fileName(),
                    QString::number(row[2].toInt()), row[4].toString().trimmed().left(500)});
                item->setData(0,Qt::UserRole,QVariantList{row[0],row[2],row[3]});
                item->setToolTip(0,name);
            }
            list->setVisible(list->topLevelItemCount()>0);
            if(list->isVisible()) self->resize(qMax(620,self->width()),480);
            self->feedback(self->tr("Matching lines: %1").arg(list->topLevelItemCount()));
        });
}
void SearchDialog::mark()
{
    if(query().isEmpty()){feedback(tr("Enter text to search."));return;}
    setBusy(true);
    QPointer<SearchDialog> self(this);
    nvim_->lua("return luvarek.mark(...)",{query(),flags()},[self](const QVariant &r,const QString &error){
        if(!self) return;
        self->setBusy(false);
        if(!error.isEmpty()||r.toInt()<0) self->feedback(self->tr("Search failed"));
        else self->feedback(self->tr("Marked matches: %1").arg(r.toInt()));
    });
}
}

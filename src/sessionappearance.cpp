// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Essora Project
#include "sessionappearance.h"
#include "inheritedpalette.hpp"
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QHash>
#include <QIcon>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>
#include <QStringList>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
QString homeForUid(uid_t uid)
{
    if (uid == 0 || uid == uid_t(-1)) return {};
    const passwd *pw = getpwuid(uid);
    if (!pw || !pw->pw_dir) return {};
    const QString home = QString::fromLocal8Bit(pw->pw_dir);
    return QFileInfo(home).isDir() ? home : QString();
}

QString desktopUserHome()
{
    // Prefer the identity provided by the privilege launcher, not root's HOME.
    if (getuid() != 0) {
        const QString home = homeForUid(getuid());
        if (!home.isEmpty()) return home;
    }
    for (const char *key : {"SUDO_UID", "PKEXEC_UID"}) {
        bool ok = false;
        const auto id = qEnvironmentVariable(key).toULongLong(&ok);
        if (ok && id > 0 && id < qulonglong(uid_t(-1))) {
            const QString home = homeForUid(uid_t(id));
            if (!home.isEmpty()) return home;
        }
    }
    for (const char *key : {"SUDO_USER", "DOAS_USER"}) {
        const QByteArray name = qgetenv(key);
        if (name.isEmpty()) continue;
        const passwd *pw = getpwnam(name.constData());
        if (pw && pw->pw_uid != 0) {
            const QString home = homeForUid(pw->pw_uid);
            if (!home.isEmpty()) return home;
        }
    }
    // Some gksu/ROX launchers retain HOME, XAUTHORITY or the user runtime dir.
    for (const char *key : {"HOME", "XDG_RUNTIME_DIR", "XAUTHORITY"}) {
        const QByteArray path = qgetenv(key);
        struct stat info {};
        if (!path.isEmpty() && stat(path.constData(), &info) == 0 && info.st_uid != 0) {
            const QString home = homeForUid(info.st_uid);
            if (!home.isEmpty()) return home;
        }
    }
    // No deterministic source identity: do not guess another user's home.
    return {};
}

// Read bounded data only. Never load the user's Qt plugins or execute GTK,
// shell, or Neovim configuration as part of appearance inheritance.
QByteArray smallFile(const QString &path, qint64 limit = 65536)
{
    QFileInfo info(path);
    if (!info.isFile() || info.size() > limit) return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const auto bytes = f.read(limit + 1);
    return bytes.size() <= limit ? bytes : QByteArray();
}

QHash<QString, QString> readIni(const QString &path)
{
    QHash<QString, QString> values;
    QString section;
    const auto lines = QString::fromUtf8(smallFile(path)).split(QLatin1Char('\n'));
    for (QString line : lines) {
        line = line.trimmed();
        if (line.startsWith('#') || line.startsWith(';') || line.isEmpty()) continue;
        if (line.startsWith('[') && line.endsWith(']')) {
            section = line.mid(1, line.size() - 2);
            continue;
        }
        const auto sep = line.indexOf('=');
        if (sep <= 0) continue;
        QString value = line.mid(sep+1).trimmed();
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
            value = value.mid(1, value.size()-2);
        values.insert(section + '/' + line.left(sep).trimmed(), value);
    }
    return values;
}

QColor color(const QJsonObject &obj, const char *key)
{
    const auto text = obj.value(QLatin1String(key)).toString();
    static const QRegularExpression hex(QStringLiteral("^#[a-fA-F0-9]{6}$"));
    return hex.match(text).hasMatch() ? QColor(text) : QColor();
}

bool applyColors(QPalette &p, const QJsonObject &obj)
{
    const struct { const char *key; QPalette::ColorRole role; } roles[] = {
        {"Window",QPalette::Window},{"WindowText",QPalette::WindowText},
        {"Base",QPalette::Base},{"AlternateBase",QPalette::AlternateBase},{"Text",QPalette::Text},
        {"Button",QPalette::Button},{"ButtonText",QPalette::ButtonText},{"BrightText",QPalette::BrightText},
        {"Highlight",QPalette::Highlight},{"HighlightedText",QPalette::HighlightedText},
        {"ToolTipBase",QPalette::ToolTipBase},{"ToolTipText",QPalette::ToolTipText},
        {"Link",QPalette::Link},{"LinkVisited",QPalette::LinkVisited},{"Light",QPalette::Light},
        {"Midlight",QPalette::Midlight},{"Dark",QPalette::Dark},{"Mid",QPalette::Mid},
        {"Shadow",QPalette::Shadow},{"PlaceholderText",QPalette::PlaceholderText}
    };
    for (const char *key : {"Window","WindowText","Base","Text","Button","ButtonText","Highlight","HighlightedText"})
        if (!color(obj,key).isValid()) return false;
    for (const auto &r : roles) {
        const auto c = color(obj,r.key);
        if (c.isValid()) p.setColor(r.role,c);
    }
    QColor disabled = color(obj,"DisabledText");
    if (!disabled.isValid()) {
        const auto a = p.color(QPalette::Text), b = p.color(QPalette::Base);
        disabled = QColor((a.red()+b.red())/2,(a.green()+b.green())/2,(a.blue()+b.blue())/2);
    }
    for (const auto role : {QPalette::WindowText,QPalette::Text,QPalette::ButtonText})
        p.setColor(QPalette::Disabled,role,disabled);
    p.setColor(QPalette::Disabled,QPalette::Highlight,p.color(QPalette::Mid));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    p.setColor(QPalette::Accent,p.color(QPalette::Highlight));
#endif
    return true;
}

// The built-in palettes are the literal values used by Luvarek Desktop 0.1.7.
QJsonObject builtIn(const QString &name)
{
    if (name == "outline")
        return {{"Window","#1b202c"},{"WindowText","#dbe0e7"},{"Base","#171c25"},
            {"AlternateBase","#252d38"},{"Text","#dbe0e7"},{"Button","#282f3c"},
            {"ButtonText","#dbe0e7"},{"Highlight","#a1c124"},{"HighlightedText","#1b202c"},
            {"ToolTipBase","#282f3c"},{"ToolTipText","#dbe0e7"},{"Mid","#3b4653"},
            {"Light","#3e4856"},{"Midlight","#303845"},{"Dark","#12161e"},{"Shadow","#0b0e13"},
            {"PlaceholderText","#8c95a3"},{"DisabledText","#6e7783"},{"Link","#e56637"},
            {"LinkVisited","#c69bdc"},{"BrightText","#ffffff"}};
    if (name == "steel-green")
        return {{"Window","#112333"},{"WindowText","#c8dbec"},{"Base","#0e1b28"},
            {"AlternateBase","#152b3c"},{"Text","#d3dae3"},{"Button","#13324d"},
            {"ButtonText","#c8dbec"},{"Highlight","#1f7a52"},{"HighlightedText","#ffffff"},
            {"ToolTipBase","#112333"},{"ToolTipText","#c8dbec"},{"Mid","#20394b"},
            {"Light","#34556c"},{"Midlight","#284357"},{"Dark","#0b1721"},{"Shadow","#080f16"},
            {"PlaceholderText","#899eaf"},{"DisabledText","#738797"},{"Link","#e56637"},
            {"LinkVisited","#c69bdc"},{"BrightText","#ffffff"}};
    return {};
}

QJsonObject external(const QString &home, const QString &theme)
{
    const QString id = theme.mid(9);
    static const QRegularExpression identifier(QStringLiteral("^[a-z0-9][a-z0-9-]{0,63}$"));
    if (!theme.startsWith("external:") || !identifier.match(id).hasMatch()) return {};
    const QStringList roots{home + "/.local/share", "/usr/local/share", "/usr/share"};
    for (const auto &root : roots) {
        const auto obj = QJsonDocument::fromJson(smallFile(root + "/luvarek/themes/qt/" + id + ".json")).object();
        if (obj.value("format").toInt() == 1 && obj.value("id").toString() == id)
            return obj.value("palette").toObject();
    }
    return {};
}

QJsonObject gtkColors(const QJsonObject &gtk)
{
    QJsonObject colors;
    const struct { const char *qt; const char *gtk; } keys[] = {
        {"Window","theme_bg_color"},{"Button","theme_bg_color"},{"WindowText","theme_fg_color"},
        {"ButtonText","theme_fg_color"},{"Base","theme_base_color"},{"Text","theme_text_color"},
        {"Highlight","theme_selected_bg_color"},{"HighlightedText","theme_selected_fg_color"},
        {"Mid","borders"},{"Link","link_color"}
    };
    for (const auto &k : keys) colors.insert(k.qt,gtk.value(k.gtk));
    colors.insert("ToolTipBase",colors.value("Window"));
    colors.insert("ToolTipText",colors.value("WindowText"));
    colors.insert("AlternateBase",colors.value("Window"));
    return colors;
}

QJsonObject gtkCssColors(const QString &home, const QString &theme)
{
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9_. -]{1,100}$"));
    if (!safe.match(theme).hasMatch() || theme == "." || theme == "..") return {};
    QJsonObject symbols;
    static const QRegularExpression def(QStringLiteral("@define-color\\s+([A-Za-z0-9_]+)\\s+(#[0-9A-Fa-f]{6})\\s*;"));
    for (const auto &dir : {home + "/.themes/",home + "/.local/share/themes/",QStringLiteral("/usr/share/themes/")}) {
        const QString css = QString::fromUtf8(smallFile(dir + theme + "/gtk-3.0/gtk.css", 524288));
        auto m = def.globalMatch(css);
        while (m.hasNext()) {
            const auto hit = m.next();
            symbols.insert(hit.captured(1),hit.captured(2));
        }
        if (!symbols.isEmpty()) break;
    }
    // The generated GTK3 themes may use libadwaita-style names; use literal values only.
    const struct { const char *first; const char *second; } pairs[] = {
        {"theme_bg_color","window_bg_color"}, {"theme_fg_color","window_fg_color"},
        {"theme_base_color","view_bg_color"}, {"theme_text_color","view_fg_color"},
        {"theme_selected_bg_color","accent_bg_color"}, {"theme_selected_fg_color","accent_fg_color"}
    };
    for (const auto &pair : pairs)
        if (!symbols.contains(pair.first)) symbols.insert(pair.first,symbols.value(pair.second));
    return gtkColors(symbols);
}
}

namespace luvarek {
void inheritDesktopAppearance(QApplication &app)
{
    if (geteuid() != 0) return; // Native Qt and Luvarek session already own normal-user appearance.
    // Keep editor preferences separate even if a privilege launcher retained the user's HOME.
    if (const passwd *root = getpwuid(0); root && root->pw_dir) {
        const QString config=QString::fromLocal8Bit(root->pw_dir)+"/.config";
        QSettings::setPath(QSettings::NativeFormat,QSettings::UserScope,config);
        QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,config);
    }
    QPalette pal = app.palette();
    bool havePalette = snapshot::apply(pal,qEnvironmentVariable("ROX_QT_THEME_PALETTE"));
    const QString home = desktopUserHome();
    if (!home.isEmpty()) {
        auto desktop = readIni(home + "/.config/luvarek/desktop.conf");
        auto gtk = readIni(home + "/.config/gtk-3.0/settings.ini");
        const QString theme = desktop.value("Appearance/Theme");
        if (!havePalette) {
            QJsonObject palette = theme.startsWith("external:") ? external(home,theme) : builtIn(theme);
            if (theme == "gtk3" || palette.isEmpty()) {
                const auto gtkEnv = QJsonDocument::fromJson(qgetenv("LUVAREK_GTK_PALETTE")).object();
                if (!gtkEnv.isEmpty()) palette = gtkColors(gtkEnv);
                else palette = gtkCssColors(home,gtk.value("Settings/gtk-theme-name",desktop.value("Appearance/GtkTheme")));
            }
            havePalette = applyColors(pal,palette);
        }
        // Only select installed theme names. Do not append user-controlled paths to Qt plugin or icon search paths.
        const QString icon = desktop.value("Appearance/IconTheme",gtk.value("Settings/gtk-icon-theme-name"));
        static const QRegularExpression iconName(QStringLiteral("^[A-Za-z0-9_. -]{1,100}$"));
        if (iconName.match(icon).hasMatch() && icon != "." && icon != "..") QIcon::setThemeName(icon);
        const QString fontDescription = desktop.value("Appearance/Font");
        QFont font;
        if (!fontDescription.isEmpty() && fontDescription.size() < 256 && font.fromString(fontDescription))
            app.setFont(font);
        else {
            const auto match = QRegularExpression(QStringLiteral("^(.+?)\\s+([0-9]+(?:\\.[0-9]+)?)$"))
                .match(gtk.value("Settings/gtk-font-name"));
            if (match.hasMatch()) {
                const double size = match.captured(2).toDouble();
                if (size >= 6 && size <= 48) { QFont f(match.captured(1)); f.setPointSizeF(size); app.setFont(f); }
            }
        }
    }
    if (havePalette) app.setPalette(pal);
}
}

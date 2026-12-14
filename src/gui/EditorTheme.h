#ifndef EDITORTHEME_H
#define EDITORTHEME_H

#include <QColor>
#include <QString>
#include <QVector>

namespace theme {

    struct EditorPalette {
        QString id;
        QString name;
        bool isLight = false;

        // UI chrome (expanded into res/gui/theme.qss)
        QColor bg0;
        QColor bg1;
        QColor bg2;
        QColor bg3;
        QColor bg4;
        QColor fg0;
        QColor fg1;
        QColor fg2;
        QColor fg3;
        QColor fg4;
        QColor gray;
        QColor accent;
        QColor accentHover;
        QColor accentPressed;
        QColor info;
        QColor ok;
        QColor warn;
        QColor warnBorder;
        QColor err;

        // editor overlays
        QColor selectionBg;
        QColor selectionFg;
        QColor sameWordBg;
        QColor gutterBg;
        QColor gutterSep;
        QColor gutterFg;
        QColor gutterActiveFg;
        QColor bracketBg;
        QColor bracketFg;
        QColor findCurrentBg;
        QColor findCurrentFg;
        QColor findMatchBg;
        QColor execLineBg;
        QColor execLineFg;

        // syntax tokens
        QColor keyword;
        QColor type;
        QColor function;
        QColor builtin;
        QColor extend;
        QColor constant;
        QColor string;
        QColor escape;
        QColor comment;
        QColor member;
        QColor header;
    };

    const QVector<EditorPalette>& allThemes();
    const EditorPalette& themeById(const QString& _id);
    const EditorPalette& currentTheme();
    QString styleSheet(const EditorPalette& _pal = currentTheme());

} // namespace theme

#endif // EDITORTHEME_H

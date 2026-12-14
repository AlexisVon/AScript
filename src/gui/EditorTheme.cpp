#include "EditorTheme.h"

#include "Settings.h"

#include <QFile>

// Palette colors inspired by Gruvbox, One Dark, Dark+/Light+, Tokyo Night, Catppuccin, and Nord.

namespace theme {

    namespace {

        QColor rgba(int _r, int _g, int _b, int _a = 255) {
            return QColor(_r, _g, _b, _a);
        }

        const QString& qssTemplate() {
            static const QString s_tpl = [] {
                QFile f(QStringLiteral(":/ui/theme.qss"));
                return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
            }();
            return s_tpl;
        }

        QVector<EditorPalette> buildThemes() {
            QVector<EditorPalette> list;
            list.reserve(9);

            // 1. Gruvbox Dark (default)
            list.append({
                QStringLiteral("gruvbox"),
                QStringLiteral("Gruvbox Dark"),
                false,
                rgba(0x28, 0x28, 0x28), // bg0
                rgba(0x32, 0x30, 0x2f), // bg1
                rgba(0x3c, 0x38, 0x36), // bg2
                rgba(0x50, 0x49, 0x45), // bg3
                rgba(0x66, 0x5c, 0x54), // bg4
                rgba(0xfb, 0xf1, 0xc7), // fg0
                rgba(0xeb, 0xdb, 0xb2), // fg1
                rgba(0xd5, 0xc4, 0xa1), // fg2
                rgba(0xbd, 0xae, 0x93), // fg3
                rgba(0xa8, 0x99, 0x84), // fg4
                rgba(0x92, 0x83, 0x74), // gray
                rgba(0x8e, 0xc0, 0x7c), // accent
                rgba(0xb8, 0xbb, 0x26), // accentHover
                rgba(0x98, 0x97, 0x1a), // accentPressed
                rgba(0x83, 0xa5, 0x98), // info
                rgba(0xb8, 0xbb, 0x26), // ok
                rgba(0xfa, 0xbd, 0x2f), // warn
                rgba(0xd7, 0x99, 0x21), // warnBorder
                rgba(0xfb, 0x49, 0x34), // err
                rgba(0x50, 0x49, 0x45), // selectionBg
                rgba(0xfb, 0xf1, 0xc7), // selectionFg
                rgba(0x50, 0x49, 0x45), // sameWordBg
                rgba(0x28, 0x28, 0x28), // gutterBg
                rgba(0x3c, 0x38, 0x36), // gutterSep
                rgba(0x92, 0x83, 0x74), // gutterFg
                rgba(0xeb, 0xdb, 0xb2), // gutterActiveFg
                rgba(0x83, 0xa5, 0x98, 90), // bracketBg
                rgba(0xfb, 0xf1, 0xc7), // bracketFg
                rgba(0xfa, 0xbd, 0x2f, 150), // findCurrentBg
                rgba(0x28, 0x28, 0x28), // findCurrentFg
                rgba(0xfe, 0x80, 0x19, 70), // findMatchBg
                rgba(0x83, 0xa5, 0x98, 100), // execLineBg
                rgba(0xfb, 0xf1, 0xc7), // execLineFg
                rgba(0xfb, 0x49, 0x34), // keyword
                rgba(0xfa, 0xbd, 0x2f), // type
                rgba(0x83, 0xa5, 0x98), // function
                rgba(0xd3, 0x86, 0x9b), // builtin
                rgba(0x8e, 0xc0, 0x7c), // extend
                rgba(0xfe, 0x80, 0x19), // constant
                rgba(0xb8, 0xbb, 0x26), // string
                rgba(0xfe, 0x80, 0x19), // escape
                rgba(0x92, 0x83, 0x74), // comment
                rgba(0xd5, 0xc4, 0xa1), // member
                rgba(0xfa, 0xbd, 0x2f), // header
            });

            // 2. One Dark
            list.append({
                QStringLiteral("onedark"),
                QStringLiteral("One Dark"),
                false,
                rgba(0x28, 0x2c, 0x34), // bg0
                rgba(0x21, 0x25, 0x2b), // bg1
                rgba(0x2c, 0x31, 0x3c), // bg2
                rgba(0x3e, 0x44, 0x51), // bg3
                rgba(0x4b, 0x52, 0x63), // bg4
                rgba(0xe6, 0xed, 0xf3), // fg0
                rgba(0xab, 0xb2, 0xbf), // fg1
                rgba(0x9d, 0xa5, 0xb4), // fg2
                rgba(0x8b, 0x92, 0xa0), // fg3
                rgba(0x7f, 0x84, 0x8e), // fg4
                rgba(0x5c, 0x63, 0x70), // gray
                rgba(0x61, 0xaf, 0xef), // accent
                rgba(0x74, 0xba, 0xf2), // accentHover
                rgba(0x4d, 0x96, 0xd4), // accentPressed
                rgba(0x61, 0xaf, 0xef), // info
                rgba(0x98, 0xc3, 0x79), // ok
                rgba(0xe5, 0xc0, 0x7b), // warn
                rgba(0xd1, 0x9a, 0x66), // warnBorder
                rgba(0xe0, 0x6c, 0x75), // err
                rgba(0x3e, 0x44, 0x51), // selectionBg
                rgba(0xe6, 0xed, 0xf3), // selectionFg
                rgba(0x3e, 0x44, 0x51), // sameWordBg
                rgba(0x28, 0x2c, 0x34), // gutterBg
                rgba(0x3e, 0x44, 0x51), // gutterSep
                rgba(0x5c, 0x63, 0x70), // gutterFg
                rgba(0xab, 0xb2, 0xbf), // gutterActiveFg
                rgba(0x52, 0x8b, 0xff, 80), // bracketBg
                rgba(0xe6, 0xed, 0xf3), // bracketFg
                rgba(0xe5, 0xc0, 0x7b, 160), // findCurrentBg
                rgba(0x28, 0x2c, 0x34), // findCurrentFg
                rgba(0xd1, 0x9a, 0x66, 70), // findMatchBg
                rgba(0x61, 0xaf, 0xef, 90), // execLineBg
                rgba(0xe6, 0xed, 0xf3), // execLineFg
                rgba(0xc6, 0x78, 0xdd), // keyword
                rgba(0xe5, 0xc0, 0x7b), // type
                rgba(0x61, 0xaf, 0xef), // function
                rgba(0x56, 0xb6, 0xc2), // builtin
                rgba(0x56, 0xb6, 0xc2), // extend
                rgba(0xd1, 0x9a, 0x66), // constant
                rgba(0x98, 0xc3, 0x79), // string
                rgba(0x56, 0xb6, 0xc2), // escape
                rgba(0x5c, 0x63, 0x70), // comment
                rgba(0xe0, 0x6c, 0x75), // member
                rgba(0xe5, 0xc0, 0x7b), // header
            });

            // 3. Dark+
            list.append({
                QStringLiteral("darkplus"),
                QStringLiteral("Dark+"),
                false,
                rgba(0x1e, 0x1e, 0x1e), // bg0
                rgba(0x25, 0x25, 0x26), // bg1
                rgba(0x2d, 0x2d, 0x30), // bg2
                rgba(0x3e, 0x3e, 0x42), // bg3
                rgba(0x52, 0x52, 0x57), // bg4
                rgba(0xff, 0xff, 0xff), // fg0
                rgba(0xd4, 0xd4, 0xd4), // fg1
                rgba(0xbc, 0xbc, 0xbc), // fg2
                rgba(0xa0, 0xa0, 0xa0), // fg3
                rgba(0x8c, 0x8c, 0x8c), // fg4
                rgba(0x6e, 0x6e, 0x6e), // gray
                rgba(0x00, 0x7a, 0xcc), // accent
                rgba(0x1c, 0x97, 0xea), // accentHover
                rgba(0x00, 0x62, 0xa3), // accentPressed
                rgba(0x4f, 0xc1, 0xff), // info
                rgba(0x89, 0xd1, 0x85), // ok
                rgba(0xdc, 0xdc, 0xaa), // warn
                rgba(0xcc, 0xa7, 0x00), // warnBorder
                rgba(0xf4, 0x87, 0x71), // err
                rgba(0x26, 0x4f, 0x78), // selectionBg
                rgba(0xff, 0xff, 0xff), // selectionFg
                rgba(0x3a, 0x3d, 0x41), // sameWordBg
                rgba(0x1e, 0x1e, 0x1e), // gutterBg
                rgba(0x33, 0x33, 0x33), // gutterSep
                rgba(0x85, 0x85, 0x85), // gutterFg
                rgba(0xc6, 0xc6, 0xc6), // gutterActiveFg
                rgba(0x51, 0x5c, 0x6a, 130), // bracketBg
                rgba(0xff, 0xff, 0xff), // bracketFg
                rgba(0xd1, 0x86, 0x16, 170), // findCurrentBg
                rgba(0xff, 0xff, 0xff), // findCurrentFg
                rgba(0xea, 0x5c, 0x00, 75), // findMatchBg
                rgba(0x26, 0x4f, 0x78, 140), // execLineBg
                rgba(0xff, 0xff, 0xff), // execLineFg
                rgba(0xc5, 0x86, 0xc0), // keyword
                rgba(0x4e, 0xc9, 0xb0), // type
                rgba(0xdc, 0xdc, 0xaa), // function
                rgba(0x56, 0x9c, 0xd6), // builtin
                rgba(0x4f, 0xc1, 0xff), // extend
                rgba(0xb5, 0xce, 0xa8), // constant
                rgba(0xce, 0x91, 0x78), // string
                rgba(0xd7, 0xba, 0x7d), // escape
                rgba(0x6a, 0x99, 0x55), // comment
                rgba(0x9c, 0xdc, 0xfe), // member
                rgba(0xdc, 0xdc, 0xaa), // header
            });

            // 4. Tokyo Night
            list.append({
                QStringLiteral("tokyonight"),
                QStringLiteral("Tokyo Night"),
                false,
                rgba(0x1a, 0x1b, 0x26), // bg0
                rgba(0x16, 0x16, 0x1e), // bg1
                rgba(0x24, 0x28, 0x3b), // bg2
                rgba(0x29, 0x2e, 0x42), // bg3
                rgba(0x41, 0x48, 0x68), // bg4
                rgba(0xe0, 0xe6, 0xff), // fg0
                rgba(0xc0, 0xca, 0xf5), // fg1
                rgba(0xa9, 0xb1, 0xd6), // fg2
                rgba(0x9a, 0xa5, 0xce), // fg3
                rgba(0x78, 0x7c, 0x99), // fg4
                rgba(0x56, 0x5f, 0x89), // gray
                rgba(0x7a, 0xa2, 0xf7), // accent
                rgba(0x89, 0xb4, 0xfa), // accentHover
                rgba(0x5a, 0x7f, 0xd6), // accentPressed
                rgba(0x7d, 0xcf, 0xff), // info
                rgba(0x9e, 0xce, 0x6a), // ok
                rgba(0xe0, 0xaf, 0x68), // warn
                rgba(0xb8, 0x8a, 0x44), // warnBorder
                rgba(0xf7, 0x76, 0x8e), // err
                rgba(0x33, 0x46, 0x7c), // selectionBg
                rgba(0xc0, 0xca, 0xf5), // selectionFg
                rgba(0x2e, 0x3c, 0x64), // sameWordBg
                rgba(0x1a, 0x1b, 0x26), // gutterBg
                rgba(0x29, 0x2e, 0x42), // gutterSep
                rgba(0x56, 0x5f, 0x89), // gutterFg
                rgba(0xc0, 0xca, 0xf5), // gutterActiveFg
                rgba(0x7a, 0xa2, 0xf7, 80), // bracketBg
                rgba(0xe0, 0xe6, 0xff), // bracketFg
                rgba(0xe0, 0xaf, 0x68, 160), // findCurrentBg
                rgba(0x1a, 0x1b, 0x26), // findCurrentFg
                rgba(0xff, 0x9e, 0x64, 70), // findMatchBg
                rgba(0x7a, 0xa2, 0xf7, 90), // execLineBg
                rgba(0xe0, 0xe6, 0xff), // execLineFg
                rgba(0xbb, 0x9a, 0xf7), // keyword
                rgba(0x2a, 0xc3, 0xde), // type
                rgba(0x7a, 0xa2, 0xf7), // function
                rgba(0xf7, 0x76, 0x8e), // builtin
                rgba(0x73, 0xda, 0xca), // extend
                rgba(0xff, 0x9e, 0x64), // constant
                rgba(0x9e, 0xce, 0x6a), // string
                rgba(0x89, 0xdd, 0xff), // escape
                rgba(0x56, 0x5f, 0x89), // comment
                rgba(0x7d, 0xcf, 0xff), // member
                rgba(0xe0, 0xaf, 0x68), // header
            });

            // 5. Catppuccin Mocha
            list.append({
                QStringLiteral("catppuccin"),
                QStringLiteral("Catppuccin Mocha"),
                false,
                rgba(0x1e, 0x1e, 0x2e), // bg0
                rgba(0x18, 0x18, 0x25), // bg1
                rgba(0x31, 0x32, 0x44), // bg2
                rgba(0x45, 0x47, 0x5a), // bg3
                rgba(0x58, 0x5b, 0x70), // bg4
                rgba(0xf5, 0xe0, 0xdc), // fg0
                rgba(0xcd, 0xd6, 0xf4), // fg1
                rgba(0xba, 0xc2, 0xde), // fg2
                rgba(0xa6, 0xad, 0xc8), // fg3
                rgba(0x93, 0x99, 0xb2), // fg4
                rgba(0x6c, 0x70, 0x86), // gray
                rgba(0x89, 0xb4, 0xfa), // accent
                rgba(0xb4, 0xbe, 0xfe), // accentHover
                rgba(0x74, 0xc7, 0xec), // accentPressed
                rgba(0x89, 0xdc, 0xeb), // info
                rgba(0xa6, 0xe3, 0xa1), // ok
                rgba(0xf9, 0xe2, 0xaf), // warn
                rgba(0xdf, 0x8e, 0x1d), // warnBorder
                rgba(0xf3, 0x8b, 0xa8), // err
                rgba(0x45, 0x47, 0x5a), // selectionBg
                rgba(0xcd, 0xd6, 0xf4), // selectionFg
                rgba(0x3b, 0x3d, 0x52), // sameWordBg
                rgba(0x1e, 0x1e, 0x2e), // gutterBg
                rgba(0x31, 0x32, 0x44), // gutterSep
                rgba(0x6c, 0x70, 0x86), // gutterFg
                rgba(0xcd, 0xd6, 0xf4), // gutterActiveFg
                rgba(0x89, 0xb4, 0xfa, 80), // bracketBg
                rgba(0xf5, 0xe0, 0xdc), // bracketFg
                rgba(0xf9, 0xe2, 0xaf, 160), // findCurrentBg
                rgba(0x1e, 0x1e, 0x2e), // findCurrentFg
                rgba(0xfa, 0xb3, 0x87, 70), // findMatchBg
                rgba(0x89, 0xb4, 0xfa, 90), // execLineBg
                rgba(0xcd, 0xd6, 0xf4), // execLineFg
                rgba(0xcb, 0xa6, 0xf7), // keyword
                rgba(0xf9, 0xe2, 0xaf), // type
                rgba(0x89, 0xb4, 0xfa), // function
                rgba(0xf3, 0x8b, 0xa8), // builtin
                rgba(0x94, 0xe2, 0xd5), // extend
                rgba(0xfa, 0xb3, 0x87), // constant
                rgba(0xa6, 0xe3, 0xa1), // string
                rgba(0xf2, 0xcd, 0xcd), // escape
                rgba(0x6c, 0x70, 0x86), // comment
                rgba(0xb4, 0xbe, 0xfe), // member
                rgba(0xf9, 0xe2, 0xaf), // header
            });

            // 6. Nord (arctic cool blue-gray)
            list.append({
                QStringLiteral("nord"),
                QStringLiteral("Nord"),
                false,
                rgba(0x2e, 0x34, 0x40), // bg0
                rgba(0x27, 0x2c, 0x36), // bg1
                rgba(0x3b, 0x42, 0x52), // bg2
                rgba(0x43, 0x4c, 0x5e), // bg3
                rgba(0x4c, 0x56, 0x6a), // bg4
                rgba(0xec, 0xef, 0xf4), // fg0
                rgba(0xe5, 0xe9, 0xf0), // fg1
                rgba(0xd8, 0xde, 0xe9), // fg2
                rgba(0xb8, 0xc2, 0xd4), // fg3
                rgba(0x98, 0xa4, 0xb8), // fg4
                rgba(0x61, 0x6e, 0x88), // gray
                rgba(0x88, 0xc0, 0xd0), // accent
                rgba(0x8f, 0xbc, 0xbb), // accentHover
                rgba(0x5e, 0x81, 0xac), // accentPressed
                rgba(0x81, 0xa1, 0xc1), // info
                rgba(0xa3, 0xbe, 0x8c), // ok
                rgba(0xeb, 0xcb, 0x8b), // warn
                rgba(0xd0, 0x87, 0x70), // warnBorder
                rgba(0xbf, 0x61, 0x6a), // err
                rgba(0x43, 0x4c, 0x5e), // selectionBg
                rgba(0xec, 0xef, 0xf4), // selectionFg
                rgba(0x43, 0x4c, 0x5e), // sameWordBg
                rgba(0x2e, 0x34, 0x40), // gutterBg
                rgba(0x3b, 0x42, 0x52), // gutterSep
                rgba(0x61, 0x6e, 0x88), // gutterFg
                rgba(0xd8, 0xde, 0xe9), // gutterActiveFg
                rgba(0x88, 0xc0, 0xd0, 80), // bracketBg
                rgba(0xec, 0xef, 0xf4), // bracketFg
                rgba(0xeb, 0xcb, 0x8b, 160), // findCurrentBg
                rgba(0x2e, 0x34, 0x40), // findCurrentFg
                rgba(0xd0, 0x87, 0x70, 75), // findMatchBg
                rgba(0x81, 0xa1, 0xc1, 95), // execLineBg
                rgba(0xec, 0xef, 0xf4), // execLineFg
                rgba(0x81, 0xa1, 0xc1), // keyword
                rgba(0x8f, 0xbc, 0xbb), // type
                rgba(0x88, 0xc0, 0xd0), // function
                rgba(0xb4, 0x8e, 0xad), // builtin
                rgba(0x8f, 0xbc, 0xbb), // extend
                rgba(0xd0, 0x87, 0x70), // constant
                rgba(0xa3, 0xbe, 0x8c), // string
                rgba(0xeb, 0xcb, 0x8b), // escape
                rgba(0x61, 0x6e, 0x88), // comment
                rgba(0xd8, 0xde, 0xe9), // member
                rgba(0xeb, 0xcb, 0x8b), // header
            });

            // 7. Gruvbox Light (warm paper)
            list.append({
                QStringLiteral("gruvbox-light"),
                QStringLiteral("Gruvbox Light"),
                true,
                rgba(0xfb, 0xf1, 0xc7), // bg0
                rgba(0xf2, 0xe5, 0xbc), // bg1
                rgba(0xeb, 0xdb, 0xb2), // bg2
                rgba(0xd5, 0xc4, 0xa1), // bg3
                rgba(0xbd, 0xae, 0x93), // bg4
                rgba(0x28, 0x28, 0x28), // fg0
                rgba(0x3c, 0x38, 0x36), // fg1
                rgba(0x50, 0x49, 0x45), // fg2
                rgba(0x66, 0x5c, 0x54), // fg3
                rgba(0x7c, 0x6f, 0x64), // fg4
                rgba(0x92, 0x83, 0x74), // gray
                rgba(0x42, 0x7b, 0x58), // accent
                rgba(0x79, 0x74, 0x0e), // accentHover
                rgba(0x68, 0x9d, 0x6a), // accentPressed
                rgba(0x07, 0x66, 0x78), // info
                rgba(0x79, 0x74, 0x0e), // ok
                rgba(0xb5, 0x76, 0x14), // warn
                rgba(0xd7, 0x99, 0x21), // warnBorder
                rgba(0x9d, 0x00, 0x06), // err
                rgba(0xd5, 0xc4, 0xa1), // selectionBg
                rgba(0x28, 0x28, 0x28), // selectionFg
                rgba(0xe0, 0xd0, 0xa8), // sameWordBg
                rgba(0xfb, 0xf1, 0xc7), // gutterBg
                rgba(0xd5, 0xc4, 0xa1), // gutterSep
                rgba(0x92, 0x83, 0x74), // gutterFg
                rgba(0x3c, 0x38, 0x36), // gutterActiveFg
                rgba(0x07, 0x66, 0x78, 55), // bracketBg
                rgba(0x28, 0x28, 0x28), // bracketFg
                rgba(0xd7, 0x99, 0x21, 150), // findCurrentBg
                rgba(0x28, 0x28, 0x28), // findCurrentFg
                rgba(0xaf, 0x3a, 0x03, 55), // findMatchBg
                rgba(0x07, 0x66, 0x78, 55), // execLineBg
                rgba(0x28, 0x28, 0x28), // execLineFg
                rgba(0x9d, 0x00, 0x06), // keyword
                rgba(0xb5, 0x76, 0x14), // type
                rgba(0x07, 0x66, 0x78), // function
                rgba(0x8f, 0x3f, 0x71), // builtin
                rgba(0x42, 0x7b, 0x58), // extend
                rgba(0xaf, 0x3a, 0x03), // constant
                rgba(0x79, 0x74, 0x0e), // string
                rgba(0xaf, 0x3a, 0x03), // escape
                rgba(0x92, 0x83, 0x74), // comment
                rgba(0x50, 0x49, 0x45), // member
                rgba(0xb5, 0x76, 0x14), // header
            });

            // 8. Catppuccin Latte (cool crisp light)
            list.append({
                QStringLiteral("catppuccin-latte"),
                QStringLiteral("Catppuccin Latte"),
                true,
                rgba(0xef, 0xf1, 0xf5), // bg0
                rgba(0xe6, 0xe9, 0xef), // bg1
                rgba(0xdc, 0xe0, 0xe8), // bg2
                rgba(0xcc, 0xd0, 0xda), // bg3
                rgba(0xbc, 0xc0, 0xcc), // bg4
                rgba(0x4c, 0x4f, 0x69), // fg0
                rgba(0x4c, 0x4f, 0x69), // fg1
                rgba(0x5c, 0x5f, 0x77), // fg2
                rgba(0x6c, 0x6f, 0x85), // fg3
                rgba(0x7c, 0x7f, 0x93), // fg4
                rgba(0x8c, 0x8f, 0xa1), // gray
                rgba(0x1e, 0x66, 0xf5), // accent
                rgba(0x72, 0x87, 0xfd), // accentHover
                rgba(0x20, 0x9f, 0xb5), // accentPressed
                rgba(0x1e, 0x66, 0xf5), // info
                rgba(0x40, 0xa0, 0x2b), // ok
                rgba(0xdf, 0x8e, 0x1d), // warn
                rgba(0xfe, 0x64, 0x0b), // warnBorder
                rgba(0xd2, 0x0f, 0x39), // err
                rgba(0xcc, 0xd0, 0xda), // selectionBg
                rgba(0x4c, 0x4f, 0x69), // selectionFg
                rgba(0xd5, 0xd9, 0xe3), // sameWordBg
                rgba(0xef, 0xf1, 0xf5), // gutterBg
                rgba(0xcc, 0xd0, 0xda), // gutterSep
                rgba(0x8c, 0x8f, 0xa1), // gutterFg
                rgba(0x4c, 0x4f, 0x69), // gutterActiveFg
                rgba(0x1e, 0x66, 0xf5, 50), // bracketBg
                rgba(0x4c, 0x4f, 0x69), // bracketFg
                rgba(0xdf, 0x8e, 0x1d, 140), // findCurrentBg
                rgba(0xef, 0xf1, 0xf5), // findCurrentFg
                rgba(0xfe, 0x64, 0x0b, 55), // findMatchBg
                rgba(0x1e, 0x66, 0xf5, 50), // execLineBg
                rgba(0x4c, 0x4f, 0x69), // execLineFg
                rgba(0x88, 0x39, 0xef), // keyword
                rgba(0xdf, 0x8e, 0x1d), // type
                rgba(0x1e, 0x66, 0xf5), // function
                rgba(0xd2, 0x0f, 0x39), // builtin
                rgba(0x17, 0x92, 0x99), // extend
                rgba(0xfe, 0x64, 0x0b), // constant
                rgba(0x40, 0xa0, 0x2b), // string
                rgba(0xe6, 0x45, 0x53), // escape
                rgba(0x8c, 0x8f, 0xa1), // comment
                rgba(0x72, 0x87, 0xfd), // member
                rgba(0xdf, 0x8e, 0x1d), // header
            });

            // 9. Light+ (clean pure white)
            list.append({
                QStringLiteral("lightplus"),
                QStringLiteral("Light+"),
                true,
                rgba(0xff, 0xff, 0xff), // bg0
                rgba(0xf3, 0xf3, 0xf3), // bg1
                rgba(0xe8, 0xe8, 0xe8), // bg2
                rgba(0xd4, 0xd4, 0xd4), // bg3
                rgba(0xba, 0xba, 0xba), // bg4
                rgba(0x1e, 0x1e, 0x1e), // fg0
                rgba(0x2b, 0x2b, 0x2b), // fg1
                rgba(0x45, 0x45, 0x45), // fg2
                rgba(0x61, 0x61, 0x61), // fg3
                rgba(0x76, 0x76, 0x76), // fg4
                rgba(0x8c, 0x8c, 0x8c), // gray
                rgba(0x00, 0x7a, 0xcc), // accent
                rgba(0x00, 0x62, 0xa3), // accentHover
                rgba(0x00, 0x52, 0x8a), // accentPressed
                rgba(0x00, 0x66, 0xb8), // info
                rgba(0x16, 0x82, 0x5d), // ok
                rgba(0xbf, 0x88, 0x03), // warn
                rgba(0xd6, 0x9d, 0x00), // warnBorder
                rgba(0xcd, 0x31, 0x31), // err
                rgba(0xad, 0xd6, 0xff), // selectionBg
                rgba(0x1e, 0x1e, 0x1e), // selectionFg
                rgba(0xe2, 0xe8, 0xf0), // sameWordBg
                rgba(0xff, 0xff, 0xff), // gutterBg
                rgba(0xe0, 0xe0, 0xe0), // gutterSep
                rgba(0x8c, 0x8c, 0x8c), // gutterFg
                rgba(0x2b, 0x2b, 0x2b), // gutterActiveFg
                rgba(0x00, 0x7a, 0xcc, 45), // bracketBg
                rgba(0x1e, 0x1e, 0x1e), // bracketFg
                rgba(0xf5, 0xb8, 0x00, 160), // findCurrentBg
                rgba(0x1e, 0x1e, 0x1e), // findCurrentFg
                rgba(0xea, 0x5c, 0x00, 55), // findMatchBg
                rgba(0x00, 0x7a, 0xcc, 45), // execLineBg
                rgba(0x1e, 0x1e, 0x1e), // execLineFg
                rgba(0xaf, 0x00, 0xdb), // keyword
                rgba(0x26, 0x7f, 0x99), // type
                rgba(0x79, 0x5e, 0x26), // function
                rgba(0x00, 0x00, 0xff), // builtin
                rgba(0x00, 0x70, 0xc1), // extend
                rgba(0x09, 0x86, 0x58), // constant
                rgba(0xa3, 0x15, 0x15), // string
                rgba(0xee, 0x00, 0x00), // escape
                rgba(0x00, 0x80, 0x00), // comment
                rgba(0x00, 0x10, 0x80), // member
                rgba(0x79, 0x5e, 0x26), // header
            });

            return list;
        }

    } // namespace

    const QVector<EditorPalette>& allThemes() {
        static const QVector<EditorPalette> s_themes = buildThemes();
        return s_themes;
    }

    const EditorPalette& themeById(const QString& _id) {
        const auto& themes = allThemes();
        for (const auto& t : themes)
            if (t.id == _id) return t;
        return themes.first();
    }

    const EditorPalette& currentTheme() {
        return themeById(Settings::editorTheme());
    }

    QString styleSheet(const EditorPalette& _pal) {
        QString out = qssTemplate();
        out.replace(QLatin1String("@bg0@"), _pal.bg0.name());
        out.replace(QLatin1String("@bg1@"), _pal.bg1.name());
        out.replace(QLatin1String("@bg2@"), _pal.bg2.name());
        out.replace(QLatin1String("@bg3@"), _pal.bg3.name());
        out.replace(QLatin1String("@bg4@"), _pal.bg4.name());
        out.replace(QLatin1String("@fg0@"), _pal.fg0.name());
        out.replace(QLatin1String("@fg1@"), _pal.fg1.name());
        out.replace(QLatin1String("@fg2@"), _pal.fg2.name());
        out.replace(QLatin1String("@fg3@"), _pal.fg3.name());
        out.replace(QLatin1String("@fg4@"), _pal.fg4.name());
        out.replace(QLatin1String("@gray@"), _pal.gray.name());
        out.replace(QLatin1String("@accent@"), _pal.accent.name());
        out.replace(QLatin1String("@accentHover@"), _pal.accentHover.name());
        out.replace(QLatin1String("@accentPressed@"), _pal.accentPressed.name());
        out.replace(QLatin1String("@info@"), _pal.info.name());
        out.replace(QLatin1String("@ok@"), _pal.ok.name());
        out.replace(QLatin1String("@warn@"), _pal.warn.name());
        out.replace(QLatin1String("@warnBorder@"), _pal.warnBorder.name());
        out.replace(QLatin1String("@err@"), _pal.err.name());
        return out;
    }

} // namespace theme

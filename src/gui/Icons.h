#ifndef ASC_ICONS_H
#define ASC_ICONS_H

#include "EditorTheme.h"

#include <QColor>
#include <QHash>
#include <QIcon>
#include <QIconEngine>
#include <QPainter>
#include <QPixmap>
#include <QString>
#include <QSvgRenderer>

namespace gui::icons {

    inline QPixmap renderPixmap(const QString& _name, const QColor& _color, const QSize& _size, qreal _dpr = 1.0) {
        const int w = qMax(1, qRound(_size.width() * _dpr));
        const int h = qMax(1, qRound(_size.height() * _dpr));
        const QString key =
            QStringLiteral("%1|%2|%3x%4").arg(_name, _color.name(QColor::HexArgb)).arg(w).arg(h);
        static auto* cache = new QHash<QString, QPixmap>; // leaked: must not outlive QApplication
        if (const auto it = cache->constFind(key); it != cache->constEnd()) {
            QPixmap pm = it.value();
            pm.setDevicePixelRatio(_dpr);
            return pm;
        }

        QSvgRenderer r(QStringLiteral(":/ui/icons/%1.svg").arg(_name));
        Q_ASSERT_X(r.isValid(), "icons::renderPixmap", qPrintable(_name));
        QPixmap pm(w, h);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        r.render(&p);
        if (_color.isValid()) {
            p.setCompositionMode(QPainter::CompositionMode_SourceIn);
            p.fillRect(pm.rect(), _color);
        }
        p.end();
        cache->insert(key, pm);
        pm.setDevicePixelRatio(_dpr);
        return pm;
    }

    // ThemedIconEngine — paints SVG strokes with the live theme's foreground so icons follow dark/light switches.
    class ThemedIconEngine : public QIconEngine {
    public:
        explicit ThemedIconEngine(QString _name) : m_name(std::move(_name)) {}

        void paint(QPainter* _p, const QRect& _rect, QIcon::Mode _mode, QIcon::State) override {
            if (_rect.isEmpty()) return;
            const auto& th = theme::currentTheme();
            const QColor c = (_mode == QIcon::Disabled) ? th.gray : th.fg1;
            const qreal dpr = _p->device() ? _p->device()->devicePixelRatioF() : 1.0;
            _p->drawPixmap(_rect, renderPixmap(m_name, c, _rect.size(), dpr));
        }

        QPixmap pixmap(const QSize& _size, QIcon::Mode _mode, QIcon::State) override {
            const auto& th = theme::currentTheme();
            const QColor c = (_mode == QIcon::Disabled) ? th.gray : th.fg1;
            return renderPixmap(m_name, c, _size, 1.0);
        }

        QIconEngine* clone() const override { return new ThemedIconEngine(m_name); }

    private:
        QString m_name;
    };

    // load — SVG icon; omitting _color follows the active theme foreground dynamically.
    inline QIcon load(const QString& _name, const QColor& _color = QColor()) {
        if (!_color.isValid()) return QIcon(new ThemedIconEngine(_name));

        const QString key = _name + _color.name(QColor::HexArgb);
        static auto* cache = new QHash<QString, QIcon>; // leaked: QIcon must not outlive QApplication
        if (const auto it = cache->constFind(key); it != cache->constEnd()) return it.value();

        QIcon icon;
        for (int size : {16, 20, 24, 28, 32, 40, 48, 64})
            icon.addPixmap(renderPixmap(_name, _color, QSize(size, size), 1.0));
        cache->insert(key, icon);
        return icon;
    }

    // fileColor — theme accent per source/data extension; invalid = default text
    inline QColor fileColor(const QString& _suffix) {
        const auto& th = theme::currentTheme();
        const QString s = _suffix.toLower();
        if (s == QLatin1String("ax")) return th.ok;
        if (s == QLatin1String("axc")) return th.info;
        if (s == QLatin1String("axp")) return th.builtin;
        if (s == QLatin1String("json")) return th.warn;
        if (s == QLatin1String("md")) return th.extend;
        if (s == QLatin1String("png") || s == QLatin1String("jpg") || s == QLatin1String("jpeg") ||
            s == QLatin1String("bmp") || s == QLatin1String("gif") || s == QLatin1String("webp") ||
            s == QLatin1String("tif") || s == QLatin1String("tiff") || s == QLatin1String("ico"))
            return th.constant;
        return QColor();
    }

    // fileIcon — document glyph tinted by file type (default muted foreground)
    inline QIcon fileIcon(const QString& _suffix) {
        const QColor c = fileColor(_suffix);
        return c.isValid() ? load(QStringLiteral("file"), c) : load(QStringLiteral("file"));
    }

} // namespace gui::icons

#endif // ASC_ICONS_H

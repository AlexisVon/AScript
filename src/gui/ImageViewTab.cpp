#include "ImageViewTab.h"

#include "ImageCanvas.h"

#include <QFileInfo>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QLabel>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>

ImageViewTab::ImageViewTab(QWidget* _parent)
    : QWidget(_parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 4, 4, 4);
    lay->setSpacing(4);

    auto* bar = new QHBoxLayout;
    bar->setContentsMargins(2, 0, 2, 0);
    bar->setSpacing(4);

    m_info = new QLabel(this);
    m_info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    bar->addWidget(m_info, 1);

    auto makeBtn = [this](const QString& _text, const QString& _tip) {
        auto* btn = new QToolButton(this);
        btn->setText(_text);
        btn->setToolTip(_tip);
        btn->setAutoRaise(true);
        btn->setCursor(Qt::PointingHandCursor);
        return btn;
    };
    auto* fitBtn = makeBtn(tr("Fit"), tr("Fit to window (or double-click image)"));
    auto* oneBtn = makeBtn(QStringLiteral("1:1"), tr("Actual size (1:1)"));
    auto* reloadBtn = makeBtn(tr("Reload"), tr("Reload from disk"));
    bar->addWidget(fitBtn);
    bar->addWidget(oneBtn);
    bar->addWidget(reloadBtn);

    m_stack = new QStackedWidget(this);
    m_canvas = new ImageCanvas(m_stack);
    m_error = new QLabel(m_stack);
    m_error->setAlignment(Qt::AlignCenter);
    m_error->setWordWrap(true);
    m_error->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_stack->addWidget(m_canvas);
    m_stack->addWidget(m_error);

    m_pixel = new QLabel(this);
    m_pixel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    lay->addLayout(bar);
    lay->addWidget(m_stack, 1);
    lay->addWidget(m_pixel);

    connect(fitBtn, &QToolButton::clicked, this, [this] { m_canvas->fit_to_view(); });
    connect(oneBtn, &QToolButton::clicked, this, [this] { m_canvas->reset_zoom(); });
    connect(reloadBtn, &QToolButton::clicked, this, &ImageViewTab::reload);

    m_canvas->on_cursor = [this](int _x, int _y, QColor _color, bool _gray) {
        if (_x < 0) {
            m_pixel->clear();
            return;
        }
        if (_gray) {
            m_pixel->setText(tr("x=%1 y=%2  gray=%3").arg(_x).arg(_y).arg(_color.red()));
        } else {
            m_pixel->setText(tr("x=%1 y=%2  RGB(%3, %4, %5)  %6")
                                 .arg(_x)
                                 .arg(_y)
                                 .arg(_color.red())
                                 .arg(_color.green())
                                 .arg(_color.blue())
                                 .arg(_color.name(QColor::HexRgb).toUpper()));
        }
    };
}

bool ImageViewTab::isImageSuffix(const QString& _suffix) {
    const QString s = _suffix.toLower();
    return s == QLatin1String("png") || s == QLatin1String("jpg") || s == QLatin1String("jpeg") ||
           s == QLatin1String("bmp") || s == QLatin1String("gif") || s == QLatin1String("webp") ||
           s == QLatin1String("tif") || s == QLatin1String("tiff") || s == QLatin1String("ico") ||
           s == QLatin1String("pbm") || s == QLatin1String("pgm") || s == QLatin1String("ppm") ||
           s == QLatin1String("xbm") || s == QLatin1String("xpm");
}

bool ImageViewTab::loadFile(const QString& _path) {
    const QFileInfo fi(_path);
    if (!fi.exists() || !fi.isFile()) return false;
    m_path = _path;
    m_pixel->clear();

    QImageReader reader(_path);
    reader.setAutoTransform(true);
    const QString fmt = QString::fromLatin1(reader.format()).toUpper();
    const QImage img = reader.read();
    if (img.isNull()) {
        m_info->setText(QStringLiteral("%1  (%2)").arg(fi.fileName(), formatBytes(fi.size())));
        showError(tr("Failed to load image: %1").arg(reader.errorString()));
        return true;
    }

    const QString depth = img.isGrayscale() ? tr("Grayscale") : (img.hasAlphaChannel() ? QStringLiteral("RGBA") : QStringLiteral("RGB"));
    m_info->setText(QStringLiteral("%1  %2x%3  %4  %5")
                        .arg(fmt.isEmpty() ? fi.suffix().toUpper() : fmt)
                        .arg(img.width())
                        .arg(img.height())
                        .arg(depth, formatBytes(fi.size())));
    m_canvas->set_image(img);
    m_stack->setCurrentWidget(m_canvas);
    return true;
}

void ImageViewTab::reload() {
    if (m_path.isEmpty()) return;
    if (!loadFile(m_path)) {
        m_info->setText(QFileInfo(m_path).fileName());
        showError(tr("File not found: %1").arg(m_path));
    }
}

QString ImageViewTab::formatBytes(qint64 _bytes) {
    if (_bytes < 1024) return QStringLiteral("%1 B").arg(_bytes);
    if (_bytes < 1024 * 1024) return QStringLiteral("%1 KB").arg(_bytes / 1024.0, 0, 'f', 1);
    return QStringLiteral("%1 MB").arg(_bytes / (1024.0 * 1024.0), 0, 'f', 2);
}

void ImageViewTab::showError(const QString& _msg) {
    m_canvas->clear_image();
    m_pixel->clear();
    m_error->setText(_msg);
    m_stack->setCurrentWidget(m_error);
}

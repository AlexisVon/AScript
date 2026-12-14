#include "ViewDock.h"

#include "ImageCanvas.h"

#include <QCloseEvent>
#include <QColor>
#include <QImage>
#include <QLabel>
#include <QPlainTextEdit>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

ViewDock::ViewDock(QWidget* _parent)
    : QDockWidget(_parent) {
    setObjectName(QStringLiteral("dockView"));
    setWindowTitle(tr("View"));
    setMinimumSize(260, 180);

    auto* body = new QWidget(this);
    auto* lay = new QVBoxLayout(body);
    lay->setContentsMargins(4, 4, 4, 4);
    lay->setSpacing(4);

    m_caption = new QLabel(body);
    m_caption->setWordWrap(true);
    m_caption->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_stack = new QStackedWidget(body);
    m_canvas = new ImageCanvas(m_stack);
    m_text = new QPlainTextEdit(m_stack);
    m_text->setReadOnly(true);
    m_text->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_html = new QTextBrowser(m_stack);
    m_html->setOpenLinks(false);
    m_html->setOpenExternalLinks(false);
    m_html->setLineWrapMode(QTextEdit::WidgetWidth);
    m_html->document()->setDocumentMargin(8);
    m_message = new QLabel(m_stack);
    m_message->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_message->setWordWrap(true);
    m_message->setMargin(8);
    m_message->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_stack->addWidget(m_canvas);
    m_stack->addWidget(m_text);
    m_stack->addWidget(m_html);
    m_stack->addWidget(m_message);

    m_pixel = new QLabel(body);
    m_pixel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    lay->addWidget(m_caption);
    lay->addWidget(m_stack, 1);
    lay->addWidget(m_pixel);
    setWidget(body);

    m_canvas->on_cursor = [this](int _x, int _y, QColor _color, bool _gray) {
        if (_x < 0) {
            m_pixel->clear();
            return;
        }
        if (_gray)
            m_pixel->setText(tr("x=%1 y=%2  gray=%3").arg(_x).arg(_y).arg(_color.red()));
        else
            m_pixel->setText(tr("x=%1 y=%2  RGB(%3, %4, %5)  %6")
                                 .arg(_x)
                                 .arg(_y)
                                 .arg(_color.red())
                                 .arg(_color.green())
                                 .arg(_color.blue())
                                 .arg(_color.name(QColor::HexRgb).toUpper()));
    };
    clear_view();
}

void ViewDock::set_ref(const QString& _ref) {
    if (_ref.isEmpty()) {
        setWindowTitle(tr("View"));
        return;
    }
    const int slash = _ref.lastIndexOf(QLatin1Char('/'));
    const QString name = slash >= 0 ? _ref.mid(slash + 1) : _ref;
    setWindowTitle(tr("View: %1").arg(name.isEmpty() ? _ref : name));
}

void ViewDock::clear_view() {
    m_caption->clear();
    m_canvas->clear_image();
    m_text->clear();
    m_html->clear();
    m_pixel->clear();
    message_page(tr("No view open"));
}

void ViewDock::show_failure(const QString& _ref, const QString& _type, const QString& _error) {
    m_caption->setText(caption(_ref, _type, QVariantMap()));
    m_canvas->clear_image();
    m_text->clear();
    m_html->clear();
    m_pixel->clear();
    message_page(tr("Failed to open:\n%1").arg(_error));
}

void ViewDock::show_view(const QString& _ref, const QString& _type, const QVariantMap& _view) {
    m_caption->setText(caption(_ref, _type, _view));
    const QString kind = _view.value(QStringLiteral("kind")).toString();
    if (kind == QLatin1String("text")) {
        m_canvas->clear_image();
        m_pixel->clear();
        m_text->setPlainText(QString::fromUtf8(_view.value(QStringLiteral("data")).toByteArray()));
        m_stack->setCurrentWidget(m_text);
        return;
    }
    if (kind == QLatin1String("html")) {
        m_canvas->clear_image();
        m_pixel->clear();
        m_html->setHtml(QString::fromUtf8(_view.value(QStringLiteral("data")).toByteArray()));
        m_stack->setCurrentWidget(m_html);
        return;
    }
    if (kind != QLatin1String("image")) {
        m_canvas->clear_image();
        m_text->clear();
        m_html->clear();
        m_pixel->clear();
        message_page(tr("Unsupported view type: %1").arg(kind.isEmpty() ? QStringLiteral("?") : kind));
        return;
    }
    const QString format = _view.value(QStringLiteral("format")).toString();
    const QByteArray data = _view.value(QStringLiteral("data")).toByteArray();
    QImage image;
    if (!data.isEmpty()) {
        const QByteArray fmt = format.compare(QLatin1String("bmp"), Qt::CaseInsensitive) == 0
                                   ? QByteArrayLiteral("BMP")
                                   : QByteArrayLiteral("PNG");
        image.loadFromData(data, fmt.constData());
    }
    if (image.isNull()) {
        m_canvas->clear_image();
        m_text->clear();
        m_html->clear();
        m_pixel->clear();
        message_page(tr("Failed to decode image (format: %1, %2 bytes)")
                         .arg(format.isEmpty() ? QStringLiteral("?") : format)
                         .arg(data.size()));
        return;
    }
    m_canvas->set_image(image);
    m_pixel->clear();
    m_stack->setCurrentWidget(m_canvas);
}

void ViewDock::closeEvent(QCloseEvent* _ev) {
    emit userClosed();
    QDockWidget::closeEvent(_ev);
}

QString ViewDock::caption(const QString& _ref, const QString& _type, const QVariantMap& _view) const {
    QString text = _type.isEmpty() ? QStringLiteral("handle") : _type;
    if (!_ref.isEmpty()) text += QStringLiteral("  ") + _ref;
    if (_view.isEmpty()) return text;
    const qlonglong srcW = _view.value(QStringLiteral("srcWidth")).toLongLong();
    const qlonglong srcH = _view.value(QStringLiteral("srcHeight")).toLongLong();
    if (srcW > 0 && srcH > 0) text += QStringLiteral("  %1x%2").arg(srcW).arg(srcH);
    if (_view.value(QStringLiteral("normalized")).toBool()) text += tr("  (normalized)");
    if (_view.value(QStringLiteral("scaled")).toBool()) text += tr("  (scaled)");
    return text;
}

void ViewDock::message_page(const QString& _text) {
    m_message->setText(_text);
    m_stack->setCurrentWidget(m_message);
}

#include "ImageCanvas.h"

#include <QEvent>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QResizeEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

ImageCanvas::ImageCanvas(QWidget* _parent)
    : QGraphicsView(_parent) {
    m_scene = new QGraphicsScene(this);
    setScene(m_scene);
    m_item = m_scene->addPixmap(QPixmap());
    setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    setBackgroundBrush(QColor(30, 30, 30));
    setTransformationAnchor(AnchorUnderMouse);
    setResizeAnchor(AnchorViewCenter);
    setDragMode(ScrollHandDrag);
    setMouseTracking(true);
}

void ImageCanvas::set_image(const QImage& _image) {
    m_image = _image;
    m_item->setPixmap(QPixmap::fromImage(_image));
    m_scene->setSceneRect(m_item->boundingRect());
    m_fitted = true;
    hide_cross();
    fit();
}

void ImageCanvas::clear_image() {
    m_image = QImage();
    m_item->setPixmap(QPixmap());
    m_scene->setSceneRect(QRectF());
    m_fitted = false;
    hide_cross();
}

void ImageCanvas::fit_to_view() {
    if (m_item->pixmap().isNull()) return;
    m_fitted = true;
    fit();
}

void ImageCanvas::reset_zoom() {
    if (m_item->pixmap().isNull()) return;
    m_fitted = false;
    resetTransform();
    centerOn(m_item);
}

void ImageCanvas::wheelEvent(QWheelEvent* _ev) {
    if (m_item->pixmap().isNull() || _ev->angleDelta().y() == 0) return;
    const qreal factor = _ev->angleDelta().y() > 0 ? 1.25 : 0.8;
    const qreal next = transform().m11() * factor;
    if (next < 0.02 || next > 64) return;
    scale(factor, factor);
    m_fitted = false;
    _ev->accept();
}

void ImageCanvas::mouseDoubleClickEvent(QMouseEvent* _ev) {
    (void) _ev;
    fit_to_view();
}

void ImageCanvas::mouseMoveEvent(QMouseEvent* _ev) {
    QGraphicsView::mouseMoveEvent(_ev);
    if (m_image.isNull()) return;
    const QPointF scene = mapToScene(_ev->position().toPoint());
    const QRectF bounds = m_item->boundingRect();
    if (!bounds.contains(scene)) {
        hide_cross();
        return;
    }
    const int x = std::clamp(static_cast<int>(std::floor(scene.x())), 0, m_image.width() - 1);
    const int y = std::clamp(static_cast<int>(std::floor(scene.y())), 0, m_image.height() - 1);
    m_cursor = QPointF(x + 0.5, y + 0.5);
    m_cross = true;
    viewport()->update();
    if (on_cursor) on_cursor(x, y, m_image.pixelColor(x, y), m_image.isGrayscale());
}

void ImageCanvas::leaveEvent(QEvent* _ev) {
    QGraphicsView::leaveEvent(_ev);
    hide_cross();
}

void ImageCanvas::resizeEvent(QResizeEvent* _ev) {
    QGraphicsView::resizeEvent(_ev);
    if (m_fitted && !m_item->pixmap().isNull()) fit();
}

void ImageCanvas::drawForeground(QPainter* _p, const QRectF& _rect) {
    (void) _rect;
    if (!m_cross) return;
    const QRectF bounds = m_item->boundingRect();
    QPen pen(QColor(255, 64, 64, 210));
    pen.setWidth(1);
    pen.setCosmetic(true);
    _p->save();
    _p->setRenderHint(QPainter::Antialiasing, false);
    _p->setPen(pen);
    _p->drawLine(QLineF(bounds.left(), m_cursor.y(), bounds.right(), m_cursor.y()));
    _p->drawLine(QLineF(m_cursor.x(), bounds.top(), m_cursor.x(), bounds.bottom()));
    _p->restore();
}

void ImageCanvas::fit() {
    if (!m_item->pixmap().isNull()) fitInView(m_item, Qt::KeepAspectRatio);
}

void ImageCanvas::hide_cross() {
    if (!m_cross) return;
    m_cross = false;
    viewport()->update();
    if (on_cursor) on_cursor(-1, -1, QColor(), false);
}

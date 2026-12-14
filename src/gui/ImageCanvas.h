#ifndef AGUI_IMAGECANVAS_H
#define AGUI_IMAGECANVAS_H

#include <QColor>
#include <QGraphicsView>
#include <QImage>
#include <QPointF>

#include <functional>

class QEvent;
class QGraphicsPixmapItem;
class QGraphicsScene;
class QMouseEvent;
class QPainter;
class QResizeEvent;
class QWheelEvent;

// ImageCanvas — fit-to-window image view; wheel zooms, drag pans, double click refits.
// The crosshair follows the cursor and reports the image pixel under it.
class ImageCanvas : public QGraphicsView {
public:
    explicit ImageCanvas(QWidget* _parent = nullptr);

    void set_image(const QImage& _image);
    void clear_image();
    void fit_to_view();
    void reset_zoom();

    // on_cursor — (x, y, color, gray); x < 0 when the cursor left the image
    std::function<void(int, int, QColor, bool)> on_cursor;

protected:
    void wheelEvent(QWheelEvent* _ev) override;
    void mouseDoubleClickEvent(QMouseEvent* _ev) override;
    void mouseMoveEvent(QMouseEvent* _ev) override;
    void leaveEvent(QEvent* _ev) override;
    void resizeEvent(QResizeEvent* _ev) override;
    void drawForeground(QPainter* _p, const QRectF& _rect) override;

private:
    void fit();
    void hide_cross();

    QGraphicsScene* m_scene = nullptr;
    QGraphicsPixmapItem* m_item = nullptr;
    QImage m_image;
    QPointF m_cursor;
    bool m_fitted = false;
    bool m_cross = false;
};

#endif // AGUI_IMAGECANVAS_H

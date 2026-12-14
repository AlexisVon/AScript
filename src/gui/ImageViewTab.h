#ifndef AGUI_IMAGEVIEWTAB_H
#define AGUI_IMAGEVIEWTAB_H

#include <QString>
#include <QWidget>

class ImageCanvas;
class QLabel;
class QStackedWidget;

// ImageViewTab — read-only image viewer tab for EditorArea
class ImageViewTab : public QWidget {
    Q_OBJECT

public:
    explicit ImageViewTab(QWidget* _parent = nullptr);

    static bool isImageSuffix(const QString& _suffix);

    bool loadFile(const QString& _path);
    void reload();
    QString filePath() const { return m_path; }

private:
    static QString formatBytes(qint64 _bytes);
    void showError(const QString& _msg);

    ImageCanvas* m_canvas = nullptr;
    QStackedWidget* m_stack = nullptr;
    QLabel* m_info = nullptr;
    QLabel* m_pixel = nullptr;
    QLabel* m_error = nullptr;
    QString m_path;
};

#endif // AGUI_IMAGEVIEWTAB_H

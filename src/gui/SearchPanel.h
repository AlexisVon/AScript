#ifndef SEARCHPANEL_H
#define SEARCHPANEL_H

#include <QList>
#include <QPair>
#include <QString>
#include <QWidget>

#include <functional>

class QLabel;
class QLineEdit;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

// SearchPanel — directory / open-files content search tab inside the output dock.
class SearchPanel : public QWidget {
    Q_OBJECT

public:
    explicit SearchPanel(QWidget* _parent = nullptr);

    void setRootDir(const QString& _dir);
    void setOpenDocsProvider(std::function<QList<QPair<QString, QString>>()> _fn);
    void focusSearch(const QString& _seed = QString());
    void applySettings();

signals:
    void matchActivated(const QString& _path, int _line, int _col, int _len);

private:
    void runSearch();
    void searchText(const QString& _path, const QString& _displayPath, const QString& _text,
                    const QString& _pattern, bool _caseSensitive, bool _regex, int& _totalHits,
                    int& _totalFiles);

    QString m_rootDir;
    std::function<QList<QPair<QString, QString>>()> m_openDocs;
    QLineEdit* m_query = nullptr;
    QLineEdit* m_extFilter = nullptr;
    QToolButton* m_caseBtn = nullptr;
    QToolButton* m_regexBtn = nullptr;
    QLabel* m_summary = nullptr;
    QTreeWidget* m_results = nullptr;
};

#endif // SEARCHPANEL_H

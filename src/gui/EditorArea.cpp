#include "EditorArea.h"

#include "AsHighlighter.h"
#include "EditorTheme.h"
#include "HintProvider.h"
#include "Icons.h"
#include "ImageViewTab.h"
#include "ScriptEditor.h"
#include "Settings.h"
#include "WelcomePage.h"

#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTabBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>

namespace {
    // wrap-aware cursor position — visual row within the wrapped line (RegularParse pattern)
    void emit_cursor_pos(EditorArea* _area, QPlainTextEdit* _ed) {
        const QTextCursor c = _ed->textCursor();
        const int col = c.positionInBlock();
        const int row = c.block().layout()->lineForTextPosition(col).lineNumber() + c.block().firstLineNumber();
        emit _area->cursorPosChanged(row + 1, col + 1);
    }
} // namespace

EditorArea::EditorArea(QWidget* parent)
    : QTabWidget(parent) {
    setTabsClosable(true);
    setMovable(true);
    tabBar()->installEventFilter(this);
    connect(this, &QTabWidget::tabCloseRequested, this, [this](int _index) { closeTab(_index); });
    connect(tabBar(), &QTabBar::tabMoved, this, [this](int _from, int _to) {
        if (_from >= 0 && _from < m_docs.size() && _to >= 0 && _to < m_docs.size()) {
            m_docs.move(_from, _to);
            emit documentsChanged();
        }
    });
    // tab switch: refresh the status-bar cursor position + file tree sync
    connect(this, &QTabWidget::currentChanged, this, [this] {
        if (auto* ed = currentEditor()) emit_cursor_pos(this, ed);
        emit currentFileChanged(currentPath());
        emit documentsChanged();
    });

    // tab bar context menu: close / close others / close all
    tabBar()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tabBar(), &QTabBar::customContextMenuRequested, this, [this](const QPoint& _pos) {
        const int idx = tabBar()->tabAt(_pos);
        if (idx < 0) return;
        QMenu menu(this);
        QAction* closeAct = menu.addAction(tr("Close"));
        QAction* closeOthers = menu.addAction(tr("Close Others"));
        QAction* closeAll = menu.addAction(tr("Close All"));
        QAction* picked = menu.exec(tabBar()->mapToGlobal(_pos));
        if (picked == closeAct) {
            closeTab(idx);
        } else if (picked == closeOthers) {
            for (int i = count() - 1; i >= 0; --i) {
                if (i == idx) continue; // keep the clicked tab
                if (!closeTab(i)) break; // user cancelled a dirty doc
            }
        } else if (picked == closeAll) {
            for (int i = count() - 1; i >= 0; --i)
                if (!closeTab(i)) break;
        }
    });

    m_welcome = new WelcomePage(this);
    connect(m_welcome, &WelcomePage::newRequested, this, &EditorArea::newRequested);
    connect(m_welcome, &WelcomePage::openFileRequested, this, &EditorArea::openFileRequested);
    connect(m_welcome, &WelcomePage::openDirRequested, this, &EditorArea::openDirRequested);
    connect(m_welcome, &WelcomePage::openProjectRequested, this, &EditorArea::openProjectRequested);
    connect(m_welcome, &WelcomePage::recentRequested, this, &EditorArea::recentRequested);
    m_watcher = new QFileSystemWatcher(this);
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, [this](const QString& _path) {
        QTimer::singleShot(100, this, [this, _path] { onExternalFileChanged(_path); });
    });
    updateWelcome();
}

QList<EditorArea::OpenDoc> EditorArea::openDocuments() const {
    QList<OpenDoc> out;
    for (int i = 0; i < m_docs.size(); ++i) {
        const Doc& d = m_docs[i];
        OpenDoc doc;
        doc.title = tabText(i);
        doc.path = d.filePath.isEmpty() ? d.path : d.filePath;
        doc.dirty = d.dirty;
        doc.readOnly = qobject_cast<ScriptEditor*>(d.widget) == nullptr;
        doc.current = d.widget == currentWidget();
        out.append(doc);
    }
    return out;
}

void EditorArea::activateDocument(int _index) {
    if (_index < 0 || _index >= count()) return;
    setCurrentIndex(_index);
    if (QWidget* w = currentWidget()) w->setFocus();
}

bool EditorArea::closeTab(int _index) {
    QWidget* w = widget(_index);
    auto& doc = docOf(w);
    if (doc.dirty) {
        auto ret = QMessageBox::question(
            this, tr("Unsaved Changes"),
            tr("Save changes to %1?").arg(doc.path.isEmpty() ? tr("Untitled") : doc.path),
            QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
        if (ret == QMessageBox::Cancel) return false;
        if (ret == QMessageBox::Yes) {
            setCurrentIndex(_index);
            if (!saveCurrent()) return false;
        }
    }
    const QString closedPath = doc.path.isEmpty() ? QString() : QFileInfo(doc.path).absoluteFilePath();
    m_docs.removeAt(_index);
    delete w;
    if (!closedPath.isEmpty() && m_watcher) {
        bool stillOpen = false;
        for (const auto& d : m_docs)
            if (!d.path.isEmpty() && QFileInfo(d.path).absoluteFilePath() == closedPath) {
                stillOpen = true;
                break;
            }
        if (!stillOpen) m_watcher->removePath(closedPath);
    }
    updateWelcome();
    emit documentsChanged();
    return true;
}

ScriptEditor* EditorArea::openFile(const QString& _path) {
    for (auto& doc : m_docs) {
        if (doc.path == _path) {
            setCurrentWidget(doc.widget);
            return qobject_cast<ScriptEditor*>(doc.widget);
        }
    }
    ScriptEditor* ed = new ScriptEditor(this);
    ed->setHintProvider(m_hints);
    ed->setFilePath(_path);
    QFile f(_path);
    if (!f.open(QIODevice::ReadOnly)) {
        delete ed;
        return nullptr;
    }
    ed->setPlainText(QString::fromUtf8(f.readAll()));
    if (QFileInfo(_path).suffix() == "json")
        ed->setHighlighter(new AsJsonHighlighter(ed->document())); // JSON files: JSON colors
    m_docs.append({ed, _path, {}, false});
    addTab(ed, QFileInfo(_path).fileName());
    setTabIcon(indexOf(ed), gui::icons::fileIcon(QFileInfo(_path).suffix()));
    setTabToolTip(indexOf(ed), _path);
    connect(ed, &QPlainTextEdit::textChanged, this, [this, ed] {
        auto& doc = docOf(ed);
        doc.dirty = true;
        updateTab(ed);
    });
    connect(ed, &ScriptEditor::runRequested, this, &EditorArea::runRequested);
    connect(ed, &ScriptEditor::astRequested, this, &EditorArea::astRequested);
    connect(ed, &ScriptEditor::bcRequested, this, &EditorArea::bcRequested);
    connect(ed, &ScriptEditor::formatRequested, this, &EditorArea::formatRequested);
    connect(ed, &ScriptEditor::breakpointToggled, this,
            [this, ed](int _row) { emit breakpointToggled(docOf(ed).path, _row); });
    connect(ed, &ScriptEditor::breakpointsRelocated, this,
            [this, ed](const QMap<int, int>& _oldToNew) {
                emit breakpointsRelocated(docOf(ed).path, _oldToNew);
            });
    connect(ed, &ScriptEditor::reloadRequested, this, [this, ed] { reloadDoc(ed); });
    connect(ed, &QPlainTextEdit::cursorPositionChanged, this, [this, ed] { emit_cursor_pos(this, ed); });
    watchPath(_path);
    setCurrentWidget(ed);
    updateWelcome();
    emit documentsChanged();
    return ed;
}

bool EditorArea::openImage(const QString& _path) {
    const QString abs = QFileInfo(_path).absoluteFilePath();
    for (auto& doc : m_docs) {
        if (!doc.path.isEmpty() && QFileInfo(doc.path).absoluteFilePath() == abs) {
            setCurrentWidget(doc.widget);
            return true;
        }
    }
    auto* view = new ImageViewTab(this);
    if (!view->loadFile(_path)) {
        delete view;
        return false;
    }
    m_docs.append({view, _path, {}, false});
    const int idx = addTab(view, QFileInfo(_path).fileName());
    setTabIcon(idx, gui::icons::fileIcon(QFileInfo(_path).suffix()));
    setTabToolTip(idx, _path);
    watchPath(_path);
    setCurrentWidget(view);
    updateWelcome();
    emit documentsChanged();
    return true;
}

ScriptEditor* EditorArea::newDocument() {
    ScriptEditor* ed = new ScriptEditor(this);
    ed->setHintProvider(m_hints);
    m_docs.append({ed, QString(), {}, false});
    addTab(ed, tr("Untitled %1.axc").arg(m_untitledSeq++));
    setTabIcon(indexOf(ed), gui::icons::fileIcon(QStringLiteral("axc")));
    connect(ed, &QPlainTextEdit::textChanged, this, [this, ed] {
        auto& doc = docOf(ed);
        doc.dirty = true;
        updateTab(ed);
    });
    connect(ed, &ScriptEditor::runRequested, this, &EditorArea::runRequested);
    connect(ed, &ScriptEditor::astRequested, this, &EditorArea::astRequested);
    connect(ed, &ScriptEditor::bcRequested, this, &EditorArea::bcRequested);
    connect(ed, &ScriptEditor::formatRequested, this, &EditorArea::formatRequested);
    connect(ed, &ScriptEditor::breakpointToggled, this,
            [this, ed](int _row) { emit breakpointToggled(docOf(ed).path, _row); });
    connect(ed, &ScriptEditor::breakpointsRelocated, this,
            [this, ed](const QMap<int, int>& _oldToNew) {
                emit breakpointsRelocated(docOf(ed).path, _oldToNew);
            });
    connect(ed, &ScriptEditor::reloadRequested, this, [this, ed] { reloadDoc(ed); });
    connect(ed, &QPlainTextEdit::cursorPositionChanged, this, [this, ed] { emit_cursor_pos(this, ed); });
    setCurrentWidget(ed);
    updateWelcome();
    emit documentsChanged();
    return ed;
}

ScriptEditor* EditorArea::currentEditor() const {
    return qobject_cast<ScriptEditor*>(currentWidget()); // nullptr on read-only tabs
}

// openReadonly — read-only viewer tab (.axp structure text); reuse by title
void EditorArea::openReadonly(const QString& _title, const QString& _text, ViewKind _kind,
                              const QString& _filePath) {
    for (int i = 0; i < count(); i++) {
        if (tabText(i) == _title) {
            setCurrentIndex(i);
            return;
        }
    }
    auto* view = new QPlainTextEdit(this);
    view->setPlainText(_text);
    view->setReadOnly(true);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    view->setFont(QFont(Settings::editorFont(), Settings::editorFontSize())); // global editor font
    {
        const auto& th = theme::currentTheme();
        QPalette pal = view->palette();
        pal.setColor(QPalette::Base, th.bg0);
        pal.setColor(QPalette::Text, th.fg1);
        pal.setColor(QPalette::Highlight, th.selectionBg);
        pal.setColor(QPalette::HighlightedText, th.selectionFg);
        view->setPalette(pal);
    }
    // content-type highlighter: AST dump / bytecode disassembly / JSON / plain text
    if (_kind == Ast)
        new AsAstHighlighter(view->document());
    else if (_kind == Bc)
        new AsBcHighlighter(view->document());
    else if (_kind == Json)
        new AsJsonHighlighter(view->document());
    Doc doc;
    doc.widget = view;
    doc.filePath = _filePath;
    m_docs.append(doc);
    const int idx = addTab(view, _title);
    setTabIcon(idx, gui::icons::load(QStringLiteral("lock")));
    setTabToolTip(idx, tr("Read-only") + (_filePath.isEmpty() ? QString() : QStringLiteral(": ") + _filePath));
    setCurrentWidget(view);
    updateWelcome();
    emit documentsChanged();
}

QString EditorArea::currentPath() {
    QWidget* w = currentWidget();
    if (!w) return QString();
    const auto& doc = docOf(w);
    return doc.filePath.isEmpty() ? doc.path : doc.filePath;
}

QString EditorArea::currentTabTitle() {
    return tabText(currentIndex());
}

bool EditorArea::currentDirty() {
    QWidget* w = currentWidget();
    return w ? docOf(w).dirty : false;
}

bool EditorArea::isDirty(const QString& _path) const {
    if (_path.isEmpty()) return false;
    const QString abs = QFileInfo(_path).absoluteFilePath();
    for (const auto& d : m_docs) {
        const QString p = d.filePath.isEmpty() ? d.path : d.filePath;
        if (!p.isEmpty() && QFileInfo(p).absoluteFilePath() == abs) return d.dirty;
    }
    return false;
}

bool EditorArea::saveCurrent() {
    ScriptEditor* ed = currentEditor();
    if (!ed) return false;
    auto& doc = docOf(ed);
    if (doc.path.isEmpty()) return saveAsCurrent();
    return writeDoc(doc, ed);
}

bool EditorArea::saveAsCurrent() {
    ScriptEditor* ed = currentEditor();
    if (!ed) return false;
    auto& doc = docOf(ed);
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save As"), doc.path, tr("AScript (*.axc *.ax *.json *.txt *.md);;All Files (*)"));
    if (path.isEmpty()) return false;
    doc.path = path;
    ed->setFilePath(path);
    return writeDoc(doc, ed);
}

bool EditorArea::saveAll() {
    const int prev = currentIndex();
    bool ok = true;
    for (int i = 0; i < m_docs.size(); ++i) {
        if (!m_docs[i].dirty) continue;
        auto* ed = qobject_cast<ScriptEditor*>(m_docs[i].widget);
        if (!ed) continue;
        if (m_docs[i].path.isEmpty()) {
            setCurrentIndex(i);
            if (!saveAsCurrent()) {
                ok = false;
                break;
            }
        } else if (!writeDoc(m_docs[i], ed)) {
            ok = false;
            break;
        }
    }
    if (prev >= 0 && prev < count()) setCurrentIndex(prev);
    return ok;
}

bool EditorArea::closeCurrent() {
    const int idx = currentIndex();
    return idx >= 0 ? closeTab(idx) : false;
}

void EditorArea::setHintProvider(HintProvider* _provider) {
    m_hints = _provider;
    for (auto& doc : m_docs)
        if (auto* ed = qobject_cast<ScriptEditor*>(doc.widget)) ed->setHintProvider(_provider);
}

QList<QPair<QString, QString>> EditorArea::hintDocuments() const {
    QList<QPair<QString, QString>> out;
    for (const auto& doc : m_docs)
        if (auto* ed = qobject_cast<ScriptEditor*>(doc.widget)) out.append({doc.path, ed->toPlainText()});
    return out;
}

void EditorArea::clearExecutionLines() {
    for (auto& d : m_docs)
        if (auto* ed = qobject_cast<ScriptEditor*>(d.widget)) ed->clearExecutionLine();
}

void EditorArea::applySettings() {
    const auto& th = theme::currentTheme();
    for (auto& d : m_docs) {
        if (auto* ed = qobject_cast<ScriptEditor*>(d.widget)) {
            ed->applySettings();
        } else if (auto* view = qobject_cast<QPlainTextEdit*>(d.widget)) {
            view->setFont(QFont(Settings::editorFont(), Settings::editorFontSize()));
            QPalette pal = view->palette();
            pal.setColor(QPalette::Base, th.bg0);
            pal.setColor(QPalette::Text, th.fg1);
            pal.setColor(QPalette::Highlight, th.selectionBg);
            pal.setColor(QPalette::HighlightedText, th.selectionFg);
            view->setPalette(pal);
            if (auto* hl = view->document()->findChild<ThemedHighlighter*>()) hl->reloadTheme();
        }
    }
    if (m_welcome) m_welcome->refreshRecent();
}

void EditorArea::dismissWelcome() {
    m_welcomeDismissed = true;
    updateWelcome();
}

EditorArea::Doc& EditorArea::docOf(QWidget* _widget) {
    for (auto& doc : m_docs)
        if (doc.widget == _widget) return doc;
    static Doc s_fallback{nullptr, QString(), {}, false}; // unreachable
    return s_fallback;
}

bool EditorArea::writeDoc(Doc& _doc, ScriptEditor* _ed) {
    const QString suffix = QFileInfo(_doc.path).suffix().toLower();
    if (Settings::formatOnSave() && (suffix.isEmpty() || suffix == QLatin1String("axc")))
        _ed->formatSource();
    const QString abs = QFileInfo(_doc.path).absoluteFilePath();
    if (m_watcher && !abs.isEmpty()) m_watcher->removePath(abs);
    QFile f(_doc.path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (!abs.isEmpty()) watchPath(abs);
        QMessageBox::warning(this, tr("Save Failed"), tr("Unable to write %1").arg(_doc.path));
        return false;
    }
    f.write(_ed->toPlainText().toUtf8());
    f.close();
    _doc.dirty = false;
    _ed->hideExternalChangeBanner();
    setTabIcon(indexOf(_ed), gui::icons::fileIcon(QFileInfo(_doc.path).suffix()));
    updateTab(_ed);
    if (!abs.isEmpty())
        QTimer::singleShot(150, this, [this, abs] { watchPath(abs); });
    return true;
}

void EditorArea::reloadDoc(ScriptEditor* _ed) {
    if (!_ed) return;
    auto& doc = docOf(_ed);
    if (doc.path.isEmpty()) return;
    QFile f(doc.path);
    if (!f.open(QIODevice::ReadOnly)) return;
    const QString text = QString::fromUtf8(f.readAll());
    const QTextCursor prev = _ed->textCursor();
    const int prevBlock = prev.blockNumber();
    const int prevCol = prev.positionInBlock();
    const int vscroll = _ed->verticalScrollBar()->value();

    const bool blocked = _ed->blockSignals(true);
    _ed->setPlainText(text);
    _ed->blockSignals(blocked);
    _ed->reattachBreakpoints();
    doc.dirty = false;
    _ed->hideExternalChangeBanner();
    updateTab(_ed);

    QTextBlock target = _ed->document()->findBlockByNumber(qMin(prevBlock, qMax(0, _ed->blockCount() - 1)));
    QTextCursor restored(target);
    restored.movePosition(QTextCursor::NextCharacter, QTextCursor::MoveAnchor,
                          qMin(prevCol, target.text().size()));
    _ed->setTextCursor(restored);
    _ed->verticalScrollBar()->setValue(vscroll);
}

void EditorArea::watchPath(const QString& _path) {
    if (!m_watcher || _path.isEmpty()) return;
    const QString abs = QFileInfo(_path).absoluteFilePath();
    if (QFileInfo::exists(abs) && !m_watcher->files().contains(abs))
        m_watcher->addPath(abs);
}

void EditorArea::onExternalFileChanged(const QString& _path) {
    const QString abs = QFileInfo(_path).absoluteFilePath();
    if (!QFileInfo::exists(abs)) return;
    watchPath(abs); // re-add after atomic save (delete + rename)
    for (auto& d : m_docs) {
        if (d.path.isEmpty() || QFileInfo(d.path).absoluteFilePath() != abs) continue;
        if (auto* img = qobject_cast<ImageViewTab*>(d.widget)) {
            img->reload();
            emit fileReloaded(abs);
            continue;
        }
        auto* ed = qobject_cast<ScriptEditor*>(d.widget);
        if (!ed) continue;
        QFile f(abs);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QString diskText = QString::fromUtf8(f.readAll());
        if (diskText == ed->toPlainText()) continue;
        if (d.dirty) {
            ed->showExternalChangeBanner();
        } else {
            reloadDoc(ed);
            emit fileReloaded(abs);
        }
    }
}

void EditorArea::updateTab(QWidget* _widget) {
    auto& doc = docOf(_widget);
    int idx = indexOf(_widget);
    if (idx < 0) return;
    QString title = QFileInfo(doc.path).fileName();
    if (title.isEmpty()) title = tabText(idx);
    if (title.endsWith('*')) title.chop(1);
    if (doc.dirty) title += '*';
    const bool changed = title != tabText(idx);
    setTabText(idx, title);
    if (!doc.path.isEmpty()) setTabToolTip(idx, doc.path);
    if (changed) emit documentsChanged();
}

void EditorArea::updateWelcome() {
    const bool empty = count() == 0;
    tabBar()->setVisible(!empty);
    if (!m_welcome) return;
    const bool show = empty && !m_welcomeDismissed;
    m_welcome->setGeometry(rect());
    m_welcome->setVisible(show);
    if (show) m_welcome->raise();
}

void EditorArea::resizeEvent(QResizeEvent* _ev) {
    QTabWidget::resizeEvent(_ev);
    if (m_welcome) m_welcome->setGeometry(rect());
}

bool EditorArea::eventFilter(QObject* _obj, QEvent* _ev) {
    if (_obj == tabBar() && _ev->type() == QEvent::MouseButtonRelease) {
        auto* me = static_cast<QMouseEvent*>(_ev);
        if (me->button() == Qt::MiddleButton) {
            const int idx = tabBar()->tabAt(me->pos());
            if (idx >= 0) {
                closeTab(idx);
                return true;
            }
        }
    }
    return QTabWidget::eventFilter(_obj, _ev);
}

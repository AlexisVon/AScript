#include "ScriptEditor.h"

#include "AsHighlighter.h"
#include "EditorTheme.h"
#include "HintProvider.h"
#include "Icons.h"
#include "QtCompat.h"
#include "Settings.h"
#include "core/core.h"

#include <ascript.h>

#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QContextMenuEvent>
#include <QFocusEvent>
#include <QFont>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollBar>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextEdit>
#include <QTextFormat>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <algorithm>

namespace {
    struct BpBlockData : QTextBlockUserData {
        int origRow = 0;
        explicit BpBlockData(int _r) : origRow(_r) {}
    };
} // namespace

// LineNumberArea — gutter painted alongside the editor viewport
class LineNumberArea : public QWidget {
public:
    explicit LineNumberArea(ScriptEditor* _editor)
        : QWidget(_editor), editor(_editor) {}

    QSize sizeHint() const override {
        return {editor->lineNumberAreaWidth(), 0};
    }

protected:
    void paintEvent(QPaintEvent* _e) override {
        editor->lineNumberAreaPaintEvent(_e);
    }

    void mousePressEvent(QMouseEvent* _e) override {
        if (_e->button() == Qt::LeftButton) editor->gutterClicked(_e->pos().y());
    }

private:
    ScriptEditor* editor;
};

ScriptEditor::ScriptEditor(QWidget* parent)
    : QPlainTextEdit(parent),
      lineNumberArea(new LineNumberArea(this)),
      m_highlighter(new AsHighlighter(document())) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);

    const auto& th = theme::currentTheme();
    QPalette pal;
    pal.setColor(QPalette::Base, th.bg0);
    pal.setColor(QPalette::Text, th.fg1);
    pal.setColor(QPalette::Highlight, th.selectionBg);
    pal.setColor(QPalette::HighlightedText, th.selectionFg);
    setPalette(pal);

    // selections rebuilt on cursor/scroll: current line, same-word, brackets, find, exec line
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] { rebuildSelections(); });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { rebuildSelections(); });

    connect(this, &QPlainTextEdit::blockCountChanged, this, [this](int) {
        // digit count changed: margins AND gutter width must follow, else the
        // gutter falls behind and overlaps the text
        updateGutter();
        syncBreakpointsFromBlocks();
    });
    connect(this, &QPlainTextEdit::updateRequest, this,
            [this](const QRect& _rect, int _dy) {
                if (_dy) lineNumberArea->scroll(0, _dy);
                else lineNumberArea->update(0, _rect.y(), lineNumberArea->width(), _rect.height());
            });
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        lineNumberArea->update();
    });

    // AST view overlay: read-only, covers the viewport (right of the gutter);
    // own context menu (copy/select-all/back) instead of the Qt default one
    m_astView = new QPlainTextEdit(this);
    m_astView->setReadOnly(true);
    m_astView->setPalette(pal);
    m_astHl = new AsAstHighlighter(m_astView->document());
    // same context menu as the editor; in AST/BC mode the edit entries are disabled
    m_astView->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_astView, &QPlainTextEdit::customContextMenuRequested, this,
            [this](const QPoint& _pos) {
                execContextMenu(m_astView->viewport()->mapToGlobal(_pos));
            });
    m_astView->hide();

    // AST/BC banner: a visible way back (shortcut and context menu still work)
    m_astBar = new QWidget(this);
    m_astBar->setObjectName(QStringLiteral("astBar"));
    auto* astLay = new QHBoxLayout(m_astBar);
    astLay->setContentsMargins(8, 0, 4, 0);
    astLay->setSpacing(6);
    m_astLabel = new QLabel(tr("AST View"), m_astBar);
    m_astLabel->setObjectName(QStringLiteral("astBarLabel"));
    auto* astBack = new QToolButton(m_astBar);
    astBack->setObjectName(QStringLiteral("astBack"));
    astBack->setText(tr("Back to Source"));
    astBack->setAutoRaise(true);
    astLay->addWidget(m_astLabel);
    astLay->addStretch();
    astLay->addWidget(astBack);
    connect(astBack, &QToolButton::clicked, this, &ScriptEditor::restoreSource);
    m_astBar->hide();

    // completion — auto popup 300ms after typing pauses; IME pre-edit excluded
    // in maybeShowCompletion, Esc suppresses the popup for the next keystroke
    buildStaticItems();
    m_popup = new CompletionPopup(this);
    m_sigPopup = new QLabel(this);
    m_sigPopup->setWindowFlags(Qt::ToolTip | Qt::FramelessWindowHint);
    m_sigPopup->setFocusPolicy(Qt::NoFocus);
    m_sigPopup->setTextFormat(Qt::RichText);
    m_sigPopup->setWordWrap(true);
    m_sigPopup->setMaximumWidth(560);
    m_sigPopup->setStyleSheet(QStringLiteral(
        "QLabel { background: #282828; border: 1px solid #504945; padding: 6px 8px; }"));
    m_sigPopup->hide();
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, &ScriptEditor::hideSignatureHelp);
    m_completeTimer.setSingleShot(true);
    m_completeTimer.setInterval(Settings::completionDelay());
    connect(&m_completeTimer, &QTimer::timeout, this, &ScriptEditor::maybeShowCompletion);
    connect(this, &QPlainTextEdit::textChanged, this, [this] {
        if (m_findBar && m_findBar->isVisible()) updateFindMatches(false);
        m_sigSuppressed = false;
        updateSignatureHelp();
        if (m_suppress) {
            m_suppress = false;
            return;
        }
        hideHoverTooltip();
        m_completeTimer.start();
    });
    connect(m_popup, &CompletionPopup::insertRequested, this, [this] { insertCompletion(false); }); // click → name
    connect(this, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        updateSignatureHelp();
        // leave the call-snippet once the cursor moves off the inserted call
        if (m_snippetIdx < 0) return;
        const int pos = textCursor().position();
        if (pos < m_snippetBegin || pos > m_snippetEnd) {
            m_snippetPos.clear();
            m_snippetIdx = -1;
            return;
        }
        for (int i = 0; i < m_snippetPos.size(); ++i)
            if (pos >= m_snippetPos[i].first && pos <= m_snippetPos[i].first + m_snippetPos[i].second) {
                m_snippetIdx = i;
                break;
            }
    });
    connect(document(), &QTextDocument::contentsChange, this, [this](int _pos, int _removed, int _added) {
        // keep the snippet's absolute coordinates current while the user edits
        if (m_snippetIdx < 0) return;
        const int delta = _added - _removed;
        if (delta == 0) return;
        if (_pos + _removed <= m_snippetBegin) {
            m_snippetBegin += delta;
            m_snippetEnd += delta;
        } else if (_pos < m_snippetEnd) {
            m_snippetEnd = qMax(m_snippetBegin, m_snippetEnd + delta);
        }
        for (auto& sp : m_snippetPos) {
            if (_pos + _removed <= sp.first) sp.first += delta;
            else if (_pos < sp.first + sp.second) sp.second = qMax(0, sp.second + delta);
        }
    });

    // hover tooltip — show info for the word under the mouse
    viewport()->setMouseTracking(true);
    m_hoverTimer.setSingleShot(true);
    m_hoverTimer.setInterval(150);
    connect(&m_hoverTimer, &QTimer::timeout, this, [this] {
        if (m_hoveredWord.isEmpty()) return;
        QTextCursor c = cursorForPosition(viewport()->mapFromGlobal(QCursor::pos()));
        QString word;
        QString chainText;
        {
            const QString line = c.block().text();
            int p = c.positionInBlock();
            auto isId = [](QChar ch) { return ch.isLetterOrNumber() || ch == '_' || ch == '$'; };
            int s = p;
            while (s > 0 && isId(line[s - 1])) --s;
            int e = p;
            while (e < line.size() && isId(line[e])) ++e;
            word = line.mid(s, e - s);
            if (s > 0 && line[s - 1] == '.') {
                int chain = s - 1;
                while (chain > 0 && (isId(line[chain - 1]) || line[chain - 1] == '.')) --chain;
                chainText = line.mid(chain, s - 1 - chain);
            }
        }
        if (word != m_hoveredWord || m_hoveredWord.isEmpty()) return;

        const QFont ef(Settings::editorFont(), Settings::hoverFontSize());
        const int sz = ef.pointSize() > 0 ? ef.pointSize() : 11;
        const QString ff = ef.family();

        if (const doc::Entry* docEntry = resolveDocEntry(chainText, word, c.position())) {
            const QString html = doc::hoverHtml({docEntry}, ff, sz);
            if (!html.isEmpty()) {
                QToolTip::setFont(ef);
                QToolTip::showText(QCursor::pos(), html, this);
                return;
            }
        }

        QList<CompletionItemData> matches;
        if (!chainText.isEmpty() && m_hints) {
            for (const auto& cand : m_hints->complete(toPlainText(), m_filePath, chainText, word, c.position()))
                if (cand.name.compare(word, Qt::CaseInsensitive) == 0) matches.append(cand);
        } else {
            matches = collectMatches(word);
        }
        if (matches.isEmpty()) return;

        const QString fs = QString::number(sz) + "pt";
        const QString fsDim = QString::number(qMax(sz - 1, 8)) + "pt";

        static const char* kindLabels[] = {"extend", "define", "keyword", "builtin", "literal", "variable", "link", "import", "enum"};
        struct KindGroup {
            const char* label;
            QList<const CompletionItemData*> items;
        };
        QList<KindGroup> groups;
        for (const auto& m : matches) {
            auto it = std::find_if(groups.begin(), groups.end(),
                                   [&](const KindGroup& g) { return g.label == kindLabels[m.kind]; });
            if (it == groups.end())
                groups.append({kindLabels[m.kind], {&m}});
            else
                it->items.append(&m);
        }

        QString html = QString("<style>"
                               "body{font-family:'%1';font-size:%2}"
                               ".name{font-weight:bold;color:#83a598}"
                               ".sig{font-family:'%1',monospace;color:#ebdbb2}"
                               ".dim{color:#a89984;font-size:%3}"
                               "</style><body>")
                           .arg(ff, fs, fsDim);
        for (const auto& g : groups) {
            html += QString("<div class='name'>%1</div>").arg(g.items.first()->name.toHtmlEscaped());
            for (const auto* item : g.items) {
                if (!item->sig.isEmpty())
                    html += QString("<div class='sig'>%1</div>").arg(item->sig.toHtmlEscaped());
                if (!item->desc.isEmpty())
                    html += QString("<div class='dim'>%1</div>").arg(item->desc.toHtmlEscaped());
            }
        }
        html += "</body>";
        QToolTip::setFont(ef);
        QToolTip::showText(QCursor::pos(), html, this);
    });

    buildFindBar();
    applySettings(); // font + completion params (needs m_astView/m_completeTimer)
    lineNumberArea->update();
    lineNumberArea->setMouseTracking(true);
}

void ScriptEditor::setHighlighter(QSyntaxHighlighter* _hl) {
    delete m_highlighter;
    m_highlighter = _hl;
    m_highlighter->rehighlight();
}

void ScriptEditor::setHintProvider(HintProvider* _provider) {
    m_hints = _provider;
}

void ScriptEditor::setFilePath(const QString& _path) {
    m_filePath = _path;
}

void ScriptEditor::applySettings() {
    const QFont f(Settings::editorFont(), Settings::editorFontSize());
    setFont(f);
    m_astView->setFont(f);
    m_popup->setFont(QFont(Settings::editorFont(), Settings::completionFontSize()));
    m_popup->applyTheme();
    AXC_PLAIN_TEXT_EDIT_SET_TAB_STOP(this, AXC_FONT_METRICS_TEXT_WIDTH(fontMetrics(), QLatin1Char(' ')) * 4);
    m_completeTimer.setInterval(Settings::completionDelay());

    const auto& th = theme::currentTheme();
    QPalette pal = palette();
    pal.setColor(QPalette::Base, th.bg0);
    pal.setColor(QPalette::Text, th.fg1);
    pal.setColor(QPalette::Highlight, th.selectionBg);
    pal.setColor(QPalette::HighlightedText, th.selectionFg);
    setPalette(pal);
    m_astView->setPalette(pal);
    if (auto* hl = dynamic_cast<ThemedHighlighter*>(m_highlighter)) hl->reloadTheme();
    if (auto* hl = dynamic_cast<ThemedHighlighter*>(m_astHl)) hl->reloadTheme();
    rebuildSelections();
    updateGutter(); // font metrics changed — gutter width must follow
    if (lineNumberArea) lineNumberArea->update();
}

int ScriptEditor::lineNumberAreaWidth() const {
    int digits = 1;
    int max = std::max(1, blockCount());
    while (max >= 10) {
        max /= 10;
        ++digits;
    }
    // 12px marker column (breakpoint dot) + 6px right padding
    return 18 + AXC_FONT_METRICS_TEXT_WIDTH(fontMetrics(), QLatin1Char('9')) * digits;
}

void ScriptEditor::setBreakpoints(const QMap<int, BreakpointKind>& _rows) {
    m_breakpoints = _rows;
    attachBreakpointBlocks();
    if (lineNumberArea) lineNumberArea->update();
}

void ScriptEditor::reattachBreakpoints() {
    attachBreakpointBlocks();
    if (lineNumberArea) lineNumberArea->update();
}

void ScriptEditor::gutterClicked(int _y) {
    const QTextCursor c = cursorForPosition(QPoint(0, _y));
    emit breakpointToggled(c.blockNumber() + 1);
}

void ScriptEditor::lineNumberAreaPaintEvent(QPaintEvent* _e) {
    const auto& th = theme::currentTheme();
    QPainter painter(lineNumberArea);
    painter.fillRect(_e->rect(), th.gutterBg);
    painter.setPen(th.gutterSep);
    const int edge = lineNumberArea->width() - 1;
    painter.drawLine(edge, _e->rect().top(), edge, _e->rect().bottom());

    const int curBlock = textCursor().blockNumber();
    const int fh = fontMetrics().height();

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = static_cast<int>(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + static_cast<int>(blockBoundingRect(block).height());

    while (block.isValid() && top <= _e->rect().bottom()) {
        if (block.isVisible() && bottom >= _e->rect().top()) {
            const int row = blockNumber + 1;
            painter.setPen(blockNumber == curBlock ? th.gutterActiveFg : th.gutterFg);
            painter.drawText(0, top, lineNumberArea->width() - 6, fh, Qt::AlignRight, QString::number(row));

            const auto bp = m_breakpoints.constFind(row);
            if (bp != m_breakpoints.constEnd()) {
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing, true);
                const int cy = top + fh / 2;
                const int cx = 7;
                if (bp.value() == BreakpointKind::Disabled) {
                    painter.setPen(QPen(QColor(0x92, 0x83, 0x74), 1.4)); // gruvbox gray ring
                    painter.setBrush(Qt::NoBrush);
                    painter.drawEllipse(QPointF(cx, cy), 3.6, 3.6);
                } else if (bp.value() == BreakpointKind::Log) {
                    const QPolygonF diamond = {QPointF(cx, cy - 4.0), QPointF(cx + 4.0, cy),
                                               QPointF(cx, cy + 4.0), QPointF(cx - 4.0, cy)};
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(QColor(0x8e, 0xc0, 0x7c)); // gruvbox aqua
                    painter.drawPolygon(diamond);
                } else if (bp.value() == BreakpointKind::Conditional) {
                    painter.setPen(QPen(QColor(0xfe, 0x80, 0x19), 1.6)); // gruvbox orange ring
                    painter.setBrush(Qt::NoBrush);
                    painter.drawEllipse(QPointF(cx, cy), 3.6, 3.6);
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(QColor(0xfe, 0x80, 0x19));
                    painter.drawEllipse(QPointF(cx, cy), 1.3, 1.3);
                } else {
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(QColor(0xfb, 0x49, 0x34)); // gruvbox red
                    painter.drawEllipse(QPointF(cx, cy), 4.0, 4.0);
                }
                painter.restore();
            }

            if (row == m_execRow) {
                painter.save();
                painter.setRenderHint(QPainter::Antialiasing, true);
                const int cy = top + fh / 2;
                const QPolygonF arrow = {QPointF(3.0, cy - 4.0), QPointF(11.0, cy), QPointF(3.0, cy + 4.0)};
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(0xfa, 0xbd, 0x2f)); // gruvbox yellow
                painter.drawPolygon(arrow);
                painter.restore();
            }
        }
        block = block.next();
        top = bottom;
        bottom = top + static_cast<int>(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void ScriptEditor::resizeEvent(QResizeEvent* _e) {
    QPlainTextEdit::resizeEvent(_e);
    const QRect cr = contentsRect();
    lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
    layoutAstOverlay();
    layoutExtBanner();
    layoutFindBar();
}

void ScriptEditor::contextMenuEvent(QContextMenuEvent* _ev) {
    execContextMenu(_ev->globalPos());
}

void ScriptEditor::execContextMenu(const QPoint& _globalPos) {
    QMenu menu(this);
    const bool ro = isAstMode(); // AST view: editing entries disabled
    AXC_MENU_ADD_ACTION_SHORTCUT(menu, tr("Cut"), this, &QPlainTextEdit::cut, QKeySequence::Cut)->setEnabled(!ro);
    AXC_MENU_ADD_ACTION_SHORTCUT(menu, tr("Copy"), this, &QPlainTextEdit::copy, QKeySequence::Copy);
    AXC_MENU_ADD_ACTION_SHORTCUT(menu, tr("Paste"), this, &QPlainTextEdit::paste, QKeySequence::Paste)->setEnabled(!ro);
    menu.addSeparator();
    AXC_MENU_ADD_ACTION_SHORTCUT(menu, tr("Undo"), this, &QPlainTextEdit::undo, QKeySequence::Undo)->setEnabled(!ro);
    AXC_MENU_ADD_ACTION_SHORTCUT(menu, tr("Redo"), this, &QPlainTextEdit::redo, QKeySequence::Redo)->setEnabled(!ro);
    menu.addSeparator();
    menu.addAction(tr("Run"), this, [this] { emit runRequested(); })->setEnabled(!ro);
    menu.addAction(tr("Format"), this, [this] { emit formatRequested(); })->setEnabled(!ro);
    if (isAstMode()) {
        menu.addAction(tr("Back to Source"), this, &ScriptEditor::restoreSource);
    } else {
        menu.addAction(tr("View AST"), this, [this] { emit astRequested(); });
        menu.addAction(tr("View Bytecode"), this, [this] { emit bcRequested(); });
    }
    menu.exec(_globalPos);
}

void ScriptEditor::updateGutter() {
    // digit count changed: margins AND gutter width must follow, else the
    // gutter falls behind and overlaps the text; AST mode hides the gutter
    // (AST rows don't map to source lines)
    const int w = m_showLineNumbers ? lineNumberAreaWidth() : 0;
    setViewportMargins(w, 0, 0, 0);
    if (w == 0) {
        lineNumberArea->hide();
        return;
    }
    lineNumberArea->show();
    lineNumberArea->setGeometry(QRect(contentsRect().left(), contentsRect().top(),
                                      w, contentsRect().height()));
    lineNumberArea->update();
}

void ScriptEditor::layoutAstOverlay() {
    if (!m_astBar) return; // resize can arrive before the banner exists
    const QRect vp = viewport()->geometry();
    const int barH = m_astMode ? 26 : 0;
    m_astBar->setGeometry(vp.left(), vp.top(), vp.width(), barH);
    m_astView->setGeometry(vp.left(), vp.top() + barH, vp.width(), vp.height() - barH);
}

void ScriptEditor::showAst(const QString& _ast) {
    closeFindBar();
    delete m_astHl;
    m_astHl = new AsAstHighlighter(m_astView->document());
    if (m_astLabel) m_astLabel->setText(tr("AST View"));
    m_astView->setPlainText(_ast);
    m_astMode = true;
    m_bcMode = false;
    m_showLineNumbers = false;
    updateGutter();
    setReadOnly(true); // the underlying editor must not accept keys either
    layoutAstOverlay();
    m_astBar->show();
    m_astView->show();
    m_astView->raise();
    m_astBar->raise();
    m_astView->setFocus(); // keys land on the read-only overlay
    m_astView->moveCursor(QTextCursor::Start);
}

void ScriptEditor::showBc(const QString& _bc) {
    closeFindBar();
    delete m_astHl;
    m_astHl = new AsBcHighlighter(m_astView->document());
    if (m_astLabel) m_astLabel->setText(tr("Bytecode View"));
    m_astView->setPlainText(_bc);
    m_astMode = true;
    m_bcMode = true;
    m_showLineNumbers = false;
    updateGutter();
    setReadOnly(true);
    layoutAstOverlay();
    m_astBar->show();
    m_astView->show();
    m_astView->raise();
    m_astBar->raise();
    m_astView->setFocus();
    m_astView->moveCursor(QTextCursor::Start);
}

void ScriptEditor::restoreSource() {
    m_astMode = false;
    m_bcMode = false;
    m_showLineNumbers = true;
    updateGutter();
    m_astBar->hide();
    m_astView->hide();
    layoutAstOverlay();
    setReadOnly(false);
    setFocus();
}

void ScriptEditor::setExecutionLine(int _row) {
    m_execRow = _row;
    rebuildSelections();
    if (lineNumberArea) lineNumberArea->update();
}

void ScriptEditor::clearExecutionLine() {
    if (m_execRow < 0) return;
    m_execRow = -1;
    rebuildSelections();
    if (lineNumberArea) lineNumberArea->update();
}

void ScriptEditor::rebuildSelections() {
    const auto& th = theme::currentTheme();
    QList<QTextEdit::ExtraSelection> sel;
    const QTextCursor tc = textCursor();

    // 1. current line (vim-style) — painted first (bottom)
    QTextEdit::ExtraSelection cur;
    cur.format.setBackground(th.bg2);
    cur.format.setProperty(QTextFormat::FullWidthSelection, true);
    cur.cursor = tc;
    cur.cursor.clearSelection();
    sel.append(cur);

    // 2. same-word highlight across visible viewport lines
    auto isId = [](QChar _ch) { return _ch.isLetterOrNumber() || _ch == '_' || _ch == '$'; };
    QString word;
    int skipStart = -1, skipEnd = -1;
    if (tc.hasSelection()) {
        const QString s = tc.selectedText();
        bool allId = !s.isEmpty();
        for (QChar ch : s)
            if (!isId(ch)) {
                allId = false;
                break;
            }
        if (allId) {
            word = s;
            skipStart = tc.selectionStart();
            skipEnd = tc.selectionEnd();
        }
    } else {
        const QString line = tc.block().text();
        const int p = tc.positionInBlock();
        int s = p;
        while (s > 0 && isId(line[s - 1])) --s;
        int e = p;
        while (e < line.size() && isId(line[e])) ++e;
        if (e > s) {
            word = line.mid(s, e - s);
            skipStart = tc.block().position() + s;
            skipEnd = tc.block().position() + e;
        }
    }
    if (!word.isEmpty() && word.size() >= 2) {
        QTextBlock b = firstVisibleBlock();
        const int vpBottom = viewport()->height();
        while (b.isValid() && blockBoundingGeometry(b).translated(contentOffset()).top() <= vpBottom) {
            if (b.isVisible()) {
                const QString t = b.text();
                int idx = 0;
                while ((idx = t.indexOf(word, idx)) >= 0) {
                    const bool leftOk = idx == 0 || !isId(t[idx - 1]);
                    const bool rightOk = idx + word.size() == t.size() || !isId(t[idx + word.size()]);
                    const int absStart = b.position() + idx;
                    const int absEnd = absStart + word.size();
                    if (leftOk && rightOk && !(absStart == skipStart && absEnd == skipEnd)) {
                        QTextEdit::ExtraSelection w;
                        w.format.setBackground(th.sameWordBg);
                        w.cursor = QTextCursor(document());
                        w.cursor.setPosition(absStart);
                        w.cursor.setPosition(absEnd, QTextCursor::KeepAnchor);
                        sel.append(w);
                    }
                    idx += word.size();
                }
            }
            b = b.next();
        }
    }

    // 3. matching bracket highlight: check char before or at cursor
    if (!tc.hasSelection()) {
        auto matchPair = [](QChar _ch, QChar& _peer, int& _dir) -> bool {
            switch (_ch.unicode()) {
            case '(':
                _peer = ')';
                _dir = 1;
                return true;
            case '[':
                _peer = ']';
                _dir = 1;
                return true;
            case '{':
                _peer = '}';
                _dir = 1;
                return true;
            case ')':
                _peer = '(';
                _dir = -1;
                return true;
            case ']':
                _peer = '[';
                _dir = -1;
                return true;
            case '}':
                _peer = '{';
                _dir = -1;
                return true;
            default: return false;
            }
        };
        const QTextDocument* doc = document();
        const int pos = tc.position();
        int openPos = -1;
        QChar ch, peer;
        int dir = 0;
        if (pos > 0 && matchPair(doc->characterAt(pos - 1), peer, dir)) {
            openPos = pos - 1;
            ch = doc->characterAt(openPos);
        } else if (pos < doc->characterCount() - 1 && matchPair(doc->characterAt(pos), peer, dir)) {
            openPos = pos;
            ch = doc->characterAt(openPos);
        }
        if (openPos >= 0) {
            const int maxScan = 20000;
            const int total = doc->characterCount();
            int depth = 1;
            int found = -1;
            for (int step = 1, p = openPos + dir; step <= maxScan && p >= 0 && p < total; ++step, p += dir) {
                const QChar c = doc->characterAt(p);
                if (c == ch) ++depth;
                else if (c == peer && --depth == 0) {
                    found = p;
                    break;
                }
            }
            if (found >= 0) {
                for (int bp : {openPos, found}) {
                    QTextEdit::ExtraSelection br;
                    br.format.setBackground(th.bracketBg);
                    br.format.setForeground(th.bracketFg);
                    br.format.setFontWeight(QFont::Bold);
                    br.cursor = QTextCursor(document());
                    br.cursor.setPosition(bp);
                    br.cursor.setPosition(bp + 1, QTextCursor::KeepAnchor);
                    sel.append(br);
                }
            }
        }
    }

    // 4. inline find matches
    if (m_findBar && m_findBar->isVisible() && !m_findMatches.isEmpty()) {
        for (int i = 0; i < m_findMatches.size(); ++i) {
            const auto& m = m_findMatches[i];
            QTextEdit::ExtraSelection fm;
            if (i == m_findIndex) {
                fm.format.setBackground(th.findCurrentBg);
                fm.format.setForeground(th.findCurrentFg);
            } else {
                fm.format.setBackground(th.findMatchBg);
            }
            fm.cursor = QTextCursor(document());
            fm.cursor.setPosition(m.first);
            fm.cursor.setPosition(m.first + m.second, QTextCursor::KeepAnchor);
            sel.append(fm);
        }
    }

    // 5. paused statement — last = topmost, covers the cursor line
    if (m_execRow >= 0) {
        QTextEdit::ExtraSelection hit;
        hit.format.setBackground(th.execLineBg);
        hit.format.setForeground(th.execLineFg);
        hit.format.setProperty(QTextFormat::FullWidthSelection, true);
        hit.cursor = QTextCursor(document()->findBlockByNumber(m_execRow - 1));
        hit.cursor.clearSelection();
        sel.append(hit);
    }
    setExtraSelections(sel);
}

void ScriptEditor::gotoLine(int _row) {
    QTextCursor c(document()->findBlockByNumber(_row - 1));
    setTextCursor(c);
    centerCursor();
}

void ScriptEditor::formatSource() {
    if (m_astMode || isReadOnly()) return;
    const std::string src = toPlainText().toStdString();
    alx::bytes b(src);
    const std::string fmt = alx::script::engine::prtfmt(alx::bytes_view(b)).to_string();
    if (fmt.empty() || fmt == src) return;

    const QTextCursor prev = textCursor();
    const int prevBlock = prev.blockNumber();
    const int prevCol = prev.positionInBlock();
    const int vscroll = verticalScrollBar()->value();

    m_syncingBreakpoints = true;
    QTextCursor c = textCursor();
    c.beginEditBlock();
    c.select(QTextCursor::Document);
    c.insertText(QString::fromStdString(fmt)); // undoable, marks dirty via textChanged
    c.endEditBlock();
    attachBreakpointBlocks();
    m_syncingBreakpoints = false;

    QTextBlock target = document()->findBlockByNumber(qMin(prevBlock, blockCount() - 1));
    QTextCursor restored(target);
    restored.movePosition(QTextCursor::NextCharacter, QTextCursor::MoveAnchor,
                          qMin(prevCol, target.text().size()));
    setTextCursor(restored);
    verticalScrollBar()->setValue(vscroll);
}

void ScriptEditor::toggleComment() {
    if (m_astMode || isReadOnly()) return;
    QTextCursor c = textCursor();
    const int startPos = c.hasSelection() ? c.selectionStart() : c.position();
    const int endPos = c.hasSelection() ? c.selectionEnd() : c.position();
    QTextBlock first = document()->findBlock(startPos);
    QTextBlock last = document()->findBlock(endPos);
    if (c.hasSelection() && last.position() == endPos && last != first) last = last.previous();

    bool allCommented = true;
    int minIndent = -1;
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        int i = 0;
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t')) ++i;
        if (i < t.size()) {
            if (!t.mid(i).startsWith(QLatin1String("//"))) allCommented = false;
            if (minIndent < 0 || i < minIndent) minIndent = i;
        }
        if (b == last) break;
    }
    if (minIndent < 0) minIndent = 0;

    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        int i = 0;
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t')) ++i;
        if (allCommented) {
            if (i < t.size() && t.mid(i).startsWith(QLatin1String("//"))) {
                const int removeLen = (i + 2 < t.size() && t[i + 2] == ' ') ? 3 : 2;
                QTextCursor lineCur(b);
                lineCur.setPosition(b.position() + i);
                lineCur.setPosition(b.position() + i + removeLen, QTextCursor::KeepAnchor);
                lineCur.removeSelectedText();
            }
        } else if (i < t.size() || first == last) {
            QTextCursor lineCur(b);
            lineCur.setPosition(b.position() + qMin(minIndent, t.size()));
            lineCur.insertText(QStringLiteral("// "));
        }
        if (b == last) break;
    }
    c.endEditBlock();
}

void ScriptEditor::openFindBar(bool _withReplace) {
    if (m_astMode) return;
    if (!m_findBar) buildFindBar();
    m_replaceRow->setVisible(_withReplace);
    m_replaceToggle->setChecked(_withReplace);
    const QTextCursor tc = textCursor();
    if (tc.hasSelection()) {
        const QString sel = tc.selectedText();
        if (!sel.contains(QChar(0x2029)) && !sel.contains('\n'))
            m_findEdit->setText(sel);
    }
    m_findBar->show();
    layoutFindBar();
    m_findBar->raise();
    m_findEdit->setFocus();
    m_findEdit->selectAll();
    updateFindMatches(false);
}

void ScriptEditor::closeFindBar() {
    if (!m_findBar || !m_findBar->isVisible()) return;
    m_findBar->hide();
    m_findMatches.clear();
    m_findIndex = -1;
    rebuildSelections();
    setFocus();
}

void ScriptEditor::gotoDefinition() {
    if (m_astMode) return;
    const QString word = wordAtCursor(textCursor());
    if (!word.isEmpty()) jumpToSymbol(word);
}

void ScriptEditor::navigateBack() {
    if (m_astMode || m_navStack.isEmpty()) return;
    const auto pos = m_navStack.takeLast();
    QTextBlock b = document()->findBlockByNumber(qMin(pos.first, qMax(0, blockCount() - 1)));
    QTextCursor c(b);
    c.movePosition(QTextCursor::NextCharacter, QTextCursor::MoveAnchor, qMin(pos.second, b.text().size()));
    setTextCursor(c);
    centerCursor();
}

void ScriptEditor::showExternalChangeBanner() {
    if (!m_extBar) {
        m_extBar = new QWidget(this);
        m_extBar->setObjectName(QStringLiteral("extBar"));
        auto* lay = new QHBoxLayout(m_extBar);
        lay->setContentsMargins(10, 2, 6, 2);
        lay->setSpacing(6);
        auto* lbl = new QLabel(tr("File modified externally"), m_extBar);
        lbl->setObjectName(QStringLiteral("extBarLabel"));
        auto* reloadBtn = new QToolButton(m_extBar);
        reloadBtn->setText(tr("Reload"));
        reloadBtn->setAutoRaise(true);
        reloadBtn->setCursor(Qt::PointingHandCursor);
        auto* ignoreBtn = new QToolButton(m_extBar);
        ignoreBtn->setText(tr("Ignore"));
        ignoreBtn->setAutoRaise(true);
        ignoreBtn->setCursor(Qt::PointingHandCursor);
        lay->addWidget(lbl);
        lay->addStretch();
        lay->addWidget(reloadBtn);
        lay->addWidget(ignoreBtn);
        connect(reloadBtn, &QToolButton::clicked, this, [this] {
            hideExternalChangeBanner();
            emit reloadRequested();
        });
        connect(ignoreBtn, &QToolButton::clicked, this, &ScriptEditor::hideExternalChangeBanner);
    }
    m_extBar->show();
    layoutExtBanner();
    m_extBar->raise();
    layoutFindBar();
}

void ScriptEditor::hideExternalChangeBanner() {
    if (!m_extBar || !m_extBar->isVisible()) return;
    m_extBar->hide();
    layoutFindBar();
}

void ScriptEditor::maybeShowCompletion() {
    if (m_astMode || isReadOnly()) return;
    if (!Settings::completionEnabled()) {
        hideCompletion();
        return;
    }
    if (m_imeComposing) return; // pinyin pre-edit — no popup

    const QTextCursor c = textCursor();
    const QString line = c.block().text();
    const int pos = c.positionInBlock();

    // L3: string-argument enum completion inside a function call
    const doc::CallContext callCtx = doc::analyzeCallContext(textBeforeCursorWindow(c));
    if (callCtx.valid && callCtx.inString) {
        if (const doc::Entry* entry = resolveDocEntry(callCtx.chain, callCtx.funcName, c.position())) {
            const QList<doc::EnumOption> opts =
                doc::enumOptionsFor(*entry, callCtx.argIndex, callCtx.stringPrefix);
            if (!opts.isEmpty()) {
                QList<CompletionItemData> cands;
                for (const doc::EnumOption& opt : opts) {
                    CompletionItemData d;
                    d.name = opt.value;
                    d.desc = Settings::completionShowDesc() ? doc::shortDesc(opt.desc) : QString();
                    d.kind = CompletionItemData::Enum;
                    d.source = QStringLiteral("enum");
                    d.call = false;
                    cands.append(d);
                }
                const int listLimit = Settings::completionListLimit();
                if (listLimit > 0 && cands.size() > listLimit) cands = cands.mid(0, listLimit);
                hideHoverTooltip();
                m_popup->showAt(viewport()->mapToGlobal(cursorRect().bottomLeft()) + QPoint(0, 4), cands,
                                Settings::completionWindowItems());
                return;
            }
        }
        hideCompletion();
        return;
    }

    auto isId = [](QChar _ch) { return _ch.isLetterOrNumber() || _ch == '_' || _ch == '$'; };
    int start = pos;
    while (start > 0 && isId(line[start - 1])) --start;

    const QString fullText = toPlainText();
    if (hint::isCommentOrStringAt(fullText, c.position())) {
        hideCompletion();
        return;
    }

    // dot context — the head segment must be a declared link/import alias
    if (start > 0 && line[start - 1] == '.') {
        int chain = start - 1;
        while (chain > 0 && (isId(line[chain - 1]) || line[chain - 1] == '.')) --chain;
        const QString chainText = line.mid(chain, start - 1 - chain);
        if (!chainText.isEmpty() && m_hints) {
            QList<CompletionItemData> cands = m_hints->complete(
                fullText, m_filePath, chainText, line.mid(start, pos - start), c.position());
            if (!cands.isEmpty()) {
                if (!Settings::completionShowDesc())
                    for (auto& d : cands) d.desc.clear();
                const int listLimit = Settings::completionListLimit(); // 0 = unlimited
                if (listLimit > 0 && cands.size() > listLimit) cands = cands.mid(0, listLimit);
                hideHoverTooltip();
                m_popup->showAt(viewport()->mapToGlobal(cursorRect().bottomLeft()) + QPoint(0, 4), cands,
                                Settings::completionWindowItems());
                return;
            }
        }
        hideCompletion();
        return;
    }

    if (start == pos) {
        hideCompletion();
        return;
    } // cursor not right after an identifier

    const QString token = line.mid(start, pos - start);
    QList<CompletionItemData> cands;
    if (token.startsWith('$')) { // $ namespace is lexically isolated: defines first, then extends
        for (const auto& d : m_staticItems)
            if (d.kind == CompletionItemData::Define && d.name.startsWith(token, Qt::CaseInsensitive)) cands.append(d);
        for (const auto& d : m_staticItems)
            if (d.kind == CompletionItemData::Extend && d.name.startsWith(token, Qt::CaseInsensitive)) cands.append(d);
    } else {
        QSet<QString> added;
        for (const auto& d : m_staticItems)
            if (d.kind != CompletionItemData::Extend && d.kind != CompletionItemData::Define)
                if (d.name.startsWith(token, Qt::CaseInsensitive)) {
                    cands.append(d);
                    added.insert(d.name);
                }
        for (const auto& ls : localSymbols())
            if (!added.contains(ls.item.name) &&
                ls.item.name.startsWith(token, Qt::CaseInsensitive)) {
                cands.append(ls.item);
                added.insert(ls.item.name);
            }
    }
    if (cands.isEmpty()) {
        hideCompletion();
        return;
    }
    if (!Settings::completionShowDesc())
        for (auto& d : cands) d.desc.clear(); // single-row items
    const int listLimit = Settings::completionListLimit(); // 0 = unlimited
    if (listLimit > 0 && cands.size() > listLimit) cands = cands.mid(0, listLimit);
    hideHoverTooltip();
    m_popup->showAt(viewport()->mapToGlobal(cursorRect().bottomLeft()) + QPoint(0, 4), cands,
                    Settings::completionWindowItems());
}

void ScriptEditor::hideCompletion() {
    if (m_popup->isVisible()) m_popup->hide();
    hideHoverTooltip();
}

void ScriptEditor::insertCompletion(bool _asCall) {
    if (!m_popup->isVisible()) return;
    const CompletionItemData d = m_popup->currentData();
    QTextCursor c = textCursor();
    if (d.kind == CompletionItemData::Enum) {
        const doc::CallContext callCtx = doc::analyzeCallContext(textBeforeCursorWindow(c));
        const int prefixLen = callCtx.valid && callCtx.inString ? callCtx.stringPrefix.size() : 0;
        const int endPos = c.position();
        c.setPosition(qMax(0, endPos - prefixLen));
        c.setPosition(endPos, QTextCursor::KeepAnchor);
        hideCompletion();
        c.insertText(d.name);
        return;
    }
    const QString line = c.block().text();
    const int pos = c.positionInBlock();
    auto isId = [](QChar _ch) { return _ch.isLetterOrNumber() || _ch == '_' || _ch == '$'; };
    int start = pos;
    while (start > 0 && isId(line[start - 1])) --start;
    c.setPosition(c.block().position() + start);
    c.setPosition(c.block().position() + pos, QTextCursor::KeepAnchor);
    hideCompletion();
    // three candidate classes: functions (extend + builtin) get the call
    // snippet on Enter; keywords/literals/$defines insert the bare name
    const bool isFunc = d.call && (d.kind == CompletionItemData::Extend || d.kind == CompletionItemData::Builtin ||
                                   d.kind == CompletionItemData::Link || d.kind == CompletionItemData::Import);
    if (!_asCall || !isFunc) {
        c.insertText(d.name);
        return;
    }
    const QChar openBr = d.brackets.size() == 2 ? d.brackets[0] : QLatin1Char('(');
    const QChar closeBr = d.brackets.size() == 2 ? d.brackets[1] : QLatin1Char(')');
    if (d.params.isEmpty()) { // no-arg function / container literal form
        const QString call = d.name + openBr + closeBr;
        const int cursorAt = openBr == QLatin1Char('(') ? call.size() : d.name.size() + 1;
        const int insPos = c.selectionStart(); // insertText advances the anchor too
        c.insertText(call);
        QTextCursor cur(document());
        cur.setPosition(insPos + cursorAt);
        setTextCursor(cur);
        return;
    }
    // VSCode-style call snippet: name(p1, p2) with the first placeholder
    // selected; Tab walks the placeholders
    const QString call = d.name + openBr + d.params.join(", ") + closeBr;
    const int insPos = c.selectionStart();
    c.insertText(call);
    m_snippetPos.clear();
    int off = d.name.size() + 1;
    for (const QString& p : d.params) {
        m_snippetPos.append({insPos + off, p.size()});
        off += p.size() + 2; // ", "
    }
    m_snippetIdx = 0;
    m_snippetBegin = insPos;
    m_snippetEnd = insPos + call.size();
    QTextCursor cur(document());
    cur.setPosition(m_snippetPos[0].first);
    cur.setPosition(m_snippetPos[0].first + m_snippetPos[0].second, QTextCursor::KeepAnchor);
    setTextCursor(cur);
}

void ScriptEditor::buildStaticItems() {
    // Unified base document: keywords + literals + builtins + $defines + $extends via DocModel.
    m_staticItems.clear();
    m_baseDoc = doc::Document{};
    m_baseDoc.source = QStringLiteral("base");
    m_baseIndex.clear();
    m_builtinIndex.clear();
    const QByteArray bytes = QByteArray::fromStdString(alx::json_doc::to_string(core::document()));
    doc::parseDocumentBytes(bytes, QStringLiteral("$"), m_baseDoc);

    for (const doc::Entry& e : m_baseDoc.keywords) {
        if (e.forms.isEmpty()) {
            m_staticItems.append({e.name, {}, {}, CompletionItemData::Keyword, {}, QStringLiteral("base"), false});
            continue;
        }
        for (const doc::KeywordForm& f : e.forms)
            m_staticItems.append({e.name, f.sig, doc::shortDesc(f.desc), CompletionItemData::Keyword, {}, QStringLiteral("base"), false});
    }
    for (const doc::Entry& e : m_baseDoc.literals) {
        m_staticItems.append({e.name, e.type, doc::shortDesc(e.desc), CompletionItemData::Literal, {}, QStringLiteral("base"), false});
    }
    for (int i = 0; i < m_baseDoc.builtins.size(); ++i) {
        const doc::Entry& e = m_baseDoc.builtins[i];
        m_builtinIndex.insert(e.name.toLower(), i);
        if (e.overloads.isEmpty()) {
            m_staticItems.append({e.name, QStringLiteral("()"), {}, CompletionItemData::Builtin, {}, QStringLiteral("base"), true});
            continue;
        }
        for (const doc::Overload& ov : e.overloads) {
            QStringList params;
            for (const doc::Param& p : ov.params) params.append(p.placeholder());
            m_staticItems.append({e.name, doc::overloadParamsSig(ov, false), doc::shortDesc(ov.desc),
                                  CompletionItemData::Builtin, params, QStringLiteral("base"), true, ov.brackets});
        }
    }
    for (int i = 0; i < m_baseDoc.entries.size(); ++i) {
        const doc::Entry& e = m_baseDoc.entries[i];
        const QString name = e.displayName();
        m_baseIndex.insert(name.toLower(), i);
        if (!e.call) {
            const QString sig = e.value.isEmpty() ? QString() : QStringLiteral("= ") + e.value;
            m_staticItems.append({name, sig, doc::shortDesc(e.desc), CompletionItemData::Define, {}, QStringLiteral("base"), false});
            continue;
        }
        if (e.overloads.isEmpty()) {
            m_staticItems.append({name, QStringLiteral("()"), QString(), CompletionItemData::Extend, {}, QStringLiteral("base"), true});
            continue;
        }
        for (const doc::Overload& ov : e.overloads) {
            QStringList params;
            for (const doc::Param& p : ov.params) params.append(p.placeholder());
            m_staticItems.append({name, doc::overloadParamsSig(ov, false), doc::shortDesc(ov.desc),
                                  CompletionItemData::Extend, params, QStringLiteral("base"), true, ov.brackets});
        }
    }
}

void ScriptEditor::keyPressEvent(QKeyEvent* _ev) {
    // call-snippet placeholder walk: Tab jumps to the next parameter
    if (m_snippetIdx >= 0 && _ev->key() == Qt::Key_Tab) {
        if (++m_snippetIdx < m_snippetPos.size()) {
            const int pos = m_snippetPos[m_snippetIdx].first;
            QTextCursor cur(document());
            cur.setPosition(pos);
            cur.setPosition(pos + m_snippetPos[m_snippetIdx].second, QTextCursor::KeepAnchor);
            setTextCursor(cur);
        } else { // past the last placeholder: leave the snippet, keep the text
            QTextCursor cur = textCursor();
            if (cur.hasSelection()) {
                cur.setPosition(cur.selectionEnd());
                setTextCursor(cur);
            }
            m_snippetPos.clear();
            m_snippetIdx = -1;
        }
        return;
    }
    if (m_popup->isVisible()) {
        switch (_ev->key()) {
        case Qt::Key_Down: m_popup->setCurrentRow((m_popup->currentRow() + 1) % m_popup->count()); return;
        case Qt::Key_Up: m_popup->setCurrentRow((m_popup->currentRow() - 1 + m_popup->count()) % m_popup->count()); return;
        case Qt::Key_Tab: insertCompletion(false); return; // name only
        case Qt::Key_Enter:
        case Qt::Key_Return: insertCompletion(true); return; // name(args) snippet
        case Qt::Key_Escape:
            hideCompletion();
            m_suppress = true;
            return;
        default: break;
        }
    }
    if (m_sigPopup && m_sigPopup->isVisible() && _ev->key() == Qt::Key_Escape) {
        hideSignatureHelp();
        m_sigSuppressed = true;
        return;
    }
    // line ops — table-driven; line.cut/copy/paste default to the same keys as
    // edit.* with VSCode semantics: line op when nothing is selected, plain
    // edit otherwise
    const int seqKey = _ev->key() == Qt::Key_Enter ? Qt::Key_Return : _ev->key();
    const QKeySequence seq(int(_ev->modifiers() & ~Qt::KeypadModifier) | seqKey);
    if (Settings::shortcut("line.cut") == seq) {
        if (textCursor().hasSelection()) cut(); // plain cut over the selection
        else cutLine();
        return;
    }
    if (Settings::shortcut("line.copy") == seq) {
        if (textCursor().hasSelection()) copy();
        else copyLine();
        return;
    }
    if (Settings::shortcut("line.paste") == seq) {
        pasteLine();
        return;
    }
    if (Settings::shortcut("line.moveUp") == seq) {
        moveLines(-1);
        return;
    }
    if (Settings::shortcut("line.moveDown") == seq) {
        moveLines(1);
        return;
    }
    if (!m_astMode && !isReadOnly()) {
        if (Settings::shortcut("line.insertBelow") == seq) {
            insertLineBelow();
            return;
        }
        if (Settings::shortcut("line.insertAbove") == seq) {
            insertLineAbove();
            return;
        }
        if ((_ev->key() == Qt::Key_Return || _ev->key() == Qt::Key_Enter) &&
            (_ev->modifiers() == Qt::NoModifier || _ev->modifiers() == Qt::KeypadModifier)) {
            if (handleEnterIndent()) return;
        }
        if (handleAutoPair(_ev)) return;
    }
    QPlainTextEdit::keyPressEvent(_ev);
}

void ScriptEditor::cutLine() {
    QTextBlock b = textCursor().block();
    QString text = b.text();
    if (b.next().isValid()) text += '\n';
    QApplication::clipboard()->setText(text);
    QTextCursor del(b);
    del.movePosition(QTextCursor::StartOfBlock);
    del.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    if (b.next().isValid()) del.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor); // incl. newline
    del.removeSelectedText();
}

void ScriptEditor::copyLine() {
    QTextBlock b = textCursor().block();
    QString text = b.text();
    if (b.next().isValid()) text += '\n';
    QApplication::clipboard()->setText(text);
}

void ScriptEditor::pasteLine() {
    QTextCursor c = textCursor();
    if (c.hasSelection()) { // plain paste over the selection
        paste();
        return;
    }
    const QString clip = QApplication::clipboard()->text();
    if (!clip.endsWith('\n')) { // not a line clipboard — plain insert
        c.insertText(clip);
        return;
    }
    QTextBlock curBlock = c.block();
    int movedRow = 0;
    if (auto* d = static_cast<BpBlockData*>(curBlock.userData())) {
        movedRow = d->origRow;
        m_syncingBreakpoints = true;
        curBlock.setUserData(nullptr);
    }
    c.movePosition(QTextCursor::StartOfBlock);
    const int pos = c.position();
    c.insertText(clip);
    if (movedRow > 0) {
        c.block().setUserData(new BpBlockData(movedRow));
        m_syncingBreakpoints = false;
        syncBreakpointsFromBlocks();
    }
    QTextCursor cur(document());
    cur.setPosition(pos); // cursor → first line of the pasted block
    setTextCursor(cur);
}

void ScriptEditor::moveLines(int _dir) {
    QTextCursor c = textCursor();
    QTextBlock first = c.block(), last = first;
    if (c.hasSelection()) {
        const int s = qMin(c.selectionStart(), c.selectionEnd());
        const int e = qMax(c.selectionStart(), c.selectionEnd());
        first = document()->findBlock(s);
        last = document()->findBlock(e);
        if (last.position() == e) last = last.previous(); // selection ends at a block start
    }
    QTextBlock peer = _dir < 0 ? first.previous() : last.next();
    if (!peer.isValid()) return; // already at the edge

    // swap the group [first..last] with the adjacent single line
    QTextBlock rangeStart = _dir < 0 ? peer : first;
    QTextBlock rangeEnd = _dir < 0 ? last : peer;
    QTextCursor a(rangeStart);
    a.movePosition(QTextCursor::StartOfBlock);
    QTextCursor b(rangeEnd);
    b.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    if (rangeEnd.next().isValid()) b.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    QTextCursor range(a);
    range.setPosition(b.position(), QTextCursor::KeepAnchor);
    const QString rangeText = range.selectedText(); // T + G (up) / G + T (down)
    QTextCursor g(first);
    g.movePosition(QTextCursor::StartOfBlock);
    QTextCursor ge(last);
    ge.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
    if (last.next().isValid()) ge.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    g.setPosition(ge.position(), QTextCursor::KeepAnchor);
    const QString groupText = g.selectedText();
    // rangeText is T + G (up: peer before the group) or G + T (down); T is the
    // single peer line, so strip groupText from the opposite side
    const QString newText = _dir < 0
                                ? groupText + rangeText.left(rangeText.size() - groupText.size())
                                : rangeText.mid(groupText.size()) + groupText;
    // remember the cursor/selection rows + cols — the moved lines keep their
    // row (shifted by ±1) and column
    const int curRow = c.blockNumber(), curCol = c.positionInBlock();
    int selStartRow = -1, selStartCol = -1, selEndRow = -1, selEndCol = -1;
    if (c.hasSelection()) {
        QTextCursor s(c), e(c);
        s.setPosition(qMin(c.selectionStart(), c.selectionEnd()));
        e.setPosition(qMax(c.selectionStart(), c.selectionEnd()));
        selStartRow = s.blockNumber();
        selStartCol = s.positionInBlock();
        selEndRow = e.blockNumber();
        selEndCol = e.positionInBlock();
    }
    // capture breakpoint anchors inside [rangeStart..rangeEnd] before replacing text
    const int startNum = rangeStart.blockNumber();
    const int endNum = rangeEnd.blockNumber();
    const int peerNum = peer.blockNumber();
    QMap<int, int> remappedAnchors; // new blockNumber -> origRow
    for (int bn = startNum; bn <= endNum; ++bn) {
        const QTextBlock blk = document()->findBlockByNumber(bn);
        if (auto* d = static_cast<BpBlockData*>(blk.userData())) {
            const int dest = (bn == peerNum) ? (_dir < 0 ? endNum : startNum) : (bn + _dir);
            remappedAnchors.insert(dest, d->origRow);
        }
    }
    m_syncingBreakpoints = true;
    range.insertText(newText);
    for (int bn = startNum; bn <= endNum; ++bn) {
        QTextBlock blk = document()->findBlockByNumber(bn);
        if (!blk.isValid()) continue;
        if (remappedAnchors.contains(bn))
            blk.setUserData(new BpBlockData(remappedAnchors.value(bn)));
        else if (blk.userData())
            blk.setUserData(nullptr);
    }
    m_syncingBreakpoints = false;
    syncBreakpointsFromBlocks();
    // restore the cursor/selection after the layout settled (singleShot 0) —
    // setting it right after insertText gets overridden by pending updates
    QTimer::singleShot(0, this,
                       [this, _dir, curRow, curCol, selStartRow, selStartCol, selEndRow, selEndCol] {
                           auto blockAt = [this](int _row, int _col) {
                               QTextBlock b = document()->findBlockByNumber(_row);
                               QTextCursor bc(b);
                               bc.movePosition(QTextCursor::StartOfBlock);
                               bc.movePosition(QTextCursor::NextCharacter, QTextCursor::MoveAnchor,
                                               qMin(_col, b.text().size()));
                               return bc;
                           };
                           QTextCursor cur = blockAt(curRow + _dir, curCol);
                           if (selStartRow >= 0) {
                               const QTextCursor start = blockAt(selStartRow + _dir, selStartCol);
                               const QTextCursor end = blockAt(selEndRow + _dir, selEndCol);
                               cur.setPosition(start.position());
                               cur.setPosition(end.position(), QTextCursor::KeepAnchor);
                           }
                           setTextCursor(cur);
                           ensureCursorVisible();
                       });
}

void ScriptEditor::insertLineBelow() {
    QTextCursor c = textCursor();
    const QString line = c.block().text();
    int i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    QString indent = line.left(i);
    if (line.trimmed().endsWith('{')) indent += QStringLiteral("    ");

    c.beginEditBlock();
    c.movePosition(QTextCursor::EndOfBlock);
    c.insertText(QLatin1Char('\n') + indent);
    c.endEditBlock();
    setTextCursor(c);
    ensureCursorVisible();
}

void ScriptEditor::insertLineAbove() {
    QTextCursor c = textCursor();
    QTextBlock curBlock = c.block();
    const QString line = curBlock.text();
    int i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    const QString indent = line.left(i);

    int movedRow = 0;
    if (auto* d = static_cast<BpBlockData*>(curBlock.userData())) {
        movedRow = d->origRow;
        m_syncingBreakpoints = true;
        curBlock.setUserData(nullptr);
    }

    c.beginEditBlock();
    c.movePosition(QTextCursor::StartOfBlock);
    c.insertText(indent + QLatin1Char('\n'));
    c.endEditBlock();

    if (movedRow > 0) {
        c.block().setUserData(new BpBlockData(movedRow));
        m_syncingBreakpoints = false;
        syncBreakpointsFromBlocks();
    }

    c.movePosition(QTextCursor::Up);
    c.movePosition(QTextCursor::EndOfBlock);
    setTextCursor(c);
    ensureCursorVisible();
}

void ScriptEditor::attachBreakpointBlocks() {
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
        const int row = b.blockNumber() + 1;
        if (m_breakpoints.contains(row)) {
            if (auto* d = static_cast<BpBlockData*>(b.userData())) d->origRow = row;
            else b.setUserData(new BpBlockData(row));
        } else if (b.userData()) {
            b.setUserData(nullptr);
        }
    }
}

void ScriptEditor::syncBreakpointsFromBlocks() {
    if (m_syncingBreakpoints || m_breakpoints.isEmpty()) return;
    QMap<int, int> oldToNew;
    for (QTextBlock b = document()->begin(); b.isValid(); b = b.next()) {
        if (auto* d = static_cast<BpBlockData*>(b.userData()))
            if (!oldToNew.contains(d->origRow)) oldToNew.insert(d->origRow, b.blockNumber() + 1);
    }
    bool unchanged = oldToNew.size() == m_breakpoints.size();
    if (unchanged) {
        for (auto it = m_breakpoints.constBegin(); it != m_breakpoints.constEnd(); ++it) {
            if (oldToNew.value(it.key(), -1) != it.key()) {
                unchanged = false;
                break;
            }
        }
    }
    if (unchanged) return;

    QMap<int, BreakpointKind> next;
    for (auto it = m_breakpoints.constBegin(); it != m_breakpoints.constEnd(); ++it) {
        const auto m = oldToNew.constFind(it.key());
        if (m != oldToNew.constEnd()) next.insert(m.value(), it.value());
    }
    m_breakpoints = next;
    attachBreakpointBlocks();
    if (lineNumberArea) lineNumberArea->update();
    emit breakpointsRelocated(oldToNew);
}

void ScriptEditor::mousePressEvent(QMouseEvent* _ev) {
    hideCompletion();
    if (!m_astMode && _ev->button() == Qt::LeftButton &&
        _ev->modifiers().testFlag(Qt::ControlModifier)) {
        const QString word = wordAtCursor(cursorForPosition(_ev->pos()));
        if (!word.isEmpty() && jumpToSymbol(word)) return;
    }
    QPlainTextEdit::mousePressEvent(_ev);
}

void ScriptEditor::mouseMoveEvent(QMouseEvent* _ev) {
    QPlainTextEdit::mouseMoveEvent(_ev);
    if (m_astMode || isReadOnly()) return;

    const QString word = wordAtCursor(cursorForPosition(_ev->pos()));
    if (_ev->modifiers().testFlag(Qt::ControlModifier) && !word.isEmpty()) {
        bool hasDef = false;
        for (const auto& ls : localSymbols())
            if (ls.item.name == word) {
                hasDef = true;
                break;
            }
        viewport()->setCursor(hasDef ? Qt::PointingHandCursor : Qt::IBeamCursor);
    } else {
        viewport()->setCursor(Qt::IBeamCursor);
    }

    if (!Settings::hoverEnabled() || m_popup->isVisible()) return;
    if (word.isEmpty()) {
        if (!m_hoveredWord.isEmpty()) hideHoverTooltip();
        return;
    }
    if (word == m_hoveredWord) return;
    hideHoverTooltip();
    m_hoveredWord = word;
    m_hoverTimer.start();
}

void ScriptEditor::leaveEvent(QEvent* _ev) {
    QPlainTextEdit::leaveEvent(_ev);
    viewport()->setCursor(Qt::IBeamCursor);
    hideHoverTooltip();
}

void ScriptEditor::focusOutEvent(QFocusEvent* _ev) {
    QPlainTextEdit::focusOutEvent(_ev);
    hideCompletion();
    hideSignatureHelp();
}

void ScriptEditor::hideHoverTooltip() {
    m_hoverTimer.stop();
    m_hoveredWord.clear();
    QToolTip::hideText();
}

QList<CompletionItemData> ScriptEditor::collectMatches(const QString& _word) const {
    QList<CompletionItemData> result;
    for (const auto& d : m_staticItems)
        if (d.name.compare(_word, Qt::CaseInsensitive) == 0) result.append(d);
    if (result.isEmpty()) {
        for (const auto& ls : localSymbols())
            if (ls.item.name == _word) {
                result.append(ls.item);
                break;
            }
    }
    return result;
}

const doc::Entry* ScriptEditor::resolveDocEntry(const QString& _chain, const QString& _name, int _cursorPos) const {
    if (_name.isEmpty()) return nullptr;
    if (!_chain.isEmpty()) {
        if (!m_hints) return nullptr;
        return m_hints->resolveEntry(toPlainText(), m_filePath, _chain, _name, _cursorPos);
    }
    if (_name.startsWith(QLatin1Char('$'))) {
        const auto it = m_baseIndex.constFind(_name.toLower());
        if (it != m_baseIndex.constEnd()) return &m_baseDoc.entries[it.value()];
    } else {
        const auto it = m_builtinIndex.constFind(_name.toLower());
        if (it != m_builtinIndex.constEnd()) return &m_baseDoc.builtins[it.value()];
    }
    return nullptr;
}

QString ScriptEditor::textBeforeCursorWindow(const QTextCursor& _c, int _maxChars) const {
    const int pos = _c.position();
    const int from = qMax(0, pos - _maxChars);
    QTextCursor span(document());
    span.setPosition(from);
    span.setPosition(pos, QTextCursor::KeepAnchor);
    return span.selectedText().replace(QChar(0x2029), QLatin1Char('\n'));
}

void ScriptEditor::updateSignatureHelp() {
    if (!m_sigPopup || m_astMode || isReadOnly() || !Settings::completionEnabled() || !hasFocus()) {
        hideSignatureHelp();
        return;
    }
    const doc::CallContext ctx = doc::analyzeCallContext(textBeforeCursorWindow(textCursor()));
    if (!ctx.valid) {
        m_sigSuppressed = false;
        hideSignatureHelp();
        return;
    }
    if (m_sigSuppressed) return;
    const doc::Entry* entry = resolveDocEntry(ctx.chain, ctx.funcName, textCursor().position());
    if (!entry || !entry->call) {
        hideSignatureHelp();
        return;
    }
    const QString html = doc::signatureHelpHtml(*entry, ctx.argIndex,
                                                Settings::editorFont(), Settings::hoverFontSize());
    if (html.isEmpty()) {
        hideSignatureHelp();
        return;
    }
    m_sigPopup->setText(html);
    m_sigPopup->adjustSize();
    const QRect cr = cursorRect();
    const QPoint topGlobal = viewport()->mapToGlobal(cr.topLeft());
    const QPoint botGlobal = viewport()->mapToGlobal(cr.bottomLeft());
    QScreen* scr = AXC_GUI_APPLICATION_SCREEN_AT(topGlobal);
    const QRect avail = scr ? scr->availableGeometry()
                            : QGuiApplication::primaryScreen()->availableGeometry();
    QPoint p(topGlobal.x(), topGlobal.y() - m_sigPopup->height() - 6);
    if (p.y() < avail.top()) p.setY(botGlobal.y() + 6);
    if (p.x() + m_sigPopup->width() > avail.right()) p.setX(avail.right() - m_sigPopup->width());
    if (p.x() < avail.left()) p.setX(avail.left());
    m_sigPopup->move(p);
    m_sigPopup->show();
}

void ScriptEditor::hideSignatureHelp() {
    if (m_sigPopup && m_sigPopup->isVisible()) m_sigPopup->hide();
}

void ScriptEditor::inputMethodEvent(QInputMethodEvent* _ev) {
    m_imeComposing = !_ev->preeditString().isEmpty();
    QPlainTextEdit::inputMethodEvent(_ev);
}

bool ScriptEditor::eventFilter(QObject* _obj, QEvent* _ev) {
    if ((_obj == m_findEdit || _obj == m_replaceEdit) && _ev->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(_ev);
        if (ke->key() == Qt::Key_Escape) {
            closeFindBar();
            return true;
        }
        if (_obj == m_findEdit && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)) {
            findStep(ke->modifiers().testFlag(Qt::ShiftModifier) ? -1 : 1);
            return true;
        }
        if (_obj == m_replaceEdit && (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)) {
            replaceCurrent();
            return true;
        }
    }
    return QPlainTextEdit::eventFilter(_obj, _ev);
}

void ScriptEditor::buildFindBar() {
    m_findBar = new QFrame(this);
    m_findBar->setObjectName(QStringLiteral("findBar"));
    auto* root = new QVBoxLayout(m_findBar);
    root->setContentsMargins(6, 5, 6, 5);
    root->setSpacing(4);

    auto makeTool = [this](const QString& _tip, bool _checkable = false) {
        auto* b = new QToolButton(m_findBar);
        b->setToolTip(_tip);
        b->setCheckable(_checkable);
        b->setFixedSize(22, 22);
        b->setAutoRaise(true);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };

    auto* findRow = new QHBoxLayout;
    findRow->setContentsMargins(0, 0, 0, 0);
    findRow->setSpacing(3);

    m_replaceToggle = makeTool(tr("Toggle Replace"), true);
    m_replaceToggle->setIcon(gui::icons::load(QStringLiteral("chevron-right")));
    m_replaceToggle->setIconSize(QSize(10, 10));

    m_findEdit = new QLineEdit(m_findBar);
    m_findEdit->setPlaceholderText(tr("Find..."));
    m_findEdit->setMinimumWidth(180);
    m_findEdit->setFixedHeight(22);
    m_findEdit->installEventFilter(this);

    m_findCount = new QLabel(QStringLiteral("0/0"), m_findBar);
    m_findCount->setStyleSheet(QStringLiteral("color:#a89984;padding:0 4px;"));
    m_findCount->setMinimumWidth(36);
    m_findCount->setAlignment(Qt::AlignCenter);

    m_findCase = makeTool(tr("Match Case"), true);
    m_findCase->setText(QStringLiteral("Aa"));
    m_findRegex = makeTool(tr("Regular Expression"), true);
    m_findRegex->setText(QStringLiteral(".*"));

    auto* prevBtn = makeTool(tr("Previous (Shift+Enter)"));
    prevBtn->setIcon(gui::icons::load(QStringLiteral("chevron-up")));
    prevBtn->setIconSize(QSize(10, 10));
    auto* nextBtn = makeTool(tr("Next (Enter)"));
    nextBtn->setIcon(gui::icons::load(QStringLiteral("chevron-down")));
    nextBtn->setIconSize(QSize(10, 10));
    auto* closeBtn = makeTool(tr("Close (Esc)"));
    closeBtn->setIcon(gui::icons::load(QStringLiteral("close")));
    closeBtn->setIconSize(QSize(11, 11));

    findRow->addWidget(m_replaceToggle);
    findRow->addWidget(m_findEdit, 1);
    findRow->addWidget(m_findCount);
    findRow->addWidget(m_findCase);
    findRow->addWidget(m_findRegex);
    findRow->addWidget(prevBtn);
    findRow->addWidget(nextBtn);
    findRow->addWidget(closeBtn);
    root->addLayout(findRow);

    m_replaceRow = new QWidget(m_findBar);
    auto* repLay = new QHBoxLayout(m_replaceRow);
    repLay->setContentsMargins(25, 0, 0, 0);
    repLay->setSpacing(4);
    m_replaceEdit = new QLineEdit(m_replaceRow);
    m_replaceEdit->setPlaceholderText(tr("Replace with..."));
    m_replaceEdit->setFixedHeight(22);
    m_replaceEdit->installEventFilter(this);
    auto* repOne = new QPushButton(tr("Replace"), m_replaceRow);
    repOne->setFixedHeight(22);
    auto* repAll = new QPushButton(tr("All"), m_replaceRow);
    repAll->setFixedHeight(22);
    repLay->addWidget(m_replaceEdit, 1);
    repLay->addWidget(repOne);
    repLay->addWidget(repAll);
    m_replaceRow->hide();
    root->addWidget(m_replaceRow);

    connect(m_replaceToggle, &QToolButton::toggled, this, [this](bool _on) {
        m_replaceRow->setVisible(_on);
        m_replaceToggle->setIcon(
            gui::icons::load(_on ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right")));
        layoutFindBar();
    });
    connect(m_findEdit, &QLineEdit::textChanged, this, [this] { updateFindMatches(true); });
    connect(m_findCase, &QToolButton::toggled, this, [this] { updateFindMatches(true); });
    connect(m_findRegex, &QToolButton::toggled, this, [this] { updateFindMatches(true); });
    connect(prevBtn, &QToolButton::clicked, this, [this] { findStep(-1); });
    connect(nextBtn, &QToolButton::clicked, this, [this] { findStep(1); });
    connect(closeBtn, &QToolButton::clicked, this, &ScriptEditor::closeFindBar);
    connect(repOne, &QPushButton::clicked, this, &ScriptEditor::replaceCurrent);
    connect(repAll, &QPushButton::clicked, this, &ScriptEditor::replaceAll);

    m_findBar->hide();
}

void ScriptEditor::layoutFindBar() {
    if (!m_findBar || !m_findBar->isVisible()) return;
    m_findBar->adjustSize();
    const QRect vp = viewport()->geometry();
    const int topOff = (m_extBar && m_extBar->isVisible()) ? m_extBar->height() + 4 : 6;
    const int w = qMin(qMax(m_findBar->sizeHint().width(), 360), qMax(200, vp.width() - 16));
    const int h = m_findBar->sizeHint().height();
    m_findBar->setGeometry(vp.right() - w - 8, vp.top() + topOff, w, h);
}

void ScriptEditor::layoutExtBanner() {
    if (!m_extBar || !m_extBar->isVisible()) return;
    const QRect vp = viewport()->geometry();
    m_extBar->setGeometry(vp.left(), vp.top(), vp.width(), 28);
}

void ScriptEditor::updateFindMatches(bool _jumpToCurrent) {
    m_findMatches.clear();
    m_findIndex = -1;
    const QString pattern = m_findEdit ? m_findEdit->text() : QString();
    if (pattern.isEmpty()) {
        if (m_findCount) m_findCount->setText(QStringLiteral("0/0"));
        rebuildSelections();
        return;
    }

    const QString text = toPlainText();
    const Qt::CaseSensitivity cs = m_findCase->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
    if (m_findRegex->isChecked()) {
        QRegularExpression::PatternOptions opts = QRegularExpression::MultilineOption;
        if (cs == Qt::CaseInsensitive) opts |= QRegularExpression::CaseInsensitiveOption;
        const QRegularExpression re(pattern, opts);
        if (re.isValid()) {
            auto it = re.globalMatch(text);
            while (it.hasNext()) {
                const auto m = it.next();
                if (m.capturedLength() > 0) m_findMatches.append({m.capturedStart(), m.capturedLength()});
            }
        }
    } else {
        int pos = 0;
        while ((pos = text.indexOf(pattern, pos, cs)) >= 0) {
            m_findMatches.append({pos, pattern.size()});
            pos += pattern.size();
        }
    }

    if (!m_findMatches.isEmpty()) {
        const int curPos = textCursor().selectionStart();
        m_findIndex = 0;
        for (int i = 0; i < m_findMatches.size(); ++i) {
            if (m_findMatches[i].first >= curPos) {
                m_findIndex = i;
                break;
            }
        }
        if (_jumpToCurrent) {
            QTextCursor c(document());
            c.setPosition(m_findMatches[m_findIndex].first);
            c.setPosition(m_findMatches[m_findIndex].first + m_findMatches[m_findIndex].second,
                          QTextCursor::KeepAnchor);
            setTextCursor(c);
            centerCursor();
        }
    }
    m_findCount->setText(m_findMatches.isEmpty()
                             ? QStringLiteral("0/0")
                             : QStringLiteral("%1/%2").arg(m_findIndex + 1).arg(m_findMatches.size()));
    rebuildSelections();
}

void ScriptEditor::findStep(int _dir) {
    if (m_findMatches.isEmpty()) {
        updateFindMatches(true);
        return;
    }
    const int n = m_findMatches.size();
    m_findIndex = (m_findIndex + _dir + n) % n;
    QTextCursor c(document());
    c.setPosition(m_findMatches[m_findIndex].first);
    c.setPosition(m_findMatches[m_findIndex].first + m_findMatches[m_findIndex].second,
                  QTextCursor::KeepAnchor);
    setTextCursor(c);
    centerCursor();
    m_findCount->setText(QStringLiteral("%1/%2").arg(m_findIndex + 1).arg(n));
    rebuildSelections();
}

void ScriptEditor::replaceCurrent() {
    if (m_astMode || isReadOnly() || m_findMatches.isEmpty()) return;
    if (m_findIndex < 0 || m_findIndex >= m_findMatches.size()) m_findIndex = 0;
    const auto m = m_findMatches[m_findIndex];
    QTextCursor c(document());
    c.setPosition(m.first);
    c.setPosition(m.first + m.second, QTextCursor::KeepAnchor);
    c.insertText(m_replaceEdit->text());
    setTextCursor(c);
    updateFindMatches(true);
}

void ScriptEditor::replaceAll() {
    if (m_astMode || isReadOnly() || m_findMatches.isEmpty()) return;
    const QString rep = m_replaceEdit->text();
    QTextCursor c = textCursor();
    c.beginEditBlock();
    for (int i = m_findMatches.size() - 1; i >= 0; --i) {
        c.setPosition(m_findMatches[i].first);
        c.setPosition(m_findMatches[i].first + m_findMatches[i].second, QTextCursor::KeepAnchor);
        c.insertText(rep);
    }
    c.endEditBlock();
    updateFindMatches(false);
}

bool ScriptEditor::handleAutoPair(QKeyEvent* _ev) {
    // delete both halves of an empty pair on Backspace
    if (_ev->key() == Qt::Key_Backspace && _ev->modifiers() == Qt::NoModifier) {
        QTextCursor c = textCursor();
        if (!c.hasSelection() && c.position() > 0 && c.position() < document()->characterCount() - 1) {
            const QChar left = document()->characterAt(c.position() - 1);
            const QChar right = document()->characterAt(c.position());
            if ((left == '(' && right == ')') || (left == '[' && right == ']') ||
                (left == '{' && right == '}') || (left == '"' && right == '"') ||
                (left == '\'' && right == '\'')) {
                c.beginEditBlock();
                c.deletePreviousChar();
                c.deleteChar();
                c.endEditBlock();
                return true;
            }
        }
        return false;
    }

    const QString txt = _ev->text();
    if (txt.size() != 1) return false;
    const QChar ch = txt[0];
    QTextCursor c = textCursor();

    // typing a closing bracket/quote over the same char skips past it
    if (!c.hasSelection() && (ch == ')' || ch == ']' || ch == '}' || ch == '"' || ch == '\'')) {
        if (c.position() < document()->characterCount() - 1 && document()->characterAt(c.position()) == ch) {
            c.movePosition(QTextCursor::NextCharacter);
            setTextCursor(c);
            return true;
        }
    }

    QChar close;
    switch (ch.unicode()) {
    case '(': close = ')'; break;
    case '[': close = ']'; break;
    case '{': close = '}'; break;
    case '"': close = '"'; break;
    case '\'': close = '\''; break;
    default: return false;
    }

    if (c.hasSelection()) {
        const QString wrapped = ch + c.selectedText() + close;
        const int start = c.selectionStart();
        c.insertText(wrapped);
        c.setPosition(start + 1);
        c.setPosition(start + wrapped.size() - 1, QTextCursor::KeepAnchor);
        setTextCursor(c);
        return true;
    }
    // for quotes, avoid auto-pairing right after an identifier char (e.g. don't)
    if ((ch == '"' || ch == '\'') && c.position() > 0 &&
        document()->characterAt(c.position() - 1).isLetterOrNumber())
        return false;

    c.insertText(QString(ch) + QString(close));
    c.movePosition(QTextCursor::PreviousCharacter);
    setTextCursor(c);
    return true;
}

bool ScriptEditor::handleEnterIndent() {
    QTextCursor c = textCursor();
    if (c.hasSelection()) c.removeSelectedText();
    QTextBlock curBlock = c.block();
    const QString line = curBlock.text();
    const int col = c.positionInBlock();
    int i = 0;
    while (i < col && (line[i] == ' ' || line[i] == '\t')) ++i;
    const QString indent = line.left(i);
    const QString before = line.left(col).trimmed();
    const QString after = line.mid(col).trimmed();

    int movedRow = 0;
    if (col == 0 && !line.isEmpty()) {
        if (auto* d = static_cast<BpBlockData*>(curBlock.userData())) {
            movedRow = d->origRow;
            m_syncingBreakpoints = true;
            curBlock.setUserData(nullptr);
        }
    }

    c.beginEditBlock();
    if (before.endsWith('{') && after.startsWith('}')) {
        const QString inner = indent + QStringLiteral("    ");
        c.insertText(QLatin1Char('\n') + inner + QLatin1Char('\n') + indent);
        c.movePosition(QTextCursor::Up);
        c.movePosition(QTextCursor::EndOfBlock);
    } else if (before.endsWith('{')) {
        c.insertText(QLatin1Char('\n') + indent + QStringLiteral("    "));
    } else {
        c.insertText(QLatin1Char('\n') + indent);
    }
    c.endEditBlock();
    if (movedRow > 0) {
        c.block().setUserData(new BpBlockData(movedRow));
        m_syncingBreakpoints = false;
        syncBreakpointsFromBlocks();
    }
    setTextCursor(c);
    return true;
}

const QList<HintProvider::LocalSymbol>& ScriptEditor::localSymbols() const {
    const int rev = document()->revision();
    if (rev != m_localRev) {
        m_localSymbols = HintProvider::scanLocalSymbols(toPlainText());
        m_localRev = rev;
    }
    return m_localSymbols;
}

QString ScriptEditor::wordAtCursor(const QTextCursor& _c) const {
    const QString line = _c.block().text();
    const int p = _c.positionInBlock();
    auto isId = [](QChar ch) { return ch.isLetterOrNumber() || ch == '_' || ch == '$'; };
    int s = p;
    while (s > 0 && isId(line[s - 1])) --s;
    int e = p;
    while (e < line.size() && isId(line[e])) ++e;
    return line.mid(s, e - s);
}

bool ScriptEditor::jumpToSymbol(const QString& _word) {
    for (const auto& ls : localSymbols()) {
        if (ls.item.name == _word && ls.line > 0) {
            const QTextCursor cur = textCursor();
            const int curLine = cur.blockNumber() + 1;
            const int curCol = cur.positionInBlock();
            if (curLine == ls.line && curCol >= ls.col && curCol <= ls.col + ls.item.name.size())
                return true; // already on the symbol definition
            m_navStack.append({cur.blockNumber(), curCol});
            if (m_navStack.size() > 64) m_navStack.removeFirst();
            QTextBlock b = document()->findBlockByNumber(ls.line - 1);
            QTextCursor target(b);
            target.movePosition(QTextCursor::NextCharacter, QTextCursor::MoveAnchor,
                                qMin(ls.col, b.text().size()));
            setTextCursor(target);
            centerCursor();
            return true;
        }
    }
    return false;
}

#ifndef SCRIPTEDITOR_H
#define SCRIPTEDITOR_H

#include <QMap>
#include <QPlainTextEdit>
#include <QSyntaxHighlighter>
#include <QTimer>

#include "CompletionPopup.h"
#include "HintProvider.h"

class AsHighlighter;
class QContextMenuEvent;
class QFocusEvent;
class QFrame;
class QInputMethodEvent;
class QLabel;
class QLineEdit;
class QPaintEvent;
class QResizeEvent;
class QKeyEvent;
class QMouseEvent;
class QToolButton;

class ScriptEditor : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit ScriptEditor(QWidget* parent = nullptr);

    void setHighlighter(QSyntaxHighlighter* _hl); // takes ownership; replaces the default
    void setHintProvider(HintProvider* _provider); // link/import docs; owned by QScriptMain
    void setFilePath(const QString& _path); // module dir for hint resolution (empty = untitled)
    void applySettings(); // font/size + completion params from Settings (called on open + save)

    // line-number area: width + paint entry (canonical Qt pattern)
    int lineNumberAreaWidth() const;
    void lineNumberAreaPaintEvent(QPaintEvent* _e);

    // AST / bytecode view mode: a read-only overlay shows the dump; the editor text itself
    // never changes, so no dirty bookkeeping is needed. restoreSource() hides it.
    void showAst(const QString& _ast);
    void showBc(const QString& _bc);
    void restoreSource();
    bool isAstMode() const { return m_astMode; }
    bool isBcMode() const { return m_astMode && m_bcMode; }

    enum class BreakpointKind { Normal,
                                Conditional,
                                Log,
                                Disabled };

    // execution line highlight (1-based row); cleared on continue/finish
    void setExecutionLine(int _row);
    void clearExecutionLine();
    // breakpoint markers in the gutter; clicking a gutter row emits breakpointToggled
    void setBreakpoints(const QMap<int, BreakpointKind>& _rows);
    void reattachBreakpoints(); // re-anchor existing m_breakpoints after setPlainText reload
    void gutterClicked(int _y);
    void gotoLine(int _row); // scroll the row into view (center)
    void rebuildSelections(); // current line + highlights + breakpoint hit
    void formatSource(); // engine prtfmt preserving cursor & scroll
    void toggleComment(); // Ctrl+/ line comment toggle
    void openFindBar(bool _withReplace = false);
    void closeFindBar();
    void gotoDefinition(); // F12 / Ctrl+Click: jump to local def/var
    void navigateBack(); // Alt+Left: return to previous jump location
    void showExternalChangeBanner();
    void hideExternalChangeBanner();

signals:
    void runRequested(); // "Run" in the context menu
    void astRequested(); // "View AST" / "Back to Source" in the context menu
    void bcRequested(); // "View Bytecode" / "Back to Source" in the context menu
    void formatRequested(); // "Format" — engine prtfmt on the doc text
    void breakpointToggled(int _row); // gutter click, 1-based row
    void breakpointsRelocated(const QMap<int, int>& _oldToNew); // line edits shifted/removed rows
    void reloadRequested(); // user clicked reload on the external-change banner

protected:
    void resizeEvent(QResizeEvent* _e) override;
    void contextMenuEvent(QContextMenuEvent* _ev) override;
    void keyPressEvent(QKeyEvent* _ev) override; // forwards Up/Down/Enter/Esc to the popup
    void mousePressEvent(QMouseEvent* _ev) override; // any click closes the popup
    void mouseMoveEvent(QMouseEvent* _ev) override; // hover tooltip
    void leaveEvent(QEvent* _ev) override; // hide hover tooltip
    void focusOutEvent(QFocusEvent* _ev) override; // hide popups
    void inputMethodEvent(QInputMethodEvent* _ev) override; // track IME pre-edit state
    bool eventFilter(QObject* _obj, QEvent* _ev) override;

private:
    void execContextMenu(const QPoint& _globalPos); // shared by editor + AST overlay
    void updateGutter(); // show/hide + size the line number gutter (hidden in AST mode)
    void layoutAstOverlay(); // AST banner + dump geometry
    void layoutExtBanner(); // external-change banner geometry
    void buildFindBar();
    void layoutFindBar();
    void updateFindMatches(bool _jumpToCurrent = false);
    void findStep(int _dir);
    void replaceCurrent();
    void replaceAll();
    bool handleAutoPair(QKeyEvent* _ev);
    bool handleEnterIndent();
    const QList<HintProvider::LocalSymbol>& localSymbols() const;
    QString wordAtCursor(const QTextCursor& _c) const;
    bool jumpToSymbol(const QString& _word);

    // completion — auto popup on typing (debounce + params from Settings)
    void maybeShowCompletion();
    void hideCompletion();
    void insertCompletion(bool _asCall); // Tab → name; Enter → "name(p1, p2)" snippet
    void buildStaticItems(); // extend + define from core::document() + keyword tables

    // hover tooltip & signature help — unified on DocModel
    void hideHoverTooltip();
    QList<CompletionItemData> collectMatches(const QString& _word) const;
    const doc::Entry* resolveDocEntry(const QString& _chain, const QString& _name, int _cursorPos = -1) const;
    QString textBeforeCursorWindow(const QTextCursor& _c, int _maxChars = 2000) const;
    void updateSignatureHelp();
    void hideSignatureHelp();

    // line ops (VSCode semantics, shortcut table-driven)
    void cutLine(); // no selection → whole line to clipboard + delete
    void copyLine(); // no selection → whole line to clipboard
    void pasteLine(); // line clipboard → insert above the current line
    void moveLines(int _dir); // ±1: move the block group past the adjacent line
    void insertLineBelow(); // Ctrl+Enter: new indented line below current line
    void insertLineAbove(); // Ctrl+Shift+Enter: new indented line above current line
    void attachBreakpointBlocks(); // anchor m_breakpoints onto QTextBlocks via userData
    void syncBreakpointsFromBlocks(); // detect shifted/deleted breakpoint blocks after edits

    QWidget* lineNumberArea;
    QSyntaxHighlighter* m_highlighter; // owned; default AsHighlighter, swappable
    QPlainTextEdit* m_astView; // read-only overlay in AST mode
    QWidget* m_astBar = nullptr; // "AST / Bytecode View / Back to Source" banner above the dump
    QLabel* m_astLabel = nullptr;
    QSyntaxHighlighter* m_astHl = nullptr;
    CompletionPopup* m_popup = nullptr;
    QLabel* m_sigPopup = nullptr; // call-tip popup above cursor
    bool m_sigSuppressed = false; // Esc hides signature help until context changes
    QTimer m_completeTimer; // 300ms single-shot debounce
    QList<CompletionItemData> m_staticItems; // extend/define/keyword/builtin/literal candidates
    doc::Document m_baseDoc; // parsed core::document() shared by hover / signature help / enum completion
    QHash<QString, int> m_baseIndex; // lowercase "$name" -> index in m_baseDoc.entries
    QHash<QString, int> m_builtinIndex; // lowercase "name" -> index in m_baseDoc.builtins
    HintProvider* m_hints = nullptr;
    QString m_filePath; // current document path; empty = untitled
    // user-level candidates (user defs, variables, custom word lists) are a
    // reserved extension point — not implemented yet, see CompletionItemData::Variable
    bool m_suppress = false; // Esc — skip the next popup
    bool m_imeComposing = false; // true while the input method pre-edits (pinyin)
    QList<QPair<int, int>> m_snippetPos; // call-snippet placeholder (pos, len) — Tab walks them
    int m_snippetIdx = -1; // current placeholder, -1 = no active snippet
    int m_snippetBegin = 0; // inserted call span, kept current by contentsChange
    int m_snippetEnd = 0;
    bool m_astMode = false;
    bool m_bcMode = false;
    bool m_showLineNumbers = true; // AST lines don't map to source rows — hide the gutter
    int m_execRow = -1; // paused execution row, -1 = none
    QMap<int, BreakpointKind> m_breakpoints; // rows with a marker
    bool m_syncingBreakpoints = false; // guard against re-entrant blockCountChanged sync

    // hover tooltip state
    QString m_hoveredWord; // last word the mouse rested on
    QTimer m_hoverTimer; // debounce before showing the tooltip

    // inline find / replace bar
    QFrame* m_findBar = nullptr;
    QLineEdit* m_findEdit = nullptr;
    QLabel* m_findCount = nullptr;
    QToolButton* m_findCase = nullptr;
    QToolButton* m_findRegex = nullptr;
    QToolButton* m_replaceToggle = nullptr;
    QWidget* m_replaceRow = nullptr;
    QLineEdit* m_replaceEdit = nullptr;
    QList<QPair<int, int>> m_findMatches; // (start, length)
    int m_findIndex = -1;

    // local symbol cache (rebuilt lazily on document revision change)
    mutable QList<HintProvider::LocalSymbol> m_localSymbols;
    mutable int m_localRev = -1;
    QList<QPair<int, int>> m_navStack; // (blockNumber, col) for Alt+Left
    QWidget* m_extBar = nullptr; // inline external-change notification banner
};
#endif // SCRIPTEDITOR_H

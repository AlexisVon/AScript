#include "AsHighlighter.h"

#include "EditorTheme.h"
#include "HintLexer.h"
#include "core/core.h"

#include <QFont>

namespace {

    QTextCharFormat makeFormat(const QColor& _color, bool _bold = false, bool _italic = false) {
        QTextCharFormat f;
        f.setForeground(_color);
        if (_bold) f.setFontWeight(QFont::Bold);
        if (_italic) f.setFontItalic(true);
        return f;
    }

    QSet<QString> keySet(const alx::json_object& _doc, const char* _section) {
        QSet<QString> out;
        if (!_doc.contain(_section)) return out;
        const auto& map = _doc.value(_section).to<alx::json_object>();
        for (auto it = map.begin(); it != map.end(); ++it)
            out.insert(QString::fromStdString(it.key()));
        return out;
    }

    bool isHexChar(QChar _c) {
        const ushort u = _c.unicode();
        return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
    }

} // namespace

AsHighlighter::AsHighlighter(QTextDocument* _parent)
    : ThemedHighlighter(_parent) {
    // Word lists sourced from res/core/*.json via core::document() (single source of truth).
    const alx::json_object& doc = core::document();
    const QSet<QString> allKw = keySet(doc, "keywords");
    const QSet<QString> allBi = keySet(doc, "builtins");
    // Type names appear in both keywords (declarations) and builtins (conversions).
    m_types = allKw;
    m_types.intersect(allBi);
    m_keywords = allKw;
    m_keywords.subtract(m_types);
    m_builtins = allBi;
    m_builtins.subtract(m_types);
    m_literals = keySet(doc, "literals");
    m_defines = keySet(doc, "defines");
    rebuildFormats();
}

void AsHighlighter::reloadTheme() {
    rebuildFormats();
    rehighlight();
}

void AsHighlighter::highlightBlock(const QString& _text) {
    const int prev = previousBlockState();
    const auto initState = (prev == static_cast<int>(hint::BlockState::InBlockComment))
                               ? hint::BlockState::InBlockComment
                           : (prev == static_cast<int>(hint::BlockState::InRawString))
                               ? hint::BlockState::InRawString
                               : hint::BlockState::Normal;

    const hint::LineLexResult lex = hint::tokenizeLine(_text, initState);
    setCurrentBlockState(static_cast<int>(lex.endState));

    const auto& toks = lex.tokens;
    const int n = toks.size();
    for (int i = 0; i < n; ++i) {
        const hint::Token& tok = toks[i];
        switch (tok.kind) {
        case hint::TokenKind::Comment:
            setFormat(tok.offset, tok.length, m_fmtComment);
            break;

        case hint::TokenKind::Number:
            setFormat(tok.offset, tok.length, m_fmtConstant);
            break;

        case hint::TokenKind::String: {
            setFormat(tok.offset, tok.length, m_fmtString);
            if (tok.quote != QLatin1Char('`')) {
                const int end = tok.end() - (tok.unterminated ? 0 : 1);
                for (int p = tok.offset + 1; p + 1 < end; ++p) {
                    if (_text[p] != QLatin1Char('\\')) continue;
                    int len = 2;
                    if (_text[p + 1] == QLatin1Char('x') && p + 3 < end &&
                        isHexChar(_text[p + 2]) && isHexChar(_text[p + 3])) {
                        len = 4;
                    }
                    setFormat(p, len, m_fmtEscape);
                    p += len - 1;
                }
            }
            break;
        }

        case hint::TokenKind::Extend: {
            const QString name = _text.mid(tok.offset + 1, tok.length - 1);
            setFormat(tok.offset, tok.length,
                      m_defines.contains(name) ? m_fmtConstant : m_fmtExtend);
            break;
        }

        case hint::TokenKind::Ident: {
            const QString word = _text.mid(tok.offset, tok.length);
            const bool afterDot = (i > 0 && toks[i - 1].kind == hint::TokenKind::Dot);
            const bool afterDef = (i > 0 && toks[i - 1].kind == hint::TokenKind::Ident &&
                                   toks[i - 1].view(_text) == QStringView(u"def"));
            const bool beforeLParen = (i + 1 < n && toks[i + 1].kind == hint::TokenKind::LParen);

            if (afterDef) {
                setFormat(tok.offset, tok.length, m_fmtFuncDef);
            } else if (afterDot) {
                setFormat(tok.offset, tok.length, beforeLParen ? m_fmtFuncCall : m_fmtMember);
            } else if (m_keywords.contains(word)) {
                setFormat(tok.offset, tok.length, m_fmtKeyword);
            } else if (m_types.contains(word)) {
                setFormat(tok.offset, tok.length, m_fmtType);
            } else if (m_literals.contains(word)) {
                setFormat(tok.offset, tok.length, m_fmtConstant);
            } else if (m_builtins.contains(word)) {
                setFormat(tok.offset, tok.length, m_fmtBuiltin);
            } else if (beforeLParen) {
                setFormat(tok.offset, tok.length, m_fmtFuncCall);
            }
            break;
        }

        default: break;
        }
    }
}

void AsHighlighter::rebuildFormats() {
    const auto& pal = theme::currentTheme();
    m_fmtKeyword = makeFormat(pal.keyword, true);
    m_fmtType = makeFormat(pal.type);
    m_fmtFuncDef = makeFormat(pal.function, true);
    m_fmtFuncCall = makeFormat(pal.function);
    m_fmtBuiltin = makeFormat(pal.builtin);
    m_fmtExtend = makeFormat(pal.extend);
    m_fmtConstant = makeFormat(pal.constant);
    m_fmtString = makeFormat(pal.string);
    m_fmtEscape = makeFormat(pal.escape);
    m_fmtComment = makeFormat(pal.comment, false, true);
    m_fmtMember = makeFormat(pal.member);
}

// ── AsAstHighlighter — prtast dump: node names, posmaps, strings, numbers ──
AsAstHighlighter::AsAstHighlighter(QTextDocument* _doc)
    : ThemedHighlighter(_doc) {
    rebuildRules();
}

void AsAstHighlighter::reloadTheme() {
    rebuildRules();
    rehighlight();
}

void AsAstHighlighter::highlightBlock(const QString& _text) {
    for (const auto& r : m_rules) {
        auto it = r.pattern.globalMatch(_text);
        while (it.hasNext()) {
            const auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(), r.format);
        }
    }
}

void AsAstHighlighter::rebuildRules() {
    const auto& pal = theme::currentTheme();
    m_rules.clear();
    // Strings and posmaps come last so digits inside them do not turn constant-colored.
    m_rules.append({QRegularExpression(R"(\([A-Z_]+)"), makeFormat(pal.extend)});
    m_rules.append({QRegularExpression(R"(\b\d+\b)"), makeFormat(pal.constant)});
    m_rules.append({QRegularExpression(R"("[^"]*")"), makeFormat(pal.string)});
    m_rules.append({QRegularExpression(R"(\{[^}]*\})"), makeFormat(pal.comment)});
}

// ── AsBcHighlighter — prtbc disassembly: proto headers, PCs, opcodes, operands, line tags ──
AsBcHighlighter::AsBcHighlighter(QTextDocument* _doc)
    : ThemedHighlighter(_doc) {
    rebuildRules();
}

void AsBcHighlighter::reloadTheme() {
    rebuildRules();
    rehighlight();
}

void AsBcHighlighter::highlightBlock(const QString& _text) {
    for (const auto& r : m_rules) {
        auto it = r.pattern.globalMatch(_text);
        while (it.hasNext()) {
            const auto m = it.next();
            setFormat(m.capturedStart(r.group), m.capturedLength(r.group), r.format);
        }
    }
}

void AsBcHighlighter::rebuildRules() {
    const auto& pal = theme::currentTheme();
    m_rules.clear();
    m_rules.append({QRegularExpression(R"(^\s*\d{4}\b)"), makeFormat(pal.comment)});
    m_rules.append({QRegularExpression(R"(^\s*\d{4}\s+([A-Z][A-Z0-9_]*))"), makeFormat(pal.extend, true), 1});
    m_rules.append({QRegularExpression(R"(\b(?:A|B|C|Bx|sBx|F)(?==))"), makeFormat(pal.builtin)});
    m_rules.append({QRegularExpression(R"((?<==)-?\d+\b)"), makeFormat(pal.constant)});
    m_rules.append({QRegularExpression(R"(;[^\n]*)"), makeFormat(pal.string, false, true)});
    m_rules.append({QRegularExpression(R"(^;\s*proto\b[^\n]*)"), makeFormat(pal.header, true)});
    m_rules.append({QRegularExpression(R"(\[(?:L\d+:\d+|clean)\])"), makeFormat(pal.comment)});
}

// ── AsJsonHighlighter — keys, strings, numbers, true/false/null ──
AsJsonHighlighter::AsJsonHighlighter(QTextDocument* _doc)
    : ThemedHighlighter(_doc) {
    rebuildRules();
}

void AsJsonHighlighter::reloadTheme() {
    rebuildRules();
    rehighlight();
}

void AsJsonHighlighter::highlightBlock(const QString& _text) {
    for (const auto& r : m_rules) {
        auto it = r.pattern.globalMatch(_text);
        while (it.hasNext()) {
            const auto m = it.next();
            setFormat(m.capturedStart(), m.capturedLength(), r.format);
        }
    }
}

void AsJsonHighlighter::rebuildRules() {
    const auto& pal = theme::currentTheme();
    m_rules.clear();
    // Plain strings first, then keys (string before ':') so keys win over string values.
    m_rules.append({QRegularExpression(R"("(?:\\.|[^"\\])*")"), makeFormat(pal.string)});
    m_rules.append({QRegularExpression(R"("(?:\\.|[^"\\])*"(?=\s*:))"), makeFormat(pal.extend)});
    m_rules.append({QRegularExpression(R"(\b-?\d+(\.\d+)?([eE][+-]?\d+)?\b)"), makeFormat(pal.constant)});
    m_rules.append({QRegularExpression(R"(\b(true|false|null)\b)"), makeFormat(pal.builtin)});
}

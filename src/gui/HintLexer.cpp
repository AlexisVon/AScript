#include "HintLexer.h"

namespace hint {

    namespace {

        bool isIdentStart(QChar _c) {
            return _c.isLetter() || _c == QLatin1Char('_');
        }

        bool isIdentCont(QChar _c) {
            return _c.isLetterOrNumber() || _c == QLatin1Char('_');
        }

        bool isHexDigit(QChar _c) {
            const ushort u = _c.unicode();
            return (u >= '0' && u <= '9') || (u >= 'a' && u <= 'f') || (u >= 'A' && u <= 'F');
        }

        int scanNumber(QStringView _src, int _start) {
            const int n = _src.size();
            int i = _start;
            if (_src[i] == QLatin1Char('0') && i + 1 < n) {
                const QChar p = _src[i + 1];
                if (p == QLatin1Char('x') || p == QLatin1Char('X')) {
                    i += 2;
                    while (i < n && isHexDigit(_src[i])) ++i;
                    return i;
                }
                if (p == QLatin1Char('o') || p == QLatin1Char('O')) {
                    i += 2;
                    while (i < n && _src[i] >= QLatin1Char('0') && _src[i] <= QLatin1Char('7')) ++i;
                    return i;
                }
                if (p == QLatin1Char('b') || p == QLatin1Char('B')) {
                    i += 2;
                    while (i < n && (_src[i] == QLatin1Char('0') || _src[i] == QLatin1Char('1'))) ++i;
                    return i;
                }
            }
            while (i < n && _src[i].isDigit()) ++i;
            if (i + 1 < n && _src[i] == QLatin1Char('.') && _src[i + 1].isDigit()) {
                ++i;
                while (i < n && _src[i].isDigit()) ++i;
            }
            if (i < n && (_src[i] == QLatin1Char('e') || _src[i] == QLatin1Char('E'))) {
                int j = i + 1;
                if (j < n && (_src[j] == QLatin1Char('+') || _src[j] == QLatin1Char('-'))) ++j;
                if (j < n && _src[j].isDigit()) {
                    i = j;
                    while (i < n && _src[i].isDigit()) ++i;
                }
            }
            return i;
        }

    } // namespace

    LexResult tokenize(QStringView _src) {
        LexResult res;
        const int n = _src.size();
        int i = 0;
        while (i < n) {
            const QChar c = _src[i];
            if (c.isSpace()) {
                ++i;
                continue;
            }

            // line comment
            if (c == QLatin1Char('/') && i + 1 < n && _src[i + 1] == QLatin1Char('/')) {
                i += 2;
                while (i < n && _src[i] != QLatin1Char('\n')) ++i;
                if (i == n) res.endsInLineComment = true;
                continue;
            }
            // block comment
            if (c == QLatin1Char('/') && i + 1 < n && _src[i + 1] == QLatin1Char('*')) {
                i += 2;
                bool closed = false;
                while (i + 1 < n) {
                    if (_src[i] == QLatin1Char('*') && _src[i + 1] == QLatin1Char('/')) {
                        i += 2;
                        closed = true;
                        break;
                    }
                    ++i;
                }
                if (!closed) {
                    i = n;
                    res.endsInBlockComment = true;
                }
                continue;
            }

            // string literal: "...", '...', `...`
            if (c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')) {
                const int start = i;
                const QChar q = c;
                const bool raw = (q == QLatin1Char('`'));
                ++i;
                bool closed = false;
                while (i < n) {
                    const QChar sc = _src[i];
                    if (!raw && sc == QLatin1Char('\\') && i + 1 < n) {
                        i += 2;
                        continue;
                    }
                    if (sc == q) {
                        ++i;
                        closed = true;
                        break;
                    }
                    ++i;
                }
                Token tok;
                tok.kind = TokenKind::String;
                tok.offset = start;
                tok.length = i - start;
                tok.quote = q;
                tok.unterminated = !closed;
                res.tokens.append(tok);
                if (!closed) res.endsInString = true;
                continue;
            }

            // $extend identifier
            if (c == QLatin1Char('$')) {
                const int start = i++;
                while (i < n && isIdentCont(_src[i])) ++i;
                res.tokens.append(Token{TokenKind::Extend, start, i - start, {}, false});
                continue;
            }

            // identifier / keyword
            if (isIdentStart(c)) {
                const int start = i++;
                while (i < n && isIdentCont(_src[i])) ++i;
                res.tokens.append(Token{TokenKind::Ident, start, i - start, {}, false});
                continue;
            }

            // single-char structural punctuation
            TokenKind kind = TokenKind::Other;
            switch (c.unicode()) {
            case '.': kind = TokenKind::Dot; break;
            case ',': kind = TokenKind::Comma; break;
            case ';': kind = TokenKind::Semi; break;
            case '&': kind = TokenKind::Amp; break;
            case '(': kind = TokenKind::LParen; break;
            case ')': kind = TokenKind::RParen; break;
            case '[': kind = TokenKind::LBracket; break;
            case ']': kind = TokenKind::RBracket; break;
            case '{': kind = TokenKind::LBrace; break;
            case '}': kind = TokenKind::RBrace; break;
            default: break;
            }
            if (kind != TokenKind::Other) {
                res.tokens.append(Token{kind, i, 1, {}, false});
                ++i;
                continue;
            }

            // numbers or other operators
            const int start = i++;
            if (c.isDigit()) {
                while (i < n && (_src[i].isLetterOrNumber() || _src[i] == QLatin1Char('_'))) ++i;
            }
            res.tokens.append(Token{TokenKind::Other, start, i - start, {}, false});
        }
        return res;
    }

    LineLexResult tokenizeLine(QStringView _line, BlockState _state) {
        LineLexResult res;
        const int n = _line.size();
        int i = 0;

        if (_state == BlockState::InBlockComment) {
            const int close = _line.indexOf(QStringView(u"*/"));
            if (close < 0) {
                if (n > 0) res.tokens.append(Token{TokenKind::Comment, 0, n, {}, true});
                res.endState = BlockState::InBlockComment;
                return res;
            }
            res.tokens.append(Token{TokenKind::Comment, 0, close + 2, {}, false});
            i = close + 2;
        } else if (_state == BlockState::InRawString) {
            const int close = _line.indexOf(QLatin1Char('`'));
            if (close < 0) {
                if (n > 0) res.tokens.append(Token{TokenKind::String, 0, n, QLatin1Char('`'), true});
                res.endState = BlockState::InRawString;
                return res;
            }
            res.tokens.append(Token{TokenKind::String, 0, close + 1, QLatin1Char('`'), false});
            i = close + 1;
        }

        while (i < n) {
            const QChar c = _line[i];
            if (c.isSpace()) {
                ++i;
                continue;
            }

            if (c == QLatin1Char('/') && i + 1 < n && _line[i + 1] == QLatin1Char('/')) {
                res.tokens.append(Token{TokenKind::Comment, i, n - i, {}, false});
                break;
            }
            if (c == QLatin1Char('/') && i + 1 < n && _line[i + 1] == QLatin1Char('*')) {
                const int close = _line.indexOf(QStringView(u"*/"), i + 2);
                if (close < 0) {
                    res.tokens.append(Token{TokenKind::Comment, i, n - i, {}, true});
                    res.endState = BlockState::InBlockComment;
                    break;
                }
                res.tokens.append(Token{TokenKind::Comment, i, close + 2 - i, {}, false});
                i = close + 2;
                continue;
            }

            if (c == QLatin1Char('`')) {
                const int close = _line.indexOf(QLatin1Char('`'), i + 1);
                if (close < 0) {
                    res.tokens.append(Token{TokenKind::String, i, n - i, c, true});
                    res.endState = BlockState::InRawString;
                    break;
                }
                res.tokens.append(Token{TokenKind::String, i, close + 1 - i, c, false});
                i = close + 1;
                continue;
            }

            if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                const int start = i++;
                bool closed = false;
                while (i < n) {
                    const QChar sc = _line[i];
                    if (sc == QLatin1Char('\\') && i + 1 < n) {
                        i += 2;
                        continue;
                    }
                    if (sc == c) {
                        ++i;
                        closed = true;
                        break;
                    }
                    ++i;
                }
                res.tokens.append(Token{TokenKind::String, start, i - start, c, !closed});
                continue;
            }

            if (c == QLatin1Char('$') && i + 1 < n && isIdentStart(_line[i + 1])) {
                const int start = i++;
                while (i < n && isIdentCont(_line[i])) ++i;
                res.tokens.append(Token{TokenKind::Extend, start, i - start, {}, false});
                continue;
            }

            if (isIdentStart(c)) {
                const int start = i++;
                while (i < n && isIdentCont(_line[i])) ++i;
                res.tokens.append(Token{TokenKind::Ident, start, i - start, {}, false});
                continue;
            }

            if (c.isDigit()) {
                const int start = i;
                i = scanNumber(_line, start);
                res.tokens.append(Token{TokenKind::Number, start, i - start, {}, false});
                continue;
            }

            TokenKind kind = TokenKind::Other;
            switch (c.unicode()) {
            case '.': kind = TokenKind::Dot; break;
            case ',': kind = TokenKind::Comma; break;
            case ';': kind = TokenKind::Semi; break;
            case '&': kind = TokenKind::Amp; break;
            case '(': kind = TokenKind::LParen; break;
            case ')': kind = TokenKind::RParen; break;
            case '[': kind = TokenKind::LBracket; break;
            case ']': kind = TokenKind::RBracket; break;
            case '{': kind = TokenKind::LBrace; break;
            case '}': kind = TokenKind::RBrace; break;
            default: break;
            }
            res.tokens.append(Token{kind, i, 1, {}, false});
            ++i;
        }
        return res;
    }

    QString unquoteString(QStringView _raw) {
        if (_raw.size() < 2) return {};
        const QChar q = _raw.front();
        const bool closed = (_raw.back() == q);
        const QStringView body = _raw.mid(1, _raw.size() - (closed ? 2 : 1));
        if (q == QLatin1Char('`')) return body.toString();

        QString out;
        out.reserve(body.size());
        for (int i = 0; i < body.size(); ++i) {
            if (body[i] == QLatin1Char('\\') && i + 1 < body.size()) {
                const QChar next = body[++i];
                switch (next.unicode()) {
                case 'n': out.append(QLatin1Char('\n')); break;
                case 'r': out.append(QLatin1Char('\r')); break;
                case 't': out.append(QLatin1Char('\t')); break;
                case '\\': out.append(QLatin1Char('\\')); break;
                case '"': out.append(QLatin1Char('"')); break;
                case '\'': out.append(QLatin1Char('\'')); break;
                default: out.append(next); break;
                }
            } else {
                out.append(body[i]);
            }
        }
        return out;
    }

    bool isCommentOrStringAt(QStringView _src, int _pos) {
        const int clamped = qBound(0, _pos, static_cast<int>(_src.size()));
        const LexResult res = tokenize(_src.left(clamped));
        return res.endsInBlockComment || res.endsInLineComment || res.endsInString;
    }

    QList<AliasDecl> scanAliases(QStringView _src, const QList<Token>& _tokens) {
        QList<AliasDecl> out;
        const int n = _tokens.size();
        for (int i = 0; i + 3 < n; ++i) {
            if (_tokens[i].kind != TokenKind::Ident) continue;
            const QStringView kw = _tokens[i].view(_src);
            const bool isLink = (kw == QLatin1String("link"));
            const bool isImport = !isLink && (kw == QLatin1String("import"));
            if (!isLink && !isImport) continue;

            // expect: link|import <string> as <ident> [;]
            if (_tokens[i + 1].kind != TokenKind::String || _tokens[i + 1].unterminated) continue;
            if (_tokens[i + 2].kind != TokenKind::Ident || _tokens[i + 2].view(_src) != QLatin1String("as")) continue;
            if (_tokens[i + 3].kind != TokenKind::Ident) continue;

            out.append(AliasDecl{unquoteString(_tokens[i + 1].view(_src)),
                                 _tokens[i + 3].view(_src).toString(), isLink});
            i += 3;
        }
        return out;
    }

    SpawnState scanDynamicSpawns(QStringView _src, const QList<Token>& _tokens, int _cursorPos,
                                 const QString& _alias,
                                 const QHash<QString, QList<doc::SpawnRule>>& _spawns) {
        SpawnState state;
        if (_alias.isEmpty() || _spawns.isEmpty()) return state;

        // Limit scan to tokens starting strictly before _cursorPos (when specified).
        int limit = _tokens.size();
        if (_cursorPos >= 0) {
            limit = 0;
            while (limit < _tokens.size() && _tokens[limit].end() <= _cursorPos) ++limit;
        }

        for (int i = 0; i < limit; ++i) {
            const Token& t = _tokens[i];
            if (t.kind != TokenKind::Ident) continue;
            const QStringView tv = t.view(_src);

            // remove <alias>.<name>
            if (tv == QLatin1String("remove") && i + 3 < limit &&
                _tokens[i + 1].kind == TokenKind::Ident && _tokens[i + 1].view(_src) == _alias &&
                _tokens[i + 2].kind == TokenKind::Dot && _tokens[i + 3].kind == TokenKind::Ident) {
                state.bound.remove(_tokens[i + 3].view(_src).toString());
                i += 3;
                continue;
            }

            // <alias>.<func>(...)
            if (tv != _alias || i + 3 >= limit) continue;
            if (_tokens[i + 1].kind != TokenKind::Dot || _tokens[i + 2].kind != TokenKind::Ident ||
                _tokens[i + 3].kind != TokenKind::LParen)
                continue;

            const QString funcName = _tokens[i + 2].view(_src).toString();
            const auto spIt = _spawns.constFind(funcName);
            if (spIt == _spawns.constEnd()) continue;

            // Split top-level call arguments inside matching (...).
            QList<QPair<int, int>> argSpans;
            int depth = 1;
            int argStart = i + 4;
            int j = i + 4;
            for (; j < limit && depth > 0; ++j) {
                const TokenKind k = _tokens[j].kind;
                if (k == TokenKind::LParen || k == TokenKind::LBracket || k == TokenKind::LBrace) {
                    ++depth;
                } else if (k == TokenKind::RParen || k == TokenKind::RBracket || k == TokenKind::RBrace) {
                    --depth;
                    if (depth == 0) {
                        if (j > argStart) argSpans.append({argStart, j});
                    }
                } else if (k == TokenKind::Comma && depth == 1) {
                    argSpans.append({argStart, j});
                    argStart = j + 1;
                }
            }
            if (depth != 0) continue; // incomplete call at cursor

            for (const doc::SpawnRule& rule : spIt.value()) {
                if (rule.argIndex < 0 || rule.argIndex >= argSpans.size()) continue;
                const auto [aBegin, aEnd] = argSpans[rule.argIndex];
                if (aEnd - aBegin == 1 && _tokens[aBegin].kind == TokenKind::String &&
                    !_tokens[aBegin].unterminated) {
                    const QString inst = unquoteString(_tokens[aBegin].view(_src));
                    if (!inst.isEmpty()) state.bound.insert(inst, rule.proto);
                } else {
                    state.hasDynamicSpawn = true;
                }
            }
            i = j - 1;
        }
        return state;
    }

} // namespace hint

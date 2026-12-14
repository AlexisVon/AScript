#ifndef HINTLEXER_H
#define HINTLEXER_H

#include "DocModel.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringView>

namespace hint {

    enum class TokenKind {
        Ident,
        Extend,
        String,
        Number,
        Comment,
        Dot,
        Comma,
        Semi,
        Amp,
        LParen,
        RParen,
        LBracket,
        RBracket,
        LBrace,
        RBrace,
        Other
    };

    struct Token {
        TokenKind kind = TokenKind::Other;
        int offset = 0;
        int length = 0;
        QChar quote;
        bool unterminated = false;

        int end() const { return offset + length; }
        QStringView view(QStringView _src) const { return _src.mid(offset, length); }
    };

    struct LexResult {
        QList<Token> tokens;
        bool endsInBlockComment = false;
        bool endsInLineComment = false;
        bool endsInString = false;
    };

    struct AliasDecl {
        QString path;
        QString alias;
        bool isLink = false; // false = import
    };

    struct SpawnState {
        QHash<QString, QString> bound; // instance name -> prototype name
        bool hasDynamicSpawn = false;
    };

    enum class BlockState {
        Normal = 0,
        InBlockComment = 1,
        InRawString = 2
    };

    struct LineLexResult {
        QList<Token> tokens;
        BlockState endState = BlockState::Normal;
    };

    LexResult tokenize(QStringView _src);
    LineLexResult tokenizeLine(QStringView _line, BlockState _state = BlockState::Normal);
    QString unquoteString(QStringView _raw);
    bool isCommentOrStringAt(QStringView _src, int _pos);
    QList<AliasDecl> scanAliases(QStringView _src, const QList<Token>& _tokens);
    SpawnState scanDynamicSpawns(QStringView _src, const QList<Token>& _tokens, int _cursorPos,
                                 const QString& _alias,
                                 const QHash<QString, QList<doc::SpawnRule>>& _spawns);

} // namespace hint

#endif // HINTLEXER_H

#ifndef ASHIGHLIGHTER_H
#define ASHIGHLIGHTER_H

#include <QRegularExpression>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

// ThemedHighlighter — common base so editors can refresh any attached highlighter on theme change.
class ThemedHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    using QSyntaxHighlighter::QSyntaxHighlighter;
    virtual void reloadTheme() = 0;
};

// AsHighlighter — token-driven AScript syntax highlighter backed by hint::tokenizeLine.
class AsHighlighter : public ThemedHighlighter {
    Q_OBJECT

public:
    explicit AsHighlighter(QTextDocument* _parent = nullptr);
    void reloadTheme() override;

protected:
    void highlightBlock(const QString& _text) override;

private:
    void rebuildFormats();

    QSet<QString> m_keywords;
    QSet<QString> m_types;
    QSet<QString> m_builtins;
    QSet<QString> m_literals;
    QSet<QString> m_defines;

    QTextCharFormat m_fmtKeyword;
    QTextCharFormat m_fmtType;
    QTextCharFormat m_fmtFuncDef;
    QTextCharFormat m_fmtFuncCall;
    QTextCharFormat m_fmtBuiltin;
    QTextCharFormat m_fmtExtend;
    QTextCharFormat m_fmtConstant;
    QTextCharFormat m_fmtString;
    QTextCharFormat m_fmtEscape;
    QTextCharFormat m_fmtComment;
    QTextCharFormat m_fmtMember;
};

// AsAstHighlighter — colors the prtast dump: node names, posmaps, strings, numbers.
class AsAstHighlighter : public ThemedHighlighter {
    Q_OBJECT

public:
    explicit AsAstHighlighter(QTextDocument* _doc = nullptr);
    void reloadTheme() override;

protected:
    void highlightBlock(const QString& _text) override;

private:
    void rebuildRules();

    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
        int group = 0;
    };
    QVector<Rule> m_rules;
};

// AsBcHighlighter — colors the prtbc disassembly: proto headers, PCs, opcodes, operands, comments.
class AsBcHighlighter : public ThemedHighlighter {
    Q_OBJECT

public:
    explicit AsBcHighlighter(QTextDocument* _doc = nullptr);
    void reloadTheme() override;

protected:
    void highlightBlock(const QString& _text) override;

private:
    void rebuildRules();

    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
        int group = 0;
    };
    QVector<Rule> m_rules;
};

// AsJsonHighlighter — hint JSON: keys, strings, numbers, true/false/null.
class AsJsonHighlighter : public ThemedHighlighter {
    Q_OBJECT

public:
    explicit AsJsonHighlighter(QTextDocument* _doc = nullptr);
    void reloadTheme() override;

protected:
    void highlightBlock(const QString& _text) override;

private:
    void rebuildRules();

    struct Rule {
        QRegularExpression pattern;
        QTextCharFormat format;
        int group = 0;
    };
    QVector<Rule> m_rules;
};

#endif // ASHIGHLIGHTER_H

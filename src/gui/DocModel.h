#ifndef DOCMODEL_H
#define DOCMODEL_H

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

class QJsonObject;

namespace doc {

    struct EnumOption {
        QString value;
        QString desc;
    };

    struct SpawnRule {
        QString proto;
        int argIndex = -1;

        bool valid() const { return !proto.isEmpty() && argIndex >= 0; }
    };

    struct Param {
        QString key;
        QString type;
        QString defaultVal;
        QString desc;
        QList<EnumOption> enums;
        bool optional = false;
        bool ref = false;

        bool isVariadic() const { return key.endsWith(QStringLiteral("...")); }
        QString displayKey() const { return ref ? (QLatin1Char('&') + key) : key; }
        QString placeholder() const { return isVariadic() ? key.left(key.size() - 3) : key; }
    };

    struct Overload {
        QString desc;
        QString brackets; // "", "()", "[]", "{}"
        QList<Param> params;
        QString retType;
        QString retDesc;
        bool hasRet = false;
        SpawnRule spawn;
    };

    struct KeywordForm {
        QString sig;
        QString desc;
    };

    struct Entry {
        enum class Kind { Function,
                          Define,
                          Variable,
                          Builtin,
                          Keyword,
                          Literal };

        Kind kind = Kind::Function;
        QString name;
        QString prefix; // "$" for built-ins, "" for link/import/language
        QList<Overload> overloads;
        QList<KeywordForm> forms; // keywords syntax forms
        QString value; // defines/constants
        QString type; // defines/variables/literals
        QString desc; // defines/variables/literals
        bool call = true;

        QString displayName() const { return prefix + name; }
    };

    struct Area {
        QString desc;
        QList<Entry> entries;
    };

    struct Document {
        QString source;
        QList<Entry> entries;
        QList<Entry> keywords;
        QList<Entry> literals;
        QList<Entry> builtins;
        QHash<QString, Area> areas;
        QHash<QString, Area> prototypes;
        Area wildcard; // areas["*"]
        QHash<QString, QList<SpawnRule>> spawns; // funcName -> spawn rules
    };

    struct CallContext {
        QString chain; // dotted receiver before funcName ("cv" / "olm.llm")
        QString funcName; // function identifier ("imread" / "$fs_open")
        int argIndex = 0; // 0-based active argument index
        bool inString = false; // cursor is inside a string literal argument
        QChar quote;
        QString stringPrefix; // text inside the quote before cursor
        bool valid = false;
    };

    QString shortDesc(const QString& _desc, int _maxLen = 80);
    QString paramSig(const Param& _p, bool _withDefault = false);
    QString overloadParamsSig(const Overload& _ov, bool _withDefault = false);
    QString overloadSig(const QString& _displayName, const Overload& _ov, bool _withDefault = false);
    QString entrySearchText(const Entry& _e);

    void parseFunctions(const QJsonObject& _root, const QString& _prefix, QList<Entry>& _out);
    void parseDefines(const QJsonObject& _root, const QString& _prefix, QList<Entry>& _out);
    void parseVariables(const QJsonObject& _root, const QString& _prefix, QList<Entry>& _out);
    void parseKeywords(const QJsonObject& _root, QList<Entry>& _out);
    void parseLiterals(const QJsonObject& _root, QList<Entry>& _out);
    void parseBuiltins(const QJsonObject& _root, QList<Entry>& _out);
    void parseDocument(const QJsonObject& _root, const QString& _prefix, Document& _out);
    bool parseDocumentBytes(const QByteArray& _bytes, const QString& _prefix, Document& _out);

    QString entryDetailHtml(const Entry& _e);
    QString overviewHtml(const QString& _title, const QString& _subtitle,
                         const QList<Entry>& _entries,
                         const QHash<QString, Area>& _areas = {},
                         const QHash<QString, Area>& _prototypes = {},
                         const Area& _wildcard = {});
    QString hoverHtml(const QList<const Entry*>& _entries, const QString& _fontFamily, int _fontSizePt);
    QString signatureHelpHtml(const Entry& _e, int _activeParam, const QString& _fontFamily, int _fontSizePt);

    CallContext analyzeCallContext(const QString& _textBeforeCursor);
    QList<EnumOption> enumOptionsFor(const Entry& _e, int _argIndex, const QString& _prefix = {});

} // namespace doc

#endif // DOCMODEL_H

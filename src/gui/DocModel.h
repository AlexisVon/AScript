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

    struct Param {
        QString key;
        QString type;
        QString defaultVal;
        QString desc;
        QList<EnumOption> enums;
        bool optional = false;

        bool isVariadic() const { return key.endsWith(QStringLiteral("...")); }
        QString placeholder() const { return isVariadic() ? key.left(key.size() - 3) : key; }
    };

    struct Overload {
        QString desc;
        QList<Param> params;
        QString retType;
        QString retDesc;
        bool hasRet = false;
    };

    struct Entry {
        QString name;
        QString prefix; // "$" for built-ins, "" for link/import
        QList<Overload> overloads;
        QString value; // defines/constants
        QString type; // defines/variables
        QString desc; // defines/variables
        bool call = true;

        QString displayName() const { return prefix + name; }
    };

    struct Document {
        QString source;
        QList<Entry> entries;
        QHash<QString, QList<Entry>> areas;
        QList<Entry> wildcard; // areas["*"]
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
    void parseDocument(const QJsonObject& _root, const QString& _prefix, Document& _out);
    bool parseDocumentBytes(const QByteArray& _bytes, const QString& _prefix, Document& _out);

    QString entryDetailHtml(const Entry& _e);
    QString overviewHtml(const QString& _title, const QString& _subtitle,
                         const QList<Entry>& _entries,
                         const QHash<QString, QList<Entry>>& _areas = {},
                         const QList<Entry>& _wildcard = {});
    QString hoverHtml(const QList<const Entry*>& _entries, const QString& _fontFamily, int _fontSizePt);
    QString signatureHelpHtml(const Entry& _e, int _activeParam, const QString& _fontFamily, int _fontSizePt);

    CallContext analyzeCallContext(const QString& _textBeforeCursor);
    QList<EnumOption> enumOptionsFor(const Entry& _e, int _argIndex, const QString& _prefix = {});

} // namespace doc

#endif // DOCMODEL_H

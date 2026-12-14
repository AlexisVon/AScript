#ifndef HINTPROVIDER_H
#define HINTPROVIDER_H

#include <QHash>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

#include "CompletionItem.h"
#include "DocModel.h"
#include "HintLexer.h"

// HintProvider — link/import completion docs, decoupled from the editor and the
// base completion pool. Six LRU pools: {link,import} × {absolute,user,system}.
class HintProvider {
public:
    enum class Kind { Link,
                      Import };

    // one library artifact found under a configured root
    struct LibraryFile {
        QString dir;
        QString path;
        QString name;
        Kind kind;
    };

    // local def/var/param symbol scanned from the current editor buffer
    struct LocalSymbol {
        CompletionItemData item;
        int line = 0; // 1-based definition line
        int col = 0; // 0-based column of the symbol name
    };

    void setProject(const QString& _projectDir, const QStringList& _path, const QStringList& _docpath,
                    const QStringList& _userDirs = {});
    void setLimit(int _entries); // global cap across all pools, 0 = unlimited
    void clear();
    void reload(const QList<QPair<QString, QString>>& _docs); // {filePath, text}
    // _chain is the dotted text before the partial ("cv" / "olm.llm"); the head
    // segment is the alias, an optional second segment selects an area/instance.
    QList<CompletionItemData> complete(const QString& _text, const QString& _filePath,
                                       const QString& _chain, const QString& _partial,
                                       int _cursorPos = -1);
    const doc::Entry* resolveEntry(const QString& _text, const QString& _filePath,
                                   const QString& _chain, const QString& _name,
                                   int _cursorPos = -1);
    int size() const { return m_total; }

    // library docs page: roots shared with the hint pools; files are listed lazily
    QList<LibraryFile> libraryFiles() const;
    const doc::Document* document(Kind _kind, const QString& _absolutePath);
    QString documentHtml(Kind _kind, const QString& _absolutePath);
    static QList<LocalSymbol> scanLocalSymbols(const QString& _text);

private:
    enum class Source { Absolute,
                        User,
                        System };
    struct Target {
        QString path;
        Kind kind;
    };

    const doc::Document* documentForAlias(const QString& _text, const QString& _filePath,
                                          const QString& _alias, Kind& _kind);
    doc::Document* cached(Kind _kind, const QString& _target, const QString& _moduleDir);
    bool load(Kind _kind, const QString& _docPath, const QString& _source, doc::Document& _doc);
    QString resolve(Kind _kind, const QString& _target, const QString& _moduleDir, Source& _src);
    void insert(Kind _kind, Source _src, const QString& _key, doc::Document&& _doc);
    void touch(int _pool, const QString& _key);
    void evict();
    void scanAliases(const QString& _text);
    QString moduleDirOf(const QString& _filePath) const;
    QString cacheKey(bool _absolute, Kind _kind, const QString& _target, const QString& _moduleDir) const;
    static int poolIndex(Kind _kind, Source _src) { return static_cast<int>(_kind) * 3 + static_cast<int>(_src); }

    static void scanSource(const QString& _text, QList<doc::Entry>& _out);

    QString m_projectDir;
    QStringList m_path;
    QStringList m_docpath;
    QStringList m_userDirs;
    int m_limit = 64;
    QHash<QString, doc::Document> m_pools[6];
    QList<QPair<int, QString>> m_lru; // pool index, key — most recent at the back
    int m_total = 0;

    QHash<QString, Target> m_links;
    QHash<QString, Target> m_imports;
    QList<hint::Token> m_tokens;
    quint64 m_aliasHash = 0;
    int m_aliasLength = -1;
};

#endif // HINTPROVIDER_H

#ifndef ABREAKPOINTSTORE_H
#define ABREAKPOINTSTORE_H

#include "proto/message.h"

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>

// BreakpointStore — file → lines, persisted in QSettings under breakpoints/<path>
class BreakpointStore {
public:
    struct Entry {
        QString path;
        int line = 0;
        bool enabled = true;
        QString condition;
        QString log;
    };

    static BreakpointStore& instance();

    // lines — 1-based rows of _path (empty for an untitled document)
    QSet<int> lines(const QString& _path) const;
    // all — sorted snapshot of every stored breakpoint across files
    QList<Entry> all() const;
    // toggle — add or remove one row; true when it is now set
    bool toggle(const QString& _path, int _line);
    void remove(const QString& _path, int _line);
    void removeFile(const QString& _path);
    // relocate — remap _path's rows via old→new (omitted rows are removed); true when changed
    bool relocate(const QString& _path, const QMap<int, int>& _oldToNew);
    // pruneOlderThan — drop files untouched for more than _days (0 = keep all); returns removed paths
    QStringList pruneOlderThan(int _days);
    void clearAll();
    bool isEnabled(const QString& _path, int _line) const;
    void setEnabled(const QString& _path, int _line, bool _on);
    // setLog — logpoint text for a row (also enables the row); empty removes only the text
    void setLog(const QString& _path, int _line, const QString& _log);
    // setCondition — host-side predicate for a row (also enables it); empty removes it
    void setCondition(const QString& _path, int _line, const QString& _condition);
    QString condition(const QString& _path, int _line) const;
    QString log(const QString& _path, int _line) const;
    bool hasAny() const;
    // to_list — wire form; source ids match the runner's "file:<canonical path>"
    proto::breakpoint_list to_list() const;

private:
    BreakpointStore();
    static QString key_of(const QString& _path);
    void save() const;

    QMap<QString, QSet<int>> m_lines; // canonical path → rows
    QMap<QString, QSet<int>> m_disabled; // canonical path → disabled rows
    QMap<QString, QMap<int, QString>> m_logs; // canonical path → row → logpoint text
    QMap<QString, QMap<int, QString>> m_conditions; // canonical path → row → predicate
    QMap<QString, qint64> m_touched; // canonical path → last modified epoch seconds
};

#endif // ABREAKPOINTSTORE_H

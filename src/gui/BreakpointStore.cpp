#include "BreakpointStore.h"
#include "QtCompat.h"
#include "Settings.h"

#include <QDateTime>
#include <QFileInfo>
#include <QSettings>

#include <algorithm>

namespace {
    // key_of — canonical absolute path; empty for an untitled document
    QString canonical(const QString& _path) {
        if (_path.isEmpty()) return QString();
        const QFileInfo fi(_path);
        const QString canon = fi.canonicalFilePath();
        return canon.isEmpty() ? fi.absoluteFilePath() : canon;
    }

    // decode_rows — "line=base64(text),..." into a row map
    QMap<int, QString> decode_rows(const QString& _raw) {
        QMap<int, QString> rows;
        for (const QString& part : _raw.split(QLatin1Char(','), AXC_STRING_SPLIT_SKIP_EMPTY_PARTS)) {
            const int eq = part.indexOf(QLatin1Char('='));
            if (eq <= 0) continue;
            rows.insert(part.left(eq).toInt(),
                        QString::fromUtf8(QByteArray::fromBase64(part.mid(eq + 1).toLatin1(),
                                                                 QByteArray::Base64UrlEncoding)));
        }
        return rows;
    }

    // encode_rows — the inverse of decode_rows
    QString encode_rows(const QMap<int, QString>& _rows) {
        QStringList parts;
        for (auto it = _rows.constBegin(); it != _rows.constEnd(); ++it)
            parts << QString::number(it.key()) + QLatin1Char('=') +
                         QString::fromLatin1(it.value().toUtf8().toBase64(
                             QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
        return parts.join(QLatin1Char(','));
    }

    QSettings& settings() {
        static QSettings s(QStringLiteral("AScript"), QStringLiteral("AScript"));
        return s;
    }

    // settings_key — QSettings treats '/' as a group separator, so encode the path
    QString settings_key(const QString& _path) {
        return QString::fromLatin1(
            _path.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    }

    // settings_path — decode a stored key back into a path
    QString settings_path(const QString& _key) {
        return QString::fromUtf8(QByteArray::fromBase64(_key.toLatin1(), QByteArray::Base64UrlEncoding));
    }
} // namespace

BreakpointStore& BreakpointStore::instance() {
    static BreakpointStore store;
    return store;
}

QSet<int> BreakpointStore::lines(const QString& _path) const {
    return m_lines.value(key_of(_path));
}

QList<BreakpointStore::Entry> BreakpointStore::all() const {
    QList<Entry> out;
    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        QList<int> rows = it.value().values();
        std::sort(rows.begin(), rows.end());
        for (int row : rows) {
            Entry e;
            e.path = it.key();
            e.line = row;
            e.enabled = !m_disabled.value(it.key()).contains(row);
            e.condition = m_conditions.value(it.key()).value(row);
            e.log = m_logs.value(it.key()).value(row);
            out.append(std::move(e));
        }
    }
    return out;
}

bool BreakpointStore::toggle(const QString& _path, int _line) {
    const QString key = key_of(_path);
    if (key.isEmpty() || _line <= 0) return false;
    QSet<int>& rows = m_lines[key];
    const bool on = !rows.contains(_line);
    if (on) {
        rows.insert(_line);
        m_disabled[key].remove(_line);
        if (m_disabled[key].isEmpty()) m_disabled.remove(key);
    } else {
        rows.remove(_line);
        m_disabled[key].remove(_line);
        if (m_disabled[key].isEmpty()) m_disabled.remove(key);
    }
    if (rows.isEmpty()) {
        m_lines.remove(key);
        m_touched.remove(key);
    } else {
        m_touched[key] = QDateTime::currentSecsSinceEpoch();
    }
    save();
    return on;
}

void BreakpointStore::remove(const QString& _path, int _line) {
    const QString key = key_of(_path);
    if (key.isEmpty() || _line <= 0) return;
    if (m_lines.contains(key)) {
        m_lines[key].remove(_line);
        if (m_lines[key].isEmpty()) {
            m_lines.remove(key);
            m_touched.remove(key);
        } else {
            m_touched[key] = QDateTime::currentSecsSinceEpoch();
        }
    }
    if (m_disabled.contains(key)) {
        m_disabled[key].remove(_line);
        if (m_disabled[key].isEmpty()) m_disabled.remove(key);
    }
    if (m_logs.contains(key)) {
        m_logs[key].remove(_line);
        if (m_logs[key].isEmpty()) m_logs.remove(key);
    }
    if (m_conditions.contains(key)) {
        m_conditions[key].remove(_line);
        if (m_conditions[key].isEmpty()) m_conditions.remove(key);
    }
    save();
}

void BreakpointStore::removeFile(const QString& _path) {
    const QString key = key_of(_path);
    if (key.isEmpty()) return;
    const bool had = m_lines.remove(key) > 0;
    m_disabled.remove(key);
    m_logs.remove(key);
    m_conditions.remove(key);
    m_touched.remove(key);
    if (had) save();
}

bool BreakpointStore::relocate(const QString& _path, const QMap<int, int>& _oldToNew) {
    const QString key = key_of(_path);
    if (key.isEmpty() || !m_lines.contains(key)) return false;

    const QSet<int> oldLines = m_lines.value(key);
    const QSet<int> oldDisabled = m_disabled.value(key);
    const QMap<int, QString> oldLogs = m_logs.value(key);
    const QMap<int, QString> oldConds = m_conditions.value(key);

    QSet<int> newLines;
    QSet<int> newDisabled;
    QMap<int, QString> newLogs;
    QMap<int, QString> newConds;

    for (int oldRow : oldLines) {
        const auto it = _oldToNew.constFind(oldRow);
        if (it == _oldToNew.constEnd() || it.value() <= 0) continue; // line deleted
        const int newRow = it.value();
        newLines.insert(newRow);
        if (oldDisabled.contains(oldRow)) newDisabled.insert(newRow);
        if (oldLogs.contains(oldRow)) newLogs.insert(newRow, oldLogs.value(oldRow));
        if (oldConds.contains(oldRow)) newConds.insert(newRow, oldConds.value(oldRow));
    }

    if (newLines == oldLines && newDisabled == oldDisabled && newLogs == oldLogs &&
        newConds == oldConds)
        return false;

    if (newLines.isEmpty()) {
        m_lines.remove(key);
        m_touched.remove(key);
    } else {
        m_lines[key] = newLines;
        m_touched[key] = QDateTime::currentSecsSinceEpoch();
    }
    if (newDisabled.isEmpty()) m_disabled.remove(key);
    else m_disabled[key] = newDisabled;
    if (newLogs.isEmpty()) m_logs.remove(key);
    else m_logs[key] = newLogs;
    if (newConds.isEmpty()) m_conditions.remove(key);
    else m_conditions[key] = newConds;
    save();
    return true;
}

QStringList BreakpointStore::pruneOlderThan(int _days) {
    if (_days <= 0) return {};
    const qint64 cutoff = QDateTime::currentSecsSinceEpoch() - static_cast<qint64>(_days) * 86400;
    QStringList removed;
    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        if (m_touched.value(it.key(), 0) < cutoff) removed.append(it.key());
    }
    if (removed.isEmpty()) return {};
    for (const QString& key : removed) {
        m_lines.remove(key);
        m_disabled.remove(key);
        m_logs.remove(key);
        m_conditions.remove(key);
        m_touched.remove(key);
    }
    save();
    return removed;
}

void BreakpointStore::clearAll() {
    m_lines.clear();
    m_disabled.clear();
    m_logs.clear();
    m_conditions.clear();
    m_touched.clear();
    save();
}

bool BreakpointStore::isEnabled(const QString& _path, int _line) const {
    const QString key = key_of(_path);
    return m_lines.value(key).contains(_line) && !m_disabled.value(key).contains(_line);
}

void BreakpointStore::setEnabled(const QString& _path, int _line, bool _on) {
    const QString key = key_of(_path);
    if (key.isEmpty() || !m_lines.value(key).contains(_line)) return;
    if (_on) {
        if (m_disabled.contains(key)) {
            m_disabled[key].remove(_line);
            if (m_disabled[key].isEmpty()) m_disabled.remove(key);
        }
    } else {
        m_disabled[key].insert(_line);
    }
    m_touched[key] = QDateTime::currentSecsSinceEpoch();
    save();
}

void BreakpointStore::setLog(const QString& _path, int _line, const QString& _log) {
    const QString key = key_of(_path);
    if (key.isEmpty() || _line <= 0) return;
    if (_log.isEmpty()) {
        m_logs[key].remove(_line);
        if (m_logs[key].isEmpty()) m_logs.remove(key);
    } else {
        m_lines[key].insert(_line);
        m_logs[key].insert(_line, _log);
    }
    if (m_lines.contains(key)) m_touched[key] = QDateTime::currentSecsSinceEpoch();
    save();
}

void BreakpointStore::setCondition(const QString& _path, int _line, const QString& _condition) {
    const QString key = key_of(_path);
    if (key.isEmpty() || _line <= 0) return;
    if (_condition.isEmpty()) {
        m_conditions[key].remove(_line);
        if (m_conditions[key].isEmpty()) m_conditions.remove(key);
    } else {
        m_lines[key].insert(_line);
        m_conditions[key].insert(_line, _condition);
    }
    if (m_lines.contains(key)) m_touched[key] = QDateTime::currentSecsSinceEpoch();
    save();
}

QString BreakpointStore::condition(const QString& _path, int _line) const {
    return m_conditions.value(key_of(_path)).value(_line);
}

QString BreakpointStore::log(const QString& _path, int _line) const {
    return m_logs.value(key_of(_path)).value(_line);
}

bool BreakpointStore::hasAny() const {
    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it)
        if (!it.value().isEmpty()) return true;
    return false;
}

proto::breakpoint_list BreakpointStore::to_list() const {
    proto::breakpoint_list out;
    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        QList<int> rows = it.value().values();
        std::sort(rows.begin(), rows.end());
        const QSet<int> disabled = m_disabled.value(it.key());
        for (int row : rows) {
            if (disabled.contains(row)) continue;
            out.push_back({"file:" + it.key().toStdString(), static_cast<alx::uint_64>(row), true,
                           m_logs.value(it.key()).value(row).toStdString(),
                           m_conditions.value(it.key()).value(row).toStdString()});
        }
    }
    return out;
}

BreakpointStore::BreakpointStore() {
    auto loadRowSet = [](const char* _group, QMap<QString, QSet<int>>& _dst) {
        settings().beginGroup(QLatin1String(_group));
        for (const QString& key : settings().childKeys()) {
            const QStringList parts =
                settings().value(key).toString().split(QLatin1Char(','), AXC_STRING_SPLIT_SKIP_EMPTY_PARTS);
            QSet<int> rows;
            for (const QString& p : parts) rows.insert(p.toInt());
            if (!rows.isEmpty()) _dst.insert(settings_path(key), rows);
        }
        settings().endGroup();
    };
    loadRowSet("breakpoints", m_lines);
    loadRowSet("breakpointDisabled", m_disabled);

    for (const char* group : {"breakpointLogs", "breakpointConditions"}) {
        settings().beginGroup(QLatin1String(group));
        for (const QString& key : settings().childKeys()) {
            const QMap<int, QString> rows = decode_rows(settings().value(key).toString());
            if (rows.isEmpty()) continue;
            auto& target = QString(QLatin1String(group)) == QLatin1String("breakpointLogs") ? m_logs : m_conditions;
            target.insert(settings_path(key), rows);
        }
        settings().endGroup();
    }

    settings().beginGroup(QLatin1String("breakpointTouched"));
    for (const QString& key : settings().childKeys()) {
        const qint64 ts = settings().value(key).toLongLong();
        if (ts > 0) m_touched.insert(settings_path(key), ts);
    }
    settings().endGroup();

    // Seed missing timestamps for legacy entries so upgrading does not wipe them immediately.
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    bool seeded = false;
    for (auto it = m_lines.constBegin(); it != m_lines.constEnd(); ++it) {
        if (!m_touched.contains(it.key())) {
            m_touched.insert(it.key(), now);
            seeded = true;
        }
    }
    if (seeded) save();
    pruneOlderThan(Settings::breakpointKeepDays());
}

QString BreakpointStore::key_of(const QString& _path) {
    return canonical(_path);
}

void BreakpointStore::save() const {
    QSettings& s = settings();
    auto saveRowSet = [&s](const char* _group, const QMap<QString, QSet<int>>& _src) {
        s.remove(QLatin1String(_group));
        s.beginGroup(QLatin1String(_group));
        for (auto it = _src.constBegin(); it != _src.constEnd(); ++it) {
            QList<int> rows = it.value().values();
            std::sort(rows.begin(), rows.end());
            QStringList parts;
            for (int row : rows) parts << QString::number(row);
            s.setValue(settings_key(it.key()), parts.join(QLatin1Char(',')));
        }
        s.endGroup();
    };
    saveRowSet("breakpoints", m_lines);
    saveRowSet("breakpointDisabled", m_disabled);

    for (const char* group : {"breakpointLogs", "breakpointConditions"}) {
        const auto& rows =
            QString(QLatin1String(group)) == QLatin1String("breakpointLogs") ? m_logs : m_conditions;
        s.remove(QLatin1String(group));
        s.beginGroup(QLatin1String(group));
        for (auto path = rows.constBegin(); path != rows.constEnd(); ++path)
            s.setValue(settings_key(path.key()), encode_rows(path.value()));
        s.endGroup();
    }

    s.remove(QLatin1String("breakpointTouched"));
    s.beginGroup(QLatin1String("breakpointTouched"));
    for (auto it = m_touched.constBegin(); it != m_touched.constEnd(); ++it)
        s.setValue(settings_key(it.key()), it.value());
    s.endGroup();
}

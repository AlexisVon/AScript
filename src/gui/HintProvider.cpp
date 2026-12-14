#include "HintProvider.h"

#include "core/meta.h"
#include "core/project.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <utility>

namespace {

    QString linkSuffix() {
#if defined(_WIN32)
        return QStringLiteral(".dll");
#elif defined(__APPLE__)
        return QStringLiteral(".dylib");
#else
        return QStringLiteral(".so");
#endif
    }

    // splitTopLevel — split on _sep outside strings and (), [], {}
    QStringList splitTopLevel(const QString& _s, QChar _sep) {
        QStringList out;
        QString cur;
        int depth = 0;
        bool str = false, esc = false;
        QChar quote;
        for (const QChar c : _s) {
            if (str) {
                cur += c;
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == quote) str = false;
                continue;
            }
            if (c == '"' || c == '\'' || c == '`') {
                str = true;
                quote = c;
                cur += c;
                continue;
            }
            if (c == '(' || c == '[' || c == '{') ++depth;
            else if (c == ')' || c == ']' || c == '}') --depth;
            if (c == _sep && depth == 0) {
                out << cur;
                cur.clear();
                continue;
            }
            cur += c;
        }
        out << cur;
        return out;
    }

    QStringList paramNames(const QString& _params) {
        static const QRegularExpression id(QStringLiteral("^[A-Za-z_]\\w*$"));
        QStringList out;
        for (QString p : splitTopLevel(_params, ',')) {
            p = p.trimmed();
            if (p.startsWith(QLatin1Char('&'))) p = p.mid(1).trimmed();
            const int eq = p.indexOf('=');
            if (eq >= 0) p = p.left(eq).trimmed();
            if (id.match(p).hasMatch()) out << p;
        }
        return out;
    }

    // stripComments — drop // and /* */ while keeping string literals intact
    QString stripComments(const QString& _line, bool& _block) {
        QString out;
        bool str = false, esc = false;
        QChar quote;
        for (int i = 0; i < _line.size(); ++i) {
            const QChar c = _line[i];
            if (_block) {
                if (c == '*' && i + 1 < _line.size() && _line[i + 1] == '/') {
                    _block = false;
                    ++i;
                }
                continue;
            }
            if (str) {
                out += c;
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == quote) str = false;
                continue;
            }
            if (c == '"' || c == '\'' || c == '`') {
                str = true;
                quote = c;
                out += c;
                continue;
            }
            if (c == '/' && i + 1 < _line.size()) {
                if (_line[i + 1] == '/') break;
                if (_line[i + 1] == '*') {
                    _block = true;
                    ++i;
                    continue;
                }
            }
            out += c;
        }
        return out;
    }

    int braceDelta(const QString& _line) {
        int delta = 0;
        bool str = false, esc = false;
        QChar quote;
        for (const QChar c : _line) {
            if (str) {
                if (esc) esc = false;
                else if (c == '\\') esc = true;
                else if (c == quote) str = false;
                continue;
            }
            if (c == '"' || c == '\'' || c == '`') {
                str = true;
                quote = c;
                continue;
            }
            if (c == '{') ++delta;
            else if (c == '}') --delta;
        }
        return delta;
    }

    bool isLinkBinaryPath(const QString& _path) {
        const QString lower = _path.toLower();
        return lower.endsWith(QLatin1String(".so")) || lower.endsWith(QLatin1String(".dll")) ||
               lower.endsWith(QLatin1String(".dylib"));
    }

    // link docs are named after the target stem: cv.so / cv -> cv.json
    QString jsonPathForLink(const QString& _path) {
        const QFileInfo fi(_path);
        QString base = fi.fileName();
        for (const QString& suffix : {QStringLiteral(".so"), QStringLiteral(".dll"), QStringLiteral(".dylib")})
            if (base.endsWith(suffix)) {
                base.chop(suffix.size());
                break;
            }
        return fi.absolutePath() + QStringLiteral("/") + base + QStringLiteral(".json");
    }

    QString linkSourceName(const QString& _target) {
        const QFileInfo fi(_target);
        const QString base = fi.fileName();
        for (const QString& suffix : {QStringLiteral(".so"), QStringLiteral(".dll"), QStringLiteral(".dylib")})
            if (base.endsWith(suffix)) return base;
        if (!fi.suffix().isEmpty()) return base;
        return base + linkSuffix();
    }

    QString expandLibraryPath(const QString& _expr, const QString& _base) {
        return QString::fromStdString(
            core::project::expand_path(_expr.toStdString(), _base.toStdString()));
    }

} // namespace

void HintProvider::setProject(const QString& _projectDir, const QStringList& _path,
                              const QStringList& _docpath, const QStringList& _userDirs) {
    m_projectDir = _projectDir;
    m_path = _path;
    m_docpath = _docpath;
    m_userDirs = _userDirs;
}

void HintProvider::setLimit(int _entries) {
    m_limit = qMax(0, _entries);
    evict();
}

void HintProvider::clear() {
    for (auto& pool : m_pools) pool.clear();
    m_lru.clear();
    m_total = 0;
    m_links.clear();
    m_imports.clear();
    m_tokens.clear();
    m_aliasHash = 0;
    m_aliasLength = -1;
}

void HintProvider::reload(const QList<QPair<QString, QString>>& _docs) {
    clear();
    for (const auto& doc : _docs) {
        scanAliases(doc.second);
        const QString dir = moduleDirOf(doc.first);
        for (auto it = m_links.constBegin(); it != m_links.constEnd(); ++it)
            cached(Kind::Link, it->path, dir);
        for (auto it = m_imports.constBegin(); it != m_imports.constEnd(); ++it)
            cached(Kind::Import, it->path, dir);
    }
}

QList<CompletionItemData> HintProvider::complete(const QString& _text, const QString& _filePath,
                                                 const QString& _chain, const QString& _partial,
                                                 int _cursorPos) {
    const QString alias = _chain.section(QLatin1Char('.'), 0, 0);
    Kind kind;
    const doc::Document* doc = documentForAlias(_text, _filePath, alias, kind);
    if (!doc) return {};

    const CompletionItemData::Kind itemKind =
        kind == Kind::Link ? CompletionItemData::Link : CompletionItemData::Import;
    const QString& source = doc->source;
    QList<CompletionItemData> out;

    auto appendEntries = [&](const QList<doc::Entry>& _list, QSet<QString>* _seen) {
        for (const doc::Entry& e : _list) {
            if (!_partial.isEmpty() && !e.name.startsWith(_partial, Qt::CaseInsensitive)) continue;
            if (_seen && _seen->contains(e.name)) continue;
            if (_seen) _seen->insert(e.name);
            if (!e.call) {
                CompletionItemData d;
                d.name = e.name;
                if (!e.value.isEmpty()) d.sig = QStringLiteral("= ") + e.value;
                d.desc = doc::shortDesc(e.desc);
                d.kind = itemKind;
                d.source = source;
                d.call = false;
                out.append(d);
                continue;
            }
            if (e.overloads.isEmpty()) {
                CompletionItemData d;
                d.name = e.name;
                d.sig = QStringLiteral("()");
                d.kind = itemKind;
                d.source = source;
                d.call = true;
                out.append(d);
                continue;
            }
            for (const doc::Overload& ov : e.overloads) {
                CompletionItemData d;
                d.name = e.name;
                d.sig = doc::overloadParamsSig(ov, false);
                d.desc = doc::shortDesc(ov.desc);
                d.kind = itemKind;
                for (const doc::Param& p : ov.params) d.params.append(p.placeholder());
                d.source = source;
                d.call = true;
                d.brackets = ov.brackets;
                out.append(d);
            }
        }
    };

    // Level 1: <ns>. -> top-level entries + static named areas + active literal instances
    if (!_chain.contains(QLatin1Char('.'))) {
        appendEntries(doc->entries, nullptr);

        QStringList areaNames = doc->areas.keys();
        areaNames.sort();
        for (const QString& areaName : areaNames) {
            if (!_partial.isEmpty() && !areaName.startsWith(_partial, Qt::CaseInsensitive)) continue;
            CompletionItemData d;
            d.name = areaName;
            d.sig = QStringLiteral("area");
            d.desc = doc::shortDesc(doc->areas.value(areaName).desc);
            d.kind = itemKind;
            d.source = source;
            d.call = false;
            out.append(d);
        }

        if (!doc->spawns.isEmpty()) {
            const hint::SpawnState sp =
                hint::scanDynamicSpawns(_text, m_tokens, _cursorPos, alias, doc->spawns);
            QStringList instNames = sp.bound.keys();
            instNames.sort();
            for (const QString& inst : instNames) {
                if (doc->areas.contains(inst)) continue;
                if (!_partial.isEmpty() && !inst.startsWith(_partial, Qt::CaseInsensitive)) continue;
                const QString proto = sp.bound.value(inst);
                if (!doc->prototypes.contains(proto)) continue;
                CompletionItemData d;
                d.name = inst;
                d.sig = proto;
                d.desc = doc::shortDesc(doc->prototypes.value(proto).desc);
                d.kind = itemKind;
                d.source = source;
                d.call = false;
                out.append(d);
            }
        }
        return out;
    }

    // Level 2: <ns>.<seg>. -> P1 static area -> P2 bound proto -> P3 dynamic union -> P4 wildcard -> P5 empty
    const QString seg = _chain.section(QLatin1Char('.'), 1, 1);
    const auto areaIt = doc->areas.constFind(seg);
    if (areaIt != doc->areas.constEnd()) {
        appendEntries(areaIt->entries, nullptr);
        return out;
    }

    const hint::SpawnState sp =
        hint::scanDynamicSpawns(_text, m_tokens, _cursorPos, alias, doc->spawns);
    const auto boundIt = sp.bound.constFind(seg);
    if (boundIt != sp.bound.constEnd()) {
        const auto protoIt = doc->prototypes.constFind(boundIt.value());
        if (protoIt != doc->prototypes.constEnd()) {
            appendEntries(protoIt->entries, nullptr);
            return out;
        }
    }

    if (sp.hasDynamicSpawn) {
        QSet<QString> seen;
        QStringList protoNames = doc->prototypes.keys();
        protoNames.sort();
        for (const QString& pn : protoNames) appendEntries(doc->prototypes.value(pn).entries, &seen);
        appendEntries(doc->wildcard.entries, &seen);
        return out;
    }

    if (!doc->wildcard.entries.isEmpty()) {
        appendEntries(doc->wildcard.entries, nullptr);
        return out;
    }
    return {};
}

const doc::Entry* HintProvider::resolveEntry(const QString& _text, const QString& _filePath,
                                             const QString& _chain, const QString& _name,
                                             int _cursorPos) {
    const QString alias = _chain.section(QLatin1Char('.'), 0, 0);
    Kind kind;
    const doc::Document* doc = documentForAlias(_text, _filePath, alias, kind);
    if (!doc) return nullptr;

    auto findIn = [&](const QList<doc::Entry>& _list) -> const doc::Entry* {
        for (const doc::Entry& e : _list)
            if (e.name.compare(_name, Qt::CaseInsensitive) == 0) return &e;
        return nullptr;
    };

    if (!_chain.contains(QLatin1Char('.'))) return findIn(doc->entries);

    const QString seg = _chain.section(QLatin1Char('.'), 1, 1);
    const auto areaIt = doc->areas.constFind(seg);
    if (areaIt != doc->areas.constEnd()) return findIn(areaIt->entries);

    const hint::SpawnState sp =
        hint::scanDynamicSpawns(_text, m_tokens, _cursorPos, alias, doc->spawns);
    const auto boundIt = sp.bound.constFind(seg);
    if (boundIt != sp.bound.constEnd()) {
        const auto protoIt = doc->prototypes.constFind(boundIt.value());
        if (protoIt != doc->prototypes.constEnd()) return findIn(protoIt->entries);
    }

    if (sp.hasDynamicSpawn) {
        QStringList protoNames = doc->prototypes.keys();
        protoNames.sort();
        for (const QString& pn : protoNames)
            if (const doc::Entry* e = findIn(doc->prototypes.value(pn).entries)) return e;
        return findIn(doc->wildcard.entries);
    }

    if (!doc->wildcard.entries.isEmpty()) return findIn(doc->wildcard.entries);
    return nullptr;
}

QList<HintProvider::LibraryFile> HintProvider::libraryFiles() const {
    QStringList roots;
    auto add = [&](const QString& _d) {
        if (!_d.isEmpty() && !roots.contains(_d)) roots << _d;
    };
    const QString base = m_projectDir.isEmpty() ? QDir::currentPath() : m_projectDir;
    for (const QString& p : m_userDirs) add(expandLibraryPath(p, base));
    for (const QString& p : m_path) add(p);
    for (const QString& p : m_docpath) add(p);
    if (!m_projectDir.isEmpty()) {
        add(m_projectDir + QStringLiteral("/link"));
        add(m_projectDir + QStringLiteral("/import"));
    }
    for (const auto& p : core::project::system_library_paths())
        add(QString::fromStdString(p));

    QList<LibraryFile> out;
    for (const QString& dir : roots) {
        QDir d(dir);
        if (!d.exists()) continue;
        const QFileInfoList links = d.entryInfoList(
            {QStringLiteral("*.so"), QStringLiteral("*.dll"), QStringLiteral("*.dylib")},
            QDir::Files, QDir::Name);
        for (const QFileInfo& fi : links) {
            const QString path = fi.absoluteFilePath();
            if (!core::meta::has_meta(path.toStdString()) &&
                !QFileInfo(jsonPathForLink(path)).isFile())
                continue;
            out.append({dir, path, fi.fileName(), Kind::Link});
        }
        const QFileInfoList products =
            d.entryInfoList({QStringLiteral("*.axp")}, QDir::Files, QDir::Name);
        for (const QFileInfo& fi : products)
            out.append({dir, fi.absoluteFilePath(), fi.fileName(), Kind::Import});
    }
    return out;
}

const doc::Document* HintProvider::document(Kind _kind, const QString& _absolutePath) {
    const QFileInfo fi(_absolutePath);
    return cached(_kind, fi.absoluteFilePath(), fi.absolutePath());
}

QString HintProvider::documentHtml(Kind _kind, const QString& _absolutePath) {
    const QFileInfo fi(_absolutePath);
    const doc::Document* doc = cached(_kind, fi.absoluteFilePath(), fi.absolutePath());
    if (!doc) {
        if (_kind == Kind::Import && fi.suffix() == QLatin1String("axp")) {
            core::project::axp_view view;
            std::string err;
            if (core::project::unpack_axp(fi.absoluteFilePath().toStdString(), view, err) &&
                !view.has_hint)
                return QStringLiteral("<h2 style=\"color:#fbf1c7\">%1</h2>"
                                      "<p style=\"color:#a89984\">%2</p>")
                    .arg(fi.fileName().toHtmlEscaped(),
                         QCoreApplication::translate("HintProvider",
                                                     "This axp package has no hint documentation")
                             .toHtmlEscaped());
        }
        return {};
    }
    return doc::overviewHtml(fi.fileName(), _absolutePath, doc->entries, doc->areas, doc->prototypes, doc->wildcard);
}

const doc::Document* HintProvider::documentForAlias(const QString& _text, const QString& _filePath,
                                                    const QString& _alias, Kind& _kind) {
    scanAliases(_text);
    QString target;
    const auto linkIt = m_links.constFind(_alias);
    if (linkIt != m_links.constEnd()) {
        _kind = Kind::Link;
        target = linkIt->path;
    } else {
        const auto importIt = m_imports.constFind(_alias);
        if (importIt == m_imports.constEnd()) return nullptr;
        _kind = Kind::Import;
        target = importIt->path;
    }
    return cached(_kind, target, moduleDirOf(_filePath));
}

doc::Document* HintProvider::cached(Kind _kind, const QString& _target, const QString& _moduleDir) {
    const bool absolute = QFileInfo(_target).isAbsolute();
    const QString key = cacheKey(absolute, _kind, _target, _moduleDir);

    if (absolute) {
        const int pool = poolIndex(_kind, Source::Absolute);
        auto it = m_pools[pool].find(key);
        if (it != m_pools[pool].end()) {
            touch(pool, key);
            return &it.value();
        }
    } else {
        for (const Source src : {Source::System, Source::User}) {
            const int pool = poolIndex(_kind, src);
            auto it = m_pools[pool].find(key);
            if (it != m_pools[pool].end()) {
                touch(pool, key);
                return &it.value();
            }
        }
    }

    Source src;
    const QString resolved = resolve(_kind, _target, _moduleDir, src);
    if (resolved.isEmpty()) return nullptr;

    const QString source = _kind == Kind::Link ? linkSourceName(_target) : QFileInfo(resolved).fileName();
    doc::Document doc;
    if (!load(_kind, resolved, source, doc)) return nullptr;
    insert(_kind, src, key, std::move(doc));

    const int pool = poolIndex(_kind, src);
    auto it = m_pools[pool].find(key);
    return it != m_pools[pool].end() ? &it.value() : nullptr;
}

bool HintProvider::load(Kind _kind, const QString& _docPath, const QString& _source, doc::Document& _doc) {
    _doc = doc::Document{};
    _doc.source = _source;

    if (_kind == Kind::Link) {
        if (isLinkBinaryPath(_docPath)) {
            std::string hint;
            if (!core::meta::extract(_docPath.toStdString(), "hint.json", hint)) return false;
            if (!doc::parseDocumentBytes(QByteArray::fromStdString(hint), {}, _doc)) return false;
        } else {
            QFile f(_docPath);
            if (!f.open(QIODevice::ReadOnly)) return false;
            if (!doc::parseDocumentBytes(f.readAll(), {}, _doc)) return false;
        }
    } else {
        core::project::axp_view view;
        std::string err;
        if (core::project::unpack_axp(_docPath.toStdString(), view, err)) {
            if (!view.has_hint) return false;
            if (!doc::parseDocumentBytes(QByteArray::fromStdString(view.hint_text), {}, _doc)) return false;
        } else {
            if (QFileInfo(_docPath).suffix() == QLatin1String("axp")) return false; // corrupt product
            QFile f(_docPath);
            if (!f.open(QIODevice::ReadOnly)) return false;
            scanSource(QString::fromUtf8(f.readAll()), _doc.entries);
            std::stable_sort(_doc.entries.begin(), _doc.entries.end(),
                             [](const doc::Entry& _a, const doc::Entry& _b) { return _a.name < _b.name; });
        }
    }
    return true;
}

QString HintProvider::resolve(Kind _kind, const QString& _target, const QString& _moduleDir, Source& _src) {
    auto hit = [&](const QString& _candidate, Source _sr) -> QString {
        const QFileInfo fi(_candidate);
        if (!fi.isFile()) return {};
        _src = _sr;
        const QString canonical = fi.canonicalFilePath();
        return canonical.isEmpty() ? fi.absoluteFilePath() : canonical;
    };

    struct Root {
        QString dir;
        Source src;
    };
    QList<Root> roots;
    roots.append(Root{_moduleDir, Source::System});
    for (const QString& p : m_path) roots.append(Root{expandLibraryPath(p, _moduleDir), Source::User});
    roots.append(Root{QDir::currentPath(), Source::System});
    for (const QString& p : m_docpath) roots.append(Root{expandLibraryPath(p, _moduleDir), Source::User});
    if (!m_projectDir.isEmpty()) {
        const QString def = m_projectDir + (_kind == Kind::Link ? QStringLiteral("/link") : QStringLiteral("/import"));
        roots.append(Root{def, Source::System});
    }
    for (const QString& p : m_userDirs) roots.append(Root{expandLibraryPath(p, _moduleDir), Source::User});
    for (const auto& p : core::project::system_library_paths())
        roots.append(Root{QString::fromStdString(p), Source::System});

    // link hints: embedded meta in .so/.dll takes precedence, sidecar .json is fallback
    if (_kind == Kind::Link) {
        auto hitLink = [&](const QString& _candidate, Source _sr) -> QString {
            const QString binPath = isLinkBinaryPath(_candidate) ? _candidate : (_candidate + linkSuffix());
            const QString binHit = hit(binPath, _sr);
            if (!binHit.isEmpty() && core::meta::has_meta(binHit.toStdString())) return binHit;
            return hit(jsonPathForLink(_candidate), _sr);
        };
        if (QFileInfo(_target).isAbsolute()) return hitLink(_target, Source::Absolute);
        for (const Root& root : roots) {
            if (root.dir.isEmpty()) continue;
            const QString resolved = hitLink(QDir(root.dir).filePath(_target), root.src);
            if (!resolved.isEmpty()) return resolved;
        }
        return {};
    }

    const QStringList suffixes{QStringLiteral(".axp"), QStringLiteral(".axc")};
    const bool hasSuffix = !QFileInfo(_target).suffix().isEmpty();

    if (QFileInfo(_target).isAbsolute()) {
        QString resolved = hit(_target, Source::Absolute);
        if (!resolved.isEmpty()) return resolved;
        if (!hasSuffix) {
            for (const QString& suffix : suffixes) {
                resolved = hit(_target + suffix, Source::Absolute);
                if (!resolved.isEmpty()) return resolved;
            }
        }
        return {};
    }

    auto lookup = [&](const QString& _rel) -> QString {
        for (const Root& root : roots) {
            if (root.dir.isEmpty()) continue;
            const QString resolved = hit(QDir(root.dir).filePath(_rel), root.src);
            if (!resolved.isEmpty()) return resolved;
        }
        return {};
    };

    QString resolved = lookup(_target);
    if (!resolved.isEmpty()) return resolved;
    if (!hasSuffix) {
        for (const QString& suffix : suffixes) {
            resolved = lookup(_target + suffix);
            if (!resolved.isEmpty()) return resolved;
        }
    }
    return {};
}

void HintProvider::insert(Kind _kind, Source _src, const QString& _key, doc::Document&& _doc) {
    const int pool = poolIndex(_kind, _src);
    auto it = m_pools[pool].find(_key);
    if (it != m_pools[pool].end()) {
        it.value() = std::move(_doc);
        touch(pool, _key);
        return;
    }
    m_pools[pool].insert(_key, std::move(_doc));
    ++m_total;
    m_lru.append({pool, _key});
    evict();
}

void HintProvider::touch(int _pool, const QString& _key) {
    for (int i = 0; i < m_lru.size(); ++i) {
        if (m_lru[i].first == _pool && m_lru[i].second == _key) {
            m_lru.removeAt(i);
            break;
        }
    }
    m_lru.append({_pool, _key});
}

void HintProvider::evict() {
    if (m_limit <= 0) return;
    while (m_total > m_limit && !m_lru.isEmpty()) {
        const QPair<int, QString> oldest = m_lru.takeFirst();
        if (m_pools[oldest.first].remove(oldest.second) > 0) --m_total;
    }
}

void HintProvider::scanAliases(const QString& _text) {
    const quint64 hash = static_cast<quint64>(qHash(_text));
    if (hash == m_aliasHash && _text.size() == m_aliasLength) return;
    m_aliasHash = hash;
    m_aliasLength = _text.size();
    m_links.clear();
    m_imports.clear();

    m_tokens = hint::tokenize(_text).tokens;
    for (const hint::AliasDecl& a : hint::scanAliases(_text, m_tokens)) {
        if (a.isLink) m_links.insert(a.alias, Target{a.path, Kind::Link});
        else m_imports.insert(a.alias, Target{a.path, Kind::Import});
    }
}

QString HintProvider::moduleDirOf(const QString& _filePath) const {
    if (!_filePath.isEmpty()) {
        const QString dir = QFileInfo(_filePath).absolutePath();
        if (!dir.isEmpty()) return dir;
    }
    return m_projectDir.isEmpty() ? QDir::currentPath() : m_projectDir;
}

QString HintProvider::cacheKey(bool _absolute, Kind _kind, const QString& _target, const QString& _moduleDir) const {
    const QChar k = _kind == Kind::Link ? QLatin1Char('l') : QLatin1Char('i');
    if (_absolute) return QStringLiteral("A|") + k + QLatin1Char('|') + QFileInfo(_target).absoluteFilePath();
    return QStringLiteral("R|") + k + QLatin1Char('|') + _target + QLatin1Char('|') + _moduleDir +
           QLatin1Char('|') + m_projectDir;
}

void HintProvider::scanSource(const QString& _text, QList<doc::Entry>& _out) {
    static const QRegularExpression defRe(
        QStringLiteral("^\\s*def\\s+([A-Za-z_]\\w*)\\s*\\((.*)\\)"));
    static const QRegularExpression varRe(QStringLiteral("^\\s*var\\s+(.+)$"));
    static const QRegularExpression idRe(QStringLiteral("^[A-Za-z_]\\w*$"));

    bool block = false;
    int depth = 0;
    for (const QString& raw : _text.split('\n')) {
        const QString line = stripComments(raw, block);
        if (depth == 0) {
            const QRegularExpressionMatch dm = defRe.match(line);
            if (dm.hasMatch()) {
                doc::Entry e;
                e.name = dm.captured(1);
                e.call = true;
                doc::Overload ov;
                for (const QString& rawP : splitTopLevel(dm.captured(2).trimmed(), QLatin1Char(','))) {
                    const QString trimmed = rawP.trimmed();
                    if (trimmed.isEmpty()) continue;
                    doc::Param p;
                    const int eq = trimmed.indexOf(QLatin1Char('='));
                    if (eq >= 0) {
                        p.key = trimmed.left(eq).trimmed();
                        p.defaultVal = trimmed.mid(eq + 1).trimmed();
                    } else {
                        p.key = trimmed;
                    }
                    if (p.key.startsWith(QLatin1Char('&'))) {
                        p.ref = true;
                        p.key = p.key.mid(1).trimmed();
                    }
                    if (!p.key.isEmpty()) ov.params.append(std::move(p));
                }
                e.overloads.append(std::move(ov));
                _out.append(std::move(e));
            } else {
                const QRegularExpressionMatch vm = varRe.match(line);
                if (vm.hasMatch()) {
                    QString decl = vm.captured(1);
                    const int semi = decl.indexOf(QLatin1Char(';'));
                    if (semi >= 0) decl = decl.left(semi);
                    for (QString part : splitTopLevel(decl, QLatin1Char(','))) {
                        part = part.trimmed();
                        const int eq = part.indexOf(QLatin1Char('='));
                        if (eq >= 0) part = part.left(eq).trimmed();
                        if (!idRe.match(part).hasMatch()) continue;
                        doc::Entry e;
                        e.name = part;
                        e.call = false;
                        _out.append(std::move(e));
                    }
                }
            }
        }
        depth += braceDelta(line);
        if (depth < 0) depth = 0;
    }
}

QList<HintProvider::LocalSymbol> HintProvider::scanLocalSymbols(const QString& _text) {
    static const QRegularExpression linkRe(
        QStringLiteral("^\\s*link\\s+\"([^\"]+)\"\\s+as\\s+([A-Za-z_]\\w*)\\s*;"));
    static const QRegularExpression importRe(
        QStringLiteral("^\\s*import\\s+\"([^\"]+)\"\\s+as\\s+([A-Za-z_]\\w*)\\s*;"));
    static const QRegularExpression defRe(
        QStringLiteral("\\bdef\\s+([A-Za-z_]\\w*)\\s*\\(([^\\)]*)\\)"));
    static const QRegularExpression varRe(QStringLiteral("\\bvar\\s+([^;\\{\\}\\n]+)"));
    static const QRegularExpression idRe(QStringLiteral("^[A-Za-z_]\\w*$"));

    QList<LocalSymbol> out;
    QHash<QString, int> seen; // name → index in out
    auto addSym = [&](const QString& _name, const QString& _sig, const QString& _desc,
                      CompletionItemData::Kind _kind, const QString& _source,
                      const QStringList& _params, bool _call, int _line, int _col) {
        auto it = seen.constFind(_name);
        if (it != seen.constEnd()) {
            // upgrade a bare var/param entry if a def with the same name appears
            if (_call && !out[it.value()].item.call) {
                auto& s = out[it.value()];
                s.item.sig = _sig;
                s.item.desc = _desc;
                s.item.kind = _kind;
                s.item.source = _source;
                s.item.params = _params;
                s.item.call = true;
                s.line = _line;
                s.col = _col;
            }
            return;
        }
        LocalSymbol ls;
        ls.item.name = _name;
        ls.item.sig = _sig;
        ls.item.desc = _desc;
        ls.item.kind = _kind;
        ls.item.params = _params;
        ls.item.source = _source;
        ls.item.call = _call;
        ls.line = _line;
        ls.col = _col;
        seen.insert(_name, out.size());
        out.append(std::move(ls));
    };

    bool block = false;
    int lineNo = 0;
    const QStringList lines = _text.split(QLatin1Char('\n'));
    const int limit = qMin(lines.size(), 10000); // guard against huge files
    for (int i = 0; i < limit; ++i) {
        lineNo = i + 1;
        const QString line = stripComments(lines[i], block);
        if (line.trimmed().isEmpty()) continue;

        if (const auto lm = linkRe.match(line); lm.hasMatch()) {
            addSym(lm.captured(2), QString(),
                   QCoreApplication::translate("HintProvider", "link \"%1\", line %2")
                       .arg(lm.captured(1))
                       .arg(lineNo),
                   CompletionItemData::Link, QStringLiteral("link"), {}, false, lineNo,
                   lm.capturedStart(2));
            continue;
        }
        if (const auto im = importRe.match(line); im.hasMatch()) {
            addSym(im.captured(2), QString(),
                   QCoreApplication::translate("HintProvider", "import \"%1\", line %2")
                       .arg(im.captured(1))
                       .arg(lineNo),
                   CompletionItemData::Import, QStringLiteral("import"), {}, false, lineNo,
                   im.capturedStart(2));
            continue;
        }

        auto dit = defRe.globalMatch(line);
        while (dit.hasNext()) {
            const auto dm = dit.next();
            const QString name = dm.captured(1);
            const int nameCol = dm.capturedStart(1);
            const QString rawParams = dm.captured(2).trimmed();
            const QStringList pNames = paramNames(rawParams);
            addSym(name, QLatin1Char('(') + rawParams + QLatin1Char(')'),
                   QCoreApplication::translate("HintProvider", "Defined on line %1").arg(lineNo),
                   CompletionItemData::Variable,
                   QStringLiteral("local"), pNames, true, lineNo, nameCol);
            int pSearch = dm.capturedStart(2);
            for (const QString& p : pNames) {
                const int pCol = line.indexOf(p, pSearch);
                addSym(p, QString(),
                       QCoreApplication::translate("HintProvider", "Parameter, line %1").arg(lineNo),
                       CompletionItemData::Variable, QStringLiteral("local"), {}, false, lineNo,
                       pCol >= 0 ? pCol : nameCol);
                if (pCol >= 0) pSearch = pCol + p.size();
            }
        }

        auto vit = varRe.globalMatch(line);
        while (vit.hasNext()) {
            const auto vm = vit.next();
            int vSearch = vm.capturedStart(1);
            for (QString part : splitTopLevel(vm.captured(1), QLatin1Char(','))) {
                const int rawLen = part.size();
                part = part.trimmed();
                const int eq = part.indexOf(QLatin1Char('='));
                if (eq >= 0) part = part.left(eq).trimmed();
                if (idRe.match(part).hasMatch()) {
                    const int vCol = line.indexOf(part, vSearch);
                    addSym(part, QString(),
                           QCoreApplication::translate("HintProvider", "Variable, line %1").arg(lineNo),
                           CompletionItemData::Variable, QStringLiteral("local"), {}, false, lineNo,
                           vCol >= 0 ? vCol : vSearch);
                }
                vSearch += rawLen + 1;
            }
        }
    }
    return out;
}

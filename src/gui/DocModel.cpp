#include "DocModel.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QSet>

#include <algorithm>

namespace doc {

    namespace {

        QString esc(const QString& _s) {
            return _s.toHtmlEscaped();
        }

        QString jsonScalarToString(const QJsonValue& _v) {
            if (_v.isString()) return QLatin1Char('"') + _v.toString() + QLatin1Char('"');
            if (_v.isBool()) return _v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
            if (_v.isDouble()) {
                const double d = _v.toDouble();
                const qint64 i = static_cast<qint64>(d);
                if (static_cast<double>(i) == d) return QString::number(i);
                return QString::number(d);
            }
            if (_v.isNull()) return QStringLiteral("null");
            if (_v.isArray()) return QString::fromUtf8(QJsonDocument(_v.toArray()).toJson(QJsonDocument::Compact));
            if (_v.isObject()) return QString::fromUtf8(QJsonDocument(_v.toObject()).toJson(QJsonDocument::Compact));
            return {};
        }

        // Parse E2 enum array: elements may be plain strings or {"value": "...", "desc": "..."}.
        QList<EnumOption> parseEnums(const QJsonValue& _v) {
            QList<EnumOption> out;
            if (!_v.isArray()) return out;
            for (const QJsonValue& item : _v.toArray()) {
                if (item.isString()) {
                    out.append({item.toString(), {}});
                } else if (item.isObject()) {
                    const QJsonObject obj = item.toObject();
                    const QString val = obj.value(QStringLiteral("value")).toString();
                    if (!val.isEmpty())
                        out.append({val, obj.value(QStringLiteral("desc")).toString()});
                }
            }
            return out;
        }

        QString enumListHtml(const QList<EnumOption>& _enums, bool _compact) {
            if (_enums.isEmpty()) return {};
            bool anyDesc = false;
            for (const EnumOption& e : _enums) {
                if (!e.desc.isEmpty()) {
                    anyDesc = true;
                    break;
                }
            }
            if (!anyDesc) {
                QStringList pills;
                for (const EnumOption& e : _enums)
                    pills.append(QStringLiteral("<code style=\"color:#b8bb26;font-family:'Fira Code'\">\"%1\"</code>")
                                     .arg(esc(e.value)));
                const QString sep = _compact ? QStringLiteral(" ") : QStringLiteral(" &nbsp;");
                return QStringLiteral("<div style=\"margin-top:2px;color:#928374\">%1</div>")
                    .arg(QCoreApplication::translate("DocModel", "Values: %1").arg(pills.join(sep)));
            }
            QString html = QStringLiteral("<table cellspacing=\"0\" cellpadding=\"2\" style=\"margin-top:2px\">");
            for (const EnumOption& e : _enums) {
                html += QStringLiteral("<tr><td style=\"white-space:nowrap;padding-right:8px\">"
                                       "<code style=\"color:#b8bb26;font-family:'Fira Code'\">\"%1\"</code></td>"
                                       "<td style=\"color:#a89984\">%2</td></tr>")
                            .arg(esc(e.value), esc(e.desc));
            }
            html += QStringLiteral("</table>");
            return html;
        }

        QString paramRowsHtml(const Overload& _ov, bool _compact) {
            if (_ov.params.isEmpty()) return {};
            QString rows;
            for (const Param& p : _ov.params) {
                QString meta = p.displayKey();
                if (!p.type.isEmpty()) meta += QStringLiteral(": ") + p.type;
                if (!p.defaultVal.isEmpty()) meta += QStringLiteral(" = ") + p.defaultVal;
                if (p.optional) meta += QStringLiteral(" (optional)");
                QString descCell = esc(p.desc) + enumListHtml(p.enums, _compact);
                rows += QStringLiteral("<tr><td style=\"color:#ebdbb2;white-space:nowrap;vertical-align:top;padding-right:10px\">"
                                       "<span style=\"font-family:'Fira Code'\">%1</span></td>"
                                       "<td style=\"color:#a89984;vertical-align:top\">%2</td></tr>")
                            .arg(esc(meta), descCell);
            }
            return rows;
        }

        QString overloadBlockHtml(const QString& _displayName, const Overload& _ov, bool _compact) {
            QString html = QStringLiteral("<p style=\"font-family:'Fira Code';color:#83a598;margin:%1\">%2</p>")
                               .arg(_compact ? QStringLiteral("2px 0") : QStringLiteral("6px 0"),
                                    esc(overloadSig(_displayName, _ov, true)));
            if (!_ov.desc.isEmpty())
                html += QStringLiteral("<p style=\"color:#ebdbb2;margin:%1\">%2</p>")
                            .arg(_compact ? QStringLiteral("2px 0") : QStringLiteral("4px 0"),
                                 esc(_ov.desc));
            const QString rows = paramRowsHtml(_ov, _compact);
            if (!rows.isEmpty())
                html += QStringLiteral("<table width=\"100%\" cellspacing=\"0\" cellpadding=\"%1\">%2</table>")
                            .arg(_compact ? QStringLiteral("2") : QStringLiteral("3"), rows);
            if (_ov.hasRet) {
                html += QStringLiteral("<p style=\"color:#d5c4a1;margin:%1\">→ <span style=\"font-family:'Fira Code'\">%2</span>%3</p>")
                            .arg(_compact ? QStringLiteral("2px 0") : QStringLiteral("6px 0"),
                                 esc(_ov.retType),
                                 _ov.retDesc.isEmpty() ? QString() : QStringLiteral(" — ") + esc(_ov.retDesc));
            }
            return html;
        }

        QString overviewRowHtml(const Entry& _e) {
            QString sig, desc;
            if (_e.call) {
                if (_e.overloads.isEmpty()) {
                    sig = _e.displayName() + QStringLiteral("()");
                } else {
                    sig = overloadSig(_e.displayName(), _e.overloads.front(), true);
                    desc = _e.overloads.front().desc;
                }
            } else {
                sig = _e.displayName();
                if (!_e.value.isEmpty()) sig += QStringLiteral(" = ") + _e.value;
                else if (!_e.type.isEmpty()) sig += QStringLiteral(": ") + _e.type;
                desc = _e.desc;
            }
            QString row = QStringLiteral("<p style=\"margin:4px 0\"><span style=\"color:#83a598;font-family:'Fira Code'\">%1</span>")
                              .arg(esc(sig));
            if (!desc.isEmpty())
                row += QStringLiteral("<br><span style=\"color:#a89984\">%1</span>").arg(esc(desc));
            return row + QStringLiteral("</p>");
        }

        bool isIdChar(QChar _c) {
            return _c.isLetterOrNumber() || _c == QLatin1Char('_') || _c == QLatin1Char('$');
        }

        int effectiveParamIndex(const Overload& _ov, int _argIndex) {
            if (_ov.params.isEmpty() || _argIndex < 0) return -1;
            if (_argIndex < _ov.params.size()) return _argIndex;
            if (_ov.params.last().isVariadic()) return _ov.params.size() - 1;
            return -1;
        }

        void parseOverloadList(const QJsonObject& _funcs, const QString& _prefix, Entry::Kind _kind, QList<Entry>& _out) {
            for (auto it = _funcs.begin(); it != _funcs.end(); ++it) {
                Entry e;
                e.kind = _kind;
                e.name = it.key();
                e.prefix = _prefix;
                e.call = true;
                const QJsonArray ovs = it.value().toArray();
                for (const QJsonValue& ovVal : ovs) {
                    const QJsonObject o = ovVal.toObject();
                    Overload ov;
                    ov.desc = o.value(QStringLiteral("desc")).toString();
                    ov.brackets = o.value(QStringLiteral("brackets")).toString();
                    for (const QJsonValue& pv : o.value(QStringLiteral("param")).toArray()) {
                        const QJsonObject po = pv.toObject();
                        Param p;
                        p.key = po.value(QStringLiteral("key")).toString().trimmed();
                        p.ref = po.value(QStringLiteral("ref")).toBool();
                        if (p.key.startsWith(QLatin1Char('&'))) {
                            p.ref = true;
                            p.key = p.key.mid(1).trimmed();
                        }
                        p.type = po.value(QStringLiteral("type")).toString();
                        p.desc = po.value(QStringLiteral("desc")).toString();
                        p.optional = po.value(QStringLiteral("optional")).toBool();
                        if (po.contains(QStringLiteral("default")))
                            p.defaultVal = jsonScalarToString(po.value(QStringLiteral("default")));
                        if (po.contains(QStringLiteral("enum")))
                            p.enums = parseEnums(po.value(QStringLiteral("enum")));
                        ov.params.append(std::move(p));
                    }
                    if (o.contains(QStringLiteral("ret")) && o.value(QStringLiteral("ret")).isObject()) {
                        const QJsonObject ret = o.value(QStringLiteral("ret")).toObject();
                        ov.hasRet = true;
                        ov.retType = ret.value(QStringLiteral("type")).toString();
                        ov.retDesc = ret.value(QStringLiteral("desc")).toString();
                    }
                    if (o.contains(QStringLiteral("spawn")) && o.value(QStringLiteral("spawn")).isObject()) {
                        const QJsonObject sp = o.value(QStringLiteral("spawn")).toObject();
                        ov.spawn.proto = sp.value(QStringLiteral("proto")).toString();
                        ov.spawn.argIndex = sp.value(QStringLiteral("arg")).toInt(-1);
                    }
                    e.overloads.append(std::move(ov));
                }
                _out.append(std::move(e));
            }
        }

        Area parseArea(const QJsonObject& _obj, const QString& _prefix) {
            Area a;
            a.desc = _obj.value(QStringLiteral("desc")).toString();
            parseFunctions(_obj, _prefix, a.entries);
            parseDefines(_obj, _prefix, a.entries);
            parseVariables(_obj, _prefix, a.entries);
            return a;
        }

    } // namespace

    QString shortDesc(const QString& _desc, int _maxLen) {
        QString s = _desc.trimmed();
        s.replace(QLatin1Char('\n'), QLatin1Char(' ')).replace(QLatin1Char('\r'), QLatin1Char(' '));
        if (_maxLen > 3 && s.size() > _maxLen) s = s.left(_maxLen - 3) + QStringLiteral("...");
        return s;
    }

    QString paramSig(const Param& _p, bool _withDefault) {
        QString part = _p.displayKey();
        if (!_p.type.isEmpty() && !_p.isVariadic()) part += QStringLiteral(": ") + _p.type;
        if (_withDefault && !_p.defaultVal.isEmpty()) part += QStringLiteral(" = ") + _p.defaultVal;
        if (_p.optional) part = QLatin1Char('[') + part + QLatin1Char(']');
        return part;
    }

    QString overloadParamsSig(const Overload& _ov, bool _withDefault) {
        QStringList parts;
        for (const Param& p : _ov.params) parts.append(paramSig(p, _withDefault));
        const QChar open = _ov.brackets.size() == 2 ? _ov.brackets[0] : QLatin1Char('(');
        const QChar close = _ov.brackets.size() == 2 ? _ov.brackets[1] : QLatin1Char(')');
        QString sig = open + parts.join(QStringLiteral(", ")) + close;
        if (_ov.hasRet && !_ov.retType.isEmpty()) sig += QStringLiteral(" → ") + _ov.retType;
        return sig;
    }

    QString overloadSig(const QString& _displayName, const Overload& _ov, bool _withDefault) {
        return _displayName + overloadParamsSig(_ov, _withDefault);
    }

    QString entrySearchText(const Entry& _e) {
        QStringList parts{_e.name};
        if (!_e.prefix.isEmpty()) parts.append(_e.displayName());
        if (!_e.desc.isEmpty()) parts.append(_e.desc);
        for (const Overload& ov : _e.overloads) {
            if (!ov.desc.isEmpty()) parts.append(ov.desc);
            for (const Param& p : ov.params) {
                if (!p.key.isEmpty()) parts.append(p.key);
                if (!p.type.isEmpty()) parts.append(p.type);
                if (!p.desc.isEmpty()) parts.append(p.desc);
                for (const EnumOption& en : p.enums) {
                    parts.append(en.value);
                    if (!en.desc.isEmpty()) parts.append(en.desc);
                }
            }
            if (!ov.retType.isEmpty()) parts.append(ov.retType);
            if (!ov.retDesc.isEmpty()) parts.append(ov.retDesc);
        }
        return parts.join(QLatin1Char(' ')).toLower();
    }

    void parseFunctions(const QJsonObject& _root, const QString& _prefix, QList<Entry>& _out) {
        parseOverloadList(_root.value(QStringLiteral("functions")).toObject(), _prefix, Entry::Kind::Function, _out);
    }

    void parseDefines(const QJsonObject& _root, const QString& _prefix, QList<Entry>& _out) {
        const QJsonObject defs = _root.value(QStringLiteral("defines")).toObject();
        for (auto it = defs.begin(); it != defs.end(); ++it) {
            const QJsonObject d = it.value().toObject();
            Entry e;
            e.kind = Entry::Kind::Define;
            e.name = it.key();
            e.prefix = _prefix;
            e.type = d.value(QStringLiteral("type")).toString();
            if (d.contains(QStringLiteral("value")))
                e.value = jsonScalarToString(d.value(QStringLiteral("value")));
            e.desc = d.value(QStringLiteral("desc")).toString();
            e.call = false;
            _out.append(std::move(e));
        }
    }

    void parseVariables(const QJsonObject& _root, const QString& _prefix, QList<Entry>& _out) {
        const QJsonObject vars = _root.value(QStringLiteral("variables")).toObject();
        for (auto it = vars.begin(); it != vars.end(); ++it) {
            const QJsonObject v = it.value().toObject();
            Entry e;
            e.kind = Entry::Kind::Variable;
            e.name = it.key();
            e.prefix = _prefix;
            e.type = v.value(QStringLiteral("type")).toString();
            e.desc = v.value(QStringLiteral("desc")).toString();
            e.call = false;
            _out.append(std::move(e));
        }
    }

    void parseKeywords(const QJsonObject& _root, QList<Entry>& _out) {
        const QJsonObject kws = _root.value(QStringLiteral("keywords")).toObject();
        for (auto it = kws.begin(); it != kws.end(); ++it) {
            Entry e;
            e.kind = Entry::Kind::Keyword;
            e.name = it.key();
            e.call = false;
            for (const QJsonValue& fv : it.value().toArray()) {
                const QJsonObject fo = fv.toObject();
                KeywordForm kf;
                kf.sig = fo.value(QStringLiteral("sig")).toString();
                kf.desc = fo.value(QStringLiteral("desc")).toString();
                if (!kf.sig.isEmpty() || !kf.desc.isEmpty()) e.forms.append(std::move(kf));
            }
            _out.append(std::move(e));
        }
    }

    void parseLiterals(const QJsonObject& _root, QList<Entry>& _out) {
        const QJsonObject lits = _root.value(QStringLiteral("literals")).toObject();
        for (auto it = lits.begin(); it != lits.end(); ++it) {
            Entry e;
            e.kind = Entry::Kind::Literal;
            e.name = it.key();
            e.call = false;
            if (it.value().isObject()) {
                const QJsonObject lo = it.value().toObject();
                e.type = lo.value(QStringLiteral("type")).toString();
                e.desc = lo.value(QStringLiteral("desc")).toString();
            }
            _out.append(std::move(e));
        }
    }

    void parseBuiltins(const QJsonObject& _root, QList<Entry>& _out) {
        parseOverloadList(_root.value(QStringLiteral("builtins")).toObject(), {}, Entry::Kind::Builtin, _out);
    }

    void parseDocument(const QJsonObject& _root, const QString& _prefix, Document& _out) {
        parseFunctions(_root, _prefix, _out.entries);
        parseDefines(_root, _prefix, _out.entries);
        parseVariables(_root, _prefix, _out.entries);
        parseKeywords(_root, _out.keywords);
        parseLiterals(_root, _out.literals);
        parseBuiltins(_root, _out.builtins);

        const QJsonObject areas = _root.value(QStringLiteral("areas")).toObject();
        for (auto it = areas.begin(); it != areas.end(); ++it) {
            const QJsonObject obj = it.value().toObject();
            if (obj.isEmpty()) continue;
            Area a = parseArea(obj, _prefix);
            if (it.key() == QLatin1String("*")) _out.wildcard = std::move(a);
            else _out.areas.insert(it.key(), std::move(a));
        }

        const QJsonObject protos = _root.value(QStringLiteral("prototypes")).toObject();
        for (auto it = protos.begin(); it != protos.end(); ++it) {
            const QJsonObject obj = it.value().toObject();
            if (obj.isEmpty()) continue;
            _out.prototypes.insert(it.key(), parseArea(obj, _prefix));
        }

        auto sortEntries = [](QList<Entry>& _list) {
            std::stable_sort(_list.begin(), _list.end(),
                             [](const Entry& _a, const Entry& _b) { return _a.name < _b.name; });
        };
        sortEntries(_out.entries);
        sortEntries(_out.keywords);
        sortEntries(_out.literals);
        sortEntries(_out.builtins);
        for (auto it = _out.areas.begin(); it != _out.areas.end(); ++it) sortEntries(it.value().entries);
        for (auto it = _out.prototypes.begin(); it != _out.prototypes.end(); ++it) sortEntries(it.value().entries);
        sortEntries(_out.wildcard.entries);

        // Index spawn rules from top-level functions for fast dynamic-area resolution.
        for (const Entry& e : _out.entries) {
            if (!e.call) continue;
            for (const Overload& ov : e.overloads) {
                if (ov.spawn.valid()) _out.spawns[e.name].append(ov.spawn);
            }
        }
    }

    bool parseDocumentBytes(const QByteArray& _bytes, const QString& _prefix, Document& _out) {
        QJsonParseError err;
        const QJsonDocument jd = QJsonDocument::fromJson(_bytes, &err);
        if (err.error != QJsonParseError::NoError || !jd.isObject()) return false;
        parseDocument(jd.object(), _prefix, _out);
        return true;
    }

    QString entryDetailHtml(const Entry& _e) {
        QString html = QStringLiteral("<h2 style=\"color:#fbf1c7\">%1</h2>").arg(esc(_e.displayName()));
        if (!_e.call) {
            QString meta = _e.type;
            if (!_e.value.isEmpty())
                meta += (meta.isEmpty() ? QString() : QStringLiteral(" = ")) + _e.value;
            if (!meta.isEmpty())
                html += QStringLiteral("<p style=\"font-family:'Fira Code';color:#83a598\">%1</p>").arg(esc(meta));
            if (!_e.desc.isEmpty())
                html += QStringLiteral("<p style=\"color:#ebdbb2\">%1</p>").arg(esc(_e.desc));
            return html;
        }
        if (_e.overloads.isEmpty()) {
            html += QStringLiteral("<p style=\"font-family:'Fira Code';color:#83a598\">%1()</p>")
                        .arg(esc(_e.displayName()));
            return html;
        }
        for (int i = 0; i < _e.overloads.size(); ++i) {
            if (i > 0) html += QStringLiteral("<hr style=\"border:none;border-top:1px solid #504945\">");
            html += overloadBlockHtml(_e.displayName(), _e.overloads[i], false);
        }
        return html;
    }

    QString overviewHtml(const QString& _title, const QString& _subtitle,
                         const QList<Entry>& _entries,
                         const QHash<QString, Area>& _areas,
                         const QHash<QString, Area>& _prototypes,
                         const Area& _wildcard) {
        QString html = QStringLiteral("<h2 style=\"color:#fbf1c7\">%1</h2>").arg(esc(_title));
        if (!_subtitle.isEmpty())
            html += QStringLiteral("<p style=\"color:#928374\">%1</p>").arg(esc(_subtitle));
        if (_entries.isEmpty() && _areas.isEmpty() && _prototypes.isEmpty() && _wildcard.entries.isEmpty())
            html += QStringLiteral("<p style=\"color:#a89984\">%1</p>")
                        .arg(esc(QCoreApplication::translate("DocModel", "(No entries)")));
        for (const Entry& e : _entries) html += overviewRowHtml(e);
        QStringList areaNames = _areas.keys();
        areaNames.sort();
        for (const QString& area : areaNames) {
            const Area& a = _areas.value(area);
            html += QStringLiteral("<h3 style=\"color:#fbf1c7\">area: %1</h3>").arg(esc(area));
            if (!a.desc.isEmpty())
                html += QStringLiteral("<p style=\"color:#928374\">%1</p>").arg(esc(a.desc));
            for (const Entry& e : a.entries) html += overviewRowHtml(e);
        }
        QStringList protoNames = _prototypes.keys();
        protoNames.sort();
        for (const QString& proto : protoNames) {
            const Area& p = _prototypes.value(proto);
            html += QStringLiteral("<h3 style=\"color:#fbf1c7\">dynamic: %1</h3>").arg(esc(proto));
            if (!p.desc.isEmpty())
                html += QStringLiteral("<p style=\"color:#928374\">%1</p>").arg(esc(p.desc));
            for (const Entry& e : p.entries) html += overviewRowHtml(e);
        }
        if (!_wildcard.entries.isEmpty()) {
            html += QStringLiteral("<h3 style=\"color:#fbf1c7\">area: *</h3>");
            if (!_wildcard.desc.isEmpty())
                html += QStringLiteral("<p style=\"color:#928374\">%1</p>").arg(esc(_wildcard.desc));
            for (const Entry& e : _wildcard.entries) html += overviewRowHtml(e);
        }
        return html;
    }

    QString hoverHtml(const QList<const Entry*>& _entries, const QString& _fontFamily, int _fontSizePt) {
        if (_entries.isEmpty()) return {};
        const int sz = _fontSizePt > 0 ? _fontSizePt : 11;
        QString html = QStringLiteral("<style>"
                                      "body{font-family:'%1';font-size:%2pt;color:#ebdbb2}"
                                      "p{margin:2px 0}"
                                      "table{border-collapse:collapse}"
                                      "</style><body>")
                           .arg(esc(_fontFamily))
                           .arg(sz);
        for (int i = 0; i < _entries.size(); ++i) {
            const Entry* e = _entries[i];
            if (!e) continue;
            if (i > 0) html += QStringLiteral("<hr style=\"border:none;border-top:1px solid #504945\">");
            if (!e->call) {
                QString head = e->displayName();
                if (!e->value.isEmpty()) head += QStringLiteral(" = ") + e->value;
                else if (!e->type.isEmpty()) head += QStringLiteral(": ") + e->type;
                html += QStringLiteral("<p style=\"font-family:'Fira Code';font-weight:bold;color:#83a598\">%1</p>")
                            .arg(esc(head));
                if (!e->desc.isEmpty())
                    html += QStringLiteral("<p style=\"color:#a89984\">%1</p>").arg(esc(e->desc));
                continue;
            }
            if (e->overloads.isEmpty()) {
                html += QStringLiteral("<p style=\"font-family:'Fira Code';font-weight:bold;color:#83a598\">%1()</p>")
                            .arg(esc(e->displayName()));
                continue;
            }
            for (int j = 0; j < e->overloads.size(); ++j) {
                if (j > 0) html += QStringLiteral("<hr style=\"border:none;border-top:1px solid #504945\">");
                html += overloadBlockHtml(e->displayName(), e->overloads[j], true);
            }
        }
        html += QStringLiteral("</body>");
        return html;
    }

    QString signatureHelpHtml(const Entry& _e, int _activeParam, const QString& _fontFamily, int _fontSizePt) {
        if (!_e.call) return {};
        const int sz = _fontSizePt > 0 ? _fontSizePt : 11;
        QString html = QStringLiteral("<style>"
                                      "body{font-family:'%1';font-size:%2pt;color:#ebdbb2}"
                                      "p{margin:2px 0}"
                                      "table{border-collapse:collapse}"
                                      "</style><body>")
                           .arg(esc(_fontFamily))
                           .arg(sz);
        if (_e.overloads.isEmpty()) {
            html += QStringLiteral("<p style=\"font-family:'Fira Code';color:#83a598\">%1()</p></body>")
                        .arg(esc(_e.displayName()));
            return html;
        }

        for (int oi = 0; oi < _e.overloads.size(); ++oi) {
            const Overload& ov = _e.overloads[oi];
            if (oi > 0) html += QStringLiteral("<hr style=\"border:none;border-top:1px solid #504945\">");
            const int activeIdx = effectiveParamIndex(ov, _activeParam);

            QStringList sigParts;
            for (int pi = 0; pi < ov.params.size(); ++pi) {
                const QString part = esc(paramSig(ov.params[pi], true));
                if (pi == activeIdx)
                    sigParts.append(QStringLiteral("<b style=\"color:#fabd2f;text-decoration:underline\">%1</b>").arg(part));
                else
                    sigParts.append(part);
            }
            QString sigHtml = QStringLiteral("<span style=\"color:#83a598\">%1</span>(%2)")
                                  .arg(esc(_e.displayName()), sigParts.join(QStringLiteral(", ")));
            if (ov.hasRet && !ov.retType.isEmpty())
                sigHtml += QStringLiteral(" <span style=\"color:#d5c4a1\">→ %1</span>").arg(esc(ov.retType));
            html += QStringLiteral("<p style=\"font-family:'Fira Code'\">%1</p>").arg(sigHtml);

            if (activeIdx >= 0) {
                const Param& ap = ov.params[activeIdx];
                QString detail = QStringLiteral("<b style=\"color:#fabd2f\">%1</b>").arg(esc(ap.displayKey()));
                if (!ap.desc.isEmpty()) detail += QStringLiteral(": ") + esc(ap.desc);
                html += QStringLiteral("<p style=\"color:#ebdbb2\">%1</p>").arg(detail);
                html += enumListHtml(ap.enums, true);
            } else if (!ov.desc.isEmpty()) {
                html += QStringLiteral("<p style=\"color:#a89984\">%1</p>").arg(esc(ov.desc));
            }
        }
        html += QStringLiteral("</body>");
        return html;
    }

    CallContext analyzeCallContext(const QString& _textBeforeCursor) {
        CallContext ctx;
        const int n = _textBeforeCursor.size();
        if (n == 0) return ctx;

        // Scan the current line forward to detect if cursor is inside a string literal or comment.
        const int lineStart = _textBeforeCursor.lastIndexOf(QLatin1Char('\n')) + 1;
        bool inStr = false;
        bool escChar = false;
        QChar quote;
        int strStart = -1;
        for (int i = lineStart; i < n; ++i) {
            const QChar c = _textBeforeCursor[i];
            if (inStr) {
                if (escChar) escChar = false;
                else if (c == QLatin1Char('\\')) escChar = true;
                else if (c == quote) {
                    inStr = false;
                    strStart = -1;
                }
                continue;
            }
            if (c == QLatin1Char('/') && i + 1 < n && _textBeforeCursor[i + 1] == QLatin1Char('/'))
                return ctx; // inside line comment
            if (c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')) {
                inStr = true;
                quote = c;
                strStart = i;
            }
        }

        int scanEnd = n;
        if (inStr) {
            ctx.inString = true;
            ctx.quote = quote;
            ctx.stringPrefix = _textBeforeCursor.mid(strStart + 1);
            scanEnd = strStart;
        }

        // Scan backwards from scanEnd to locate the enclosing unmatched '('.
        int depth = 0;
        int commas = 0;
        int openParen = -1;
        for (int i = scanEnd - 1; i >= 0; --i) {
            const QChar c = _textBeforeCursor[i];
            if (c == QLatin1Char('"') || c == QLatin1Char('\'') || c == QLatin1Char('`')) {
                const QChar q = c;
                --i;
                while (i >= 0) {
                    if (_textBeforeCursor[i] == q) {
                        int bs = 0;
                        for (int k = i - 1; k >= 0 && _textBeforeCursor[k] == QLatin1Char('\\'); --k) ++bs;
                        if (bs % 2 == 0) break;
                    }
                    --i;
                }
                continue;
            }
            if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}')) {
                ++depth;
            } else if (c == QLatin1Char('(')) {
                if (depth == 0) {
                    openParen = i;
                    break;
                }
                --depth;
            } else if (c == QLatin1Char('[') || c == QLatin1Char('{')) {
                if (depth == 0) return {}; // inside [...] or {...}, not directly a call arg
                --depth;
            } else if (c == QLatin1Char(',') && depth == 0) {
                ++commas;
            } else if (c == QLatin1Char(';') && depth == 0) {
                return {}; // crossed a statement boundary
            }
        }

        if (openParen < 0) return {};

        int end = openParen;
        while (end > 0 && _textBeforeCursor[end - 1].isSpace()) --end;
        int start = end;
        while (start > 0 && isIdChar(_textBeforeCursor[start - 1])) --start;
        if (start == end) return {};

        ctx.funcName = _textBeforeCursor.mid(start, end - start);
        if (start > 0 && _textBeforeCursor[start - 1] == QLatin1Char('.')) {
            int cStart = start - 1;
            while (cStart > 0 && (isIdChar(_textBeforeCursor[cStart - 1]) || _textBeforeCursor[cStart - 1] == QLatin1Char('.')))
                --cStart;
            ctx.chain = _textBeforeCursor.mid(cStart, start - 1 - cStart);
        }
        ctx.argIndex = commas;
        ctx.valid = true;
        return ctx;
    }

    QList<EnumOption> enumOptionsFor(const Entry& _e, int _argIndex, const QString& _prefix) {
        QList<EnumOption> out;
        QSet<QString> seen;
        for (const Overload& ov : _e.overloads) {
            const int idx = effectiveParamIndex(ov, _argIndex);
            if (idx < 0) continue;
            for (const EnumOption& opt : ov.params[idx].enums) {
                if (!_prefix.isEmpty() && !opt.value.startsWith(_prefix, Qt::CaseInsensitive)) continue;
                if (seen.contains(opt.value)) continue;
                seen.insert(opt.value);
                out.append(opt);
            }
        }
        return out;
    }

} // namespace doc

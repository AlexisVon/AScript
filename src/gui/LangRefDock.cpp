#include "LangRefDock.h"

#include "HintProvider.h"
#include "Settings.h"
#include "core/core.h"

#include <QCoreApplication>
#include <QFont>
#include <QLineEdit>
#include <QScrollBar>
#include <QSet>
#include <QSplitter>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

#include <algorithm>
#include <exception>
#include <functional>

namespace {

    constexpr int kKind = Qt::UserRole;
    constexpr int kData = Qt::UserRole + 1;
    constexpr int kBlock = Qt::UserRole + 2;

    enum Kind { KRoot = -1,
                KChapter = 0,
                KSection = 1,
                KFunction = 2,
                KModule = 3,
                KLibraryLink = 4,
                KLibraryImport = 5,
                KLibArea = 6,
                KLibSymbol = 7 };

    QString esc(const QString& _s) {
        return _s.toHtmlEscaped();
    }

    QString str(const alx::json_object& _o, const char* _key) {
        return _o.contain(_key) ? QString::fromStdString(_o.value(_key).to<std::string>()) : QString();
    }

    long long jint(const alx::json_object& _o, const char* _key, long long _def = 0) {
        return _o.contain(_key) ? _o.value(_key).to_intg(_def) : _def;
    }

    // Inline markup: `code` and **bold** (bold may contain code); everything else literal.
    QString inlineHtml(const QString& _s) {
        QString out, plain;
        auto flush = [&] {
            if (plain.isEmpty()) return;
            out += esc(plain);
            plain.clear();
        };
        int i = 0;
        while (i < _s.size()) {
            if (_s[i] == QLatin1Char('`')) {
                const int j = _s.indexOf(QLatin1Char('`'), i + 1);
                if (j < 0) {
                    plain += _s.mid(i);
                    break;
                }
                flush();
                out += QStringLiteral("<code>") + esc(_s.mid(i + 1, j - i - 1)) +
                       QStringLiteral("</code>");
                i = j + 1;
                continue;
            }
            if (_s.mid(i, 2) == QLatin1String("**")) {
                const int j = _s.indexOf(QLatin1String("**"), i + 2);
                if (j < 0) {
                    plain += _s.mid(i);
                    break;
                }
                flush();
                out += QStringLiteral("<b>") + inlineHtml(_s.mid(i + 2, j - i - 2)) +
                       QStringLiteral("</b>");
                i = j + 2;
                continue;
            }
            plain += _s[i];
            ++i;
        }
        flush();
        return out;
    }

    QString inlinePlain(const QString& _s) {
        QString out;
        int i = 0;
        while (i < _s.size()) {
            if (_s[i] == QLatin1Char('`')) {
                const int j = _s.indexOf(QLatin1Char('`'), i + 1);
                if (j < 0) {
                    out += _s.mid(i);
                    break;
                }
                out += _s.mid(i + 1, j - i - 1);
                i = j + 1;
                continue;
            }
            if (_s.mid(i, 2) == QLatin1String("**")) {
                const int j = _s.indexOf(QLatin1String("**"), i + 2);
                if (j < 0) {
                    out += _s.mid(i);
                    break;
                }
                out += inlinePlain(_s.mid(i + 2, j - i - 2));
                i = j + 2;
                continue;
            }
            out += _s[i];
            ++i;
        }
        return out;
    }

    QString jtext(const alx::json_value& _v) {
        return QString::fromStdString(_v.to<std::string>());
    }

    QString blockHtml(const alx::json_value& _value, int _index) {
        const auto& b = _value.to<alx::json_object>();
        const QString type = str(b, "type");
        const QString anchor = QStringLiteral("<a name=\"b%1\"></a>").arg(_index);

        if (type == QLatin1String("heading")) {
            const int tag = std::clamp(static_cast<int>(jint(b, "level", 1)), 1, 3);
            return anchor + QStringLiteral("<h%1>%2</h%1>").arg(tag).arg(inlineHtml(str(b, "text")));
        }
        if (type == QLatin1String("paragraph"))
            return QStringLiteral("<p>%1</p>").arg(inlineHtml(str(b, "text")));
        if (type == QLatin1String("quote"))
            return QStringLiteral("<p style=\"margin-left:24px\">%1</p>")
                .arg(inlineHtml(str(b, "text")));
        if (type == QLatin1String("code")) {
            QStringList lines;
            for (const alx::json_value* line : b.value("lines").to<alx::json_array>())
                lines.append(esc(jtext(*line)));
            return QStringLiteral("<pre>%1</pre>").arg(lines.join(QLatin1Char('\n')));
        }
        if (type == QLatin1String("table")) {
            const auto& rows = b.value("rows").to<alx::json_array>();
            QStringList align;
            if (b.contain("align"))
                for (const alx::json_value* a : b.value("align").to<alx::json_array>())
                    align.append(jtext(*a));
            QString html = QStringLiteral("<table border=\"1\" cellspacing=\"0\" cellpadding=\"4\" "
                                          "width=\"100%\">");
            for (int r = 0; r < static_cast<int>(rows.size()); ++r) {
                const auto& cells = rows[r].to<alx::json_array>();
                html += QStringLiteral("<tr>");
                for (int c = 0; c < static_cast<int>(cells.size()); ++c) {
                    const QString tag = r == 0 ? QStringLiteral("th") : QStringLiteral("td");
                    const QString attr = c < align.size()
                                             ? QStringLiteral(" align=\"%1\"").arg(align[c])
                                             : QString();
                    html += QStringLiteral("<%1%2>%3</%1>").arg(tag, attr, inlineHtml(jtext(cells[c])));
                }
                html += QStringLiteral("</tr>");
            }
            return html + QStringLiteral("</table>");
        }
        if (type == QLatin1String("list")) {
            const bool ordered = b.contain("ordered") && b.value("ordered").to_bool();
            const QString tag = ordered ? QStringLiteral("ol") : QStringLiteral("ul");
            QString html = QStringLiteral("<%1>").arg(tag);
            for (const alx::json_value* item : b.value("items").to<alx::json_array>())
                html += QStringLiteral("<li>%1</li>").arg(inlineHtml(jtext(*item)));
            return html + QStringLiteral("</%1>").arg(tag);
        }

        Q_ASSERT_X(false, "LangRefDock::blockHtml", "unknown block type");
        return QStringLiteral("<p style=\"color:#fb4934\">%1</p>")
            .arg(esc(QCoreApplication::translate("LangRefDock", "Unknown block type: %1").arg(type)));
    }

    QString entryTooltip(const doc::Entry& _e) {
        if (_e.call) {
            if (!_e.overloads.isEmpty()) {
                if (!_e.overloads.front().desc.isEmpty()) return _e.overloads.front().desc;
                return doc::overloadSig(_e.displayName(), _e.overloads.front(), true);
            }
            return _e.displayName() + QStringLiteral("()");
        }
        if (!_e.desc.isEmpty()) return _e.desc;
        return _e.value.isEmpty() ? _e.displayName() : _e.displayName() + QStringLiteral(" = ") + _e.value;
    }

} // namespace

LangRefDock::LangRefDock(QWidget* parent)
    : QWidget(parent) {
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search functions / chapters..."));
    m_search->setClearButtonEnabled(true);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setUniformRowHeights(true);
    m_tree->setMinimumWidth(140);

    m_view = new QTextBrowser(this);
    m_view->setOpenExternalLinks(true);
    m_view->setLineWrapMode(QTextEdit::WidgetWidth);
    m_view->document()->setDocumentMargin(10);

    auto* split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(m_tree);
    split->addWidget(m_view);
    split->setStretchFactor(0, 0);
    split->setStretchFactor(1, 1);
    split->setSizes({180, 420});

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(4, 4, 4, 4);
    lay->setSpacing(4);
    lay->addWidget(m_search);
    lay->addWidget(split);
    applySettings();

    connect(m_search, &QLineEdit::textChanged, this, &LangRefDock::filterTree);
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        QTreeWidgetItem* cur = m_tree->currentItem();
        const int curKind = cur ? cur->data(0, kKind).toInt() : KRoot;
        if (!cur || cur->isHidden() || (curKind != KFunction && curKind != KLibSymbol)) cur = nullptr;
        if (!cur)
            for (int i = 0; i < m_tree->topLevelItemCount() && !cur; ++i)
                cur = firstVisibleFunction(m_tree->topLevelItem(i));
        if (cur) {
            m_tree->setCurrentItem(cur);
            activateItem(cur);
        }
    });
    connect(m_tree, &QTreeWidget::itemClicked, this, &LangRefDock::activateItem);
    connect(m_tree, &QTreeWidget::itemActivated, this, &LangRefDock::activateItem);
}

void LangRefDock::applySettings() {
    m_view->setFont(QFont(Settings::editorFont(), Settings::editorFontSize() + 1));
}

void LangRefDock::setHintProvider(HintProvider* _hints) {
    m_hints = _hints;
    if (m_built) refreshLibraries();
}

void LangRefDock::refreshLibraries() {
    if (!m_hints || !m_tree || !m_built) return; // build() rebuilds the root itself
    if (!m_libRoot) {
        m_libRoot = new QTreeWidgetItem(m_tree);
        m_libRoot->setText(0, tr("Libraries"));
        m_libRoot->setData(0, kKind, KRoot);
    }
    const auto children = m_libRoot->takeChildren();
    for (QTreeWidgetItem* c : children) delete c;
    m_libSymHtml.clear();
    m_libSymText.clear();
    m_libAreaHtml.clear();

    auto addSymbol = [&](QTreeWidgetItem* _parent, const doc::Entry& _e) {
        const int id = m_libSymHtml.size();
        m_libSymHtml.append(doc::entryDetailHtml(_e));
        m_libSymText.append(doc::entrySearchText(_e));
        auto* si = new QTreeWidgetItem(_parent);
        si->setText(0, _e.name);
        si->setToolTip(0, entryTooltip(_e));
        si->setData(0, kKind, KLibSymbol);
        si->setData(0, kData, id);
    };

    const QList<HintProvider::LibraryFile> files = m_hints->libraryFiles();
    QString lastDir;
    QTreeWidgetItem* dirItem = nullptr;
    for (const HintProvider::LibraryFile& f : files) {
        if (f.dir != lastDir) {
            dirItem = new QTreeWidgetItem(m_libRoot);
            dirItem->setText(0, f.dir);
            dirItem->setToolTip(0, f.dir);
            dirItem->setData(0, kKind, KRoot);
            dirItem->setExpanded(true);
            lastDir = f.dir;
        }
        auto* it = new QTreeWidgetItem(dirItem);
        it->setToolTip(0, f.path);
        it->setData(0, kKind, f.kind == HintProvider::Kind::Link ? KLibraryLink : KLibraryImport);
        it->setData(0, kData, f.path);

        const doc::Document* d = m_hints->document(f.kind, f.path);
        if (!d) {
            it->setText(0, f.name);
            continue;
        }
        int total = d->entries.size() + d->wildcard.entries.size();
        for (auto ait = d->areas.constBegin(); ait != d->areas.constEnd(); ++ait)
            total += ait.value().entries.size();
        for (auto pit = d->prototypes.constBegin(); pit != d->prototypes.constEnd(); ++pit)
            total += pit.value().entries.size();
        it->setText(0, total > 0 ? QStringLiteral("%1 (%2)").arg(f.name).arg(total) : f.name);

        for (const doc::Entry& e : d->entries) addSymbol(it, e);
        QStringList areaNames = d->areas.keys();
        areaNames.sort();
        for (const QString& area : areaNames) {
            const doc::Area& a = d->areas.value(area);
            const int aid = m_libAreaHtml.size();
            const QString sub = a.desc.isEmpty() ? QStringLiteral("%1 items").arg(a.entries.size()) : a.desc;
            m_libAreaHtml.append(doc::overviewHtml(
                QStringLiteral("%1 — area: %2").arg(f.name, area), sub, a.entries));
            auto* ai = new QTreeWidgetItem(it);
            ai->setText(0, QStringLiteral("area: %1 (%2)").arg(area).arg(a.entries.size()));
            if (!a.desc.isEmpty()) ai->setToolTip(0, a.desc);
            ai->setData(0, kKind, KLibArea);
            ai->setData(0, kData, aid);
            for (const doc::Entry& e : a.entries) addSymbol(ai, e);
        }
        QStringList protoNames = d->prototypes.keys();
        protoNames.sort();
        for (const QString& proto : protoNames) {
            const doc::Area& p = d->prototypes.value(proto);
            const int aid = m_libAreaHtml.size();
            const QString sub = p.desc.isEmpty() ? QStringLiteral("%1 items").arg(p.entries.size()) : p.desc;
            m_libAreaHtml.append(doc::overviewHtml(
                QStringLiteral("%1 — dynamic: %2").arg(f.name, proto), sub, p.entries));
            auto* ai = new QTreeWidgetItem(it);
            ai->setText(0, QStringLiteral("dynamic: %1 (%2)").arg(proto).arg(p.entries.size()));
            if (!p.desc.isEmpty()) ai->setToolTip(0, p.desc);
            ai->setData(0, kKind, KLibArea);
            ai->setData(0, kData, aid);
            for (const doc::Entry& e : p.entries) addSymbol(ai, e);
        }
        if (!d->wildcard.entries.isEmpty()) {
            const int aid = m_libAreaHtml.size();
            const QString sub = d->wildcard.desc.isEmpty()
                                    ? QStringLiteral("%1 items").arg(d->wildcard.entries.size())
                                    : d->wildcard.desc;
            m_libAreaHtml.append(doc::overviewHtml(
                QStringLiteral("%1 — area: *").arg(f.name), sub, d->wildcard.entries));
            auto* ai = new QTreeWidgetItem(it);
            ai->setText(0, QStringLiteral("area: * (%1)").arg(d->wildcard.entries.size()));
            ai->setData(0, kKind, KLibArea);
            ai->setData(0, kData, aid);
            for (const doc::Entry& e : d->wildcard.entries) addSymbol(ai, e);
        }
    }
    if (files.isEmpty()) {
        auto* empty = new QTreeWidgetItem(m_libRoot);
        empty->setText(0, tr("(none)"));
        empty->setFlags(Qt::NoItemFlags);
    }
    m_libRoot->setExpanded(true);
}

void LangRefDock::showEvent(QShowEvent* _ev) {
    QWidget::showEvent(_ev);
    if (m_built) return;
    m_built = true;
    build();
}

void LangRefDock::build() {
    try {
        m_blocks = &core::langref(Settings::effectiveLanguage().toUtf8().constData());
    } catch (const std::exception& e) {
        m_view->setHtml(QStringLiteral("<p style=\"color:#fb4934\">%1</p>")
                            .arg(esc(tr("Failed to load language reference: %1")
                                         .arg(QString::fromUtf8(e.what())))));
        return;
    }

    m_chapters.clear();
    Chapter cur;
    bool open = false;
    for (int i = 0; i < static_cast<int>(m_blocks->size()); ++i) {
        const auto& b = (*m_blocks)[i].to<alx::json_object>();
        if (str(b, "type") != QLatin1String("heading")) continue;
        const int level = static_cast<int>(jint(b, "level", 1));
        if (level == 1) {
            if (open) {
                cur.end = i;
                m_chapters.append(cur);
            }
            cur = Chapter();
            cur.begin = i;
            cur.title = inlinePlain(str(b, "text"));
            open = true;
        } else if (open) {
            cur.sections.append({i, level, inlinePlain(str(b, "text"))});
        }
    }
    if (open) {
        cur.end = static_cast<int>(m_blocks->size());
        m_chapters.append(cur);
    }

    m_modules.clear();
    m_funcHtml.clear();
    m_funcText.clear();
    m_tree->setUpdatesEnabled(false);
    m_tree->clear();
    m_libRoot = nullptr;

    auto* langRoot = new QTreeWidgetItem(m_tree);
    langRoot->setText(0, tr("Language"));
    langRoot->setData(0, kKind, KRoot);
    for (int i = 0; i < m_chapters.size(); ++i) {
        auto* ci = new QTreeWidgetItem(langRoot);
        ci->setText(0, m_chapters[i].title);
        ci->setToolTip(0, m_chapters[i].title);
        ci->setData(0, kKind, KChapter);
        ci->setData(0, kData, i);
        QTreeWidgetItem* h2 = nullptr;
        for (const Section& s : m_chapters[i].sections) {
            QTreeWidgetItem* parent = (s.level == 3 && h2) ? h2 : ci;
            auto* hi = new QTreeWidgetItem(parent);
            hi->setText(0, s.title);
            hi->setToolTip(0, s.title);
            hi->setData(0, kKind, KSection);
            hi->setData(0, kData, i);
            hi->setData(0, kBlock, s.block);
            if (s.level == 2) h2 = hi;
        }
    }

    auto* funcRoot = new QTreeWidgetItem(m_tree);
    funcRoot->setText(0, tr("Function Reference"));
    funcRoot->setData(0, kKind, KRoot);
    buildFunctionTree(funcRoot);
    refreshLibraries();
    langRoot->setExpanded(true);
    funcRoot->setExpanded(true);
    m_tree->setUpdatesEnabled(true);

    if (!m_chapters.isEmpty()) {
        m_tree->setCurrentItem(langRoot->child(0));
        renderChapter(0);
    }
}

void LangRefDock::buildFunctionTree(QTreeWidgetItem* _root) {
    doc::Document coreDoc;
    const QByteArray bytes = QByteArray::fromStdString(alx::json_doc::to_string(core::document()));
    doc::parseDocumentBytes(bytes, QStringLiteral("$"), coreDoc);

    QSet<QString> known;
    for (const doc::Entry& e : coreDoc.entries) {
        if (!e.call) continue;
        const QString mod = e.name.contains('_') ? e.name.section('_', 0, 0) : QStringLiteral("global");
        m_modules[mod].append(e);
        known.insert(mod);
    }
    for (const doc::Entry& e : coreDoc.entries) {
        if (e.call) continue;
        const QString prefix = e.name.contains('_') ? e.name.section('_', 0, 0) : QString();
        const QString mod = known.contains(prefix) ? prefix : QStringLiteral("global");
        m_modules[mod].append(e);
    }
    auto addModule = [&](const QString& _mod, const QList<doc::Entry>& _entries,
                         const QString& _keyPrefix) {
        auto* mi = new QTreeWidgetItem(_root);
        mi->setText(0, QStringLiteral("%1 (%2)").arg(_mod).arg(_entries.size()));
        mi->setData(0, kKind, KModule);
        mi->setData(0, kData, _mod);
        for (const doc::Entry& e : _entries) {
            const QString key = _keyPrefix + e.name;
            m_funcHtml[key] = doc::entryDetailHtml(e);
            m_funcText[key] = doc::entrySearchText(e);
            auto* fi = new QTreeWidgetItem(mi);
            fi->setText(0, e.displayName());
            fi->setData(0, kKind, KFunction);
            fi->setData(0, kData, key);
            fi->setToolTip(0, entryTooltip(e));
        }
    };

    if (!coreDoc.builtins.isEmpty()) {
        const QString builtinsMod = QStringLiteral("builtins");
        m_modules[builtinsMod] = coreDoc.builtins;
        addModule(builtinsMod, coreDoc.builtins, QStringLiteral("builtin:"));
    }

    for (auto it = m_modules.begin(); it != m_modules.end(); ++it) {
        if (it.key() == QLatin1String("builtins")) continue;
        addModule(it.key(), it.value(), QString());
    }
}

void LangRefDock::renderChapter(int _index) {
    if (!m_blocks || _index < 0 || _index >= m_chapters.size()) return;
    const Chapter& ch = m_chapters[_index];
    QString html;
    for (int i = ch.begin; i < ch.end; ++i) html += blockHtml((*m_blocks)[i], i);
    m_view->setHtml(html);
    m_view->verticalScrollBar()->setValue(0);
}

void LangRefDock::scrollToBlock(int _block) {
    m_view->scrollToAnchor(QStringLiteral("b%1").arg(_block));
}

void LangRefDock::renderLibrary(int _kind, const QString& _path) {
    if (!m_hints) return;
    const QString html =
        m_hints->documentHtml(_kind == KLibraryLink ? HintProvider::Kind::Link
                                                    : HintProvider::Kind::Import,
                              _path);
    if (html.isEmpty())
        m_view->setHtml(QStringLiteral("<p style=\"color:#fb4934\">%1</p>")
                            .arg(esc(tr("Failed to read documentation: %1").arg(_path))));
    else
        m_view->setHtml(html);
    m_view->verticalScrollBar()->setValue(0);
}

void LangRefDock::renderFunction(const QString& _key) {
    m_view->setHtml(m_funcHtml.value(_key));
    m_view->verticalScrollBar()->setValue(0);
}

void LangRefDock::renderModule(const QString& _module) {
    const QList<doc::Entry>& list = m_modules.value(_module);
    m_view->setHtml(doc::overviewHtml(
        _module, tr("%1 functions / constants").arg(list.size()), list));
    m_view->verticalScrollBar()->setValue(0);
}

void LangRefDock::filterTree(const QString& _text) {
    if (!m_built) return;
    QString q = _text.trimmed();
    if (q.startsWith('$')) q.remove(0, 1);

    if (q.isEmpty()) { // reset: roots expanded, everything else collapsed
        std::function<void(QTreeWidgetItem*, bool)> reset = [&](QTreeWidgetItem* _item, bool _top) {
            _item->setHidden(false);
            _item->setExpanded(_top);
            for (int i = 0; i < _item->childCount(); ++i)
                reset(_item->child(i), false);
        };
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i)
            reset(m_tree->topLevelItem(i), true);
        return;
    }

    std::function<void(QTreeWidgetItem*)> showSubtree = [&](QTreeWidgetItem* _item) {
        _item->setHidden(false);
        for (int i = 0; i < _item->childCount(); ++i)
            showSubtree(_item->child(i));
    };
    std::function<bool(QTreeWidgetItem*)> filter = [&](QTreeWidgetItem* _item) {
        const int kind = _item->data(0, kKind).toInt();
        bool self = false;
        if (kind == KFunction) {
            self = m_funcText.value(_item->data(0, kData).toString()).contains(q, Qt::CaseInsensitive);
        } else if (kind == KLibSymbol) {
            const int id = _item->data(0, kData).toInt();
            self = id >= 0 && id < m_libSymText.size() && m_libSymText[id].contains(q, Qt::CaseInsensitive);
        } else {
            self = _item->text(0).contains(q, Qt::CaseInsensitive);
        }
        if (self) {
            showSubtree(_item);
            _item->setExpanded(kind != KFunction && kind != KLibSymbol);
            return true;
        }
        bool childAny = false;
        for (int i = 0; i < _item->childCount(); ++i) childAny |= filter(_item->child(i));
        _item->setHidden(!childAny);
        if (childAny) _item->setExpanded(true);
        return childAny;
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) filter(m_tree->topLevelItem(i));
}

QTreeWidgetItem* LangRefDock::firstVisibleFunction(QTreeWidgetItem* _item) const {
    if (!_item || _item->isHidden()) return nullptr;
    const int kind = _item->data(0, kKind).toInt();
    if (kind == KFunction || kind == KLibSymbol) return _item;
    for (int i = 0; i < _item->childCount(); ++i)
        if (QTreeWidgetItem* f = firstVisibleFunction(_item->child(i))) return f;
    return nullptr;
}

void LangRefDock::activateItem(QTreeWidgetItem* _item) {
    if (!_item || _item->isHidden()) return;
    switch (_item->data(0, kKind).toInt()) {
    case KChapter: renderChapter(_item->data(0, kData).toInt()); break;
    case KSection:
        renderChapter(_item->data(0, kData).toInt());
        scrollToBlock(_item->data(0, kBlock).toInt());
        break;
    case KFunction: renderFunction(_item->data(0, kData).toString()); break;
    case KModule: renderModule(_item->data(0, kData).toString()); break;
    case KLibraryLink:
    case KLibraryImport: renderLibrary(_item->data(0, kKind).toInt(), _item->data(0, kData).toString()); break;
    case KLibArea: {
        const int id = _item->data(0, kData).toInt();
        if (id >= 0 && id < m_libAreaHtml.size()) {
            m_view->setHtml(m_libAreaHtml[id]);
            m_view->verticalScrollBar()->setValue(0);
        }
        break;
    }
    case KLibSymbol: {
        const int id = _item->data(0, kData).toInt();
        if (id >= 0 && id < m_libSymHtml.size()) {
            m_view->setHtml(m_libSymHtml[id]);
            m_view->verticalScrollBar()->setValue(0);
        }
        break;
    }
    case KRoot: _item->setExpanded(!_item->isExpanded()); break;
    default: break;
    }
}

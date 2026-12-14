#include "SearchPanel.h"

#include "Icons.h"
#include "QtCompat.h"
#include "Settings.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>

namespace {
    constexpr qint64 kMaxFileBytes = 1024 * 1024; // 1 MiB cap per file
    constexpr int kMaxMatches = 2000;

    bool looksBinary(const QByteArray& _data) {
        const int n = qMin(_data.size(), 4096);
        for (int i = 0; i < n; ++i)
            if (_data[i] == '\0') return true;
        return false;
    }

    QSet<QString> parseExtFilter(const QString& _raw) {
        QSet<QString> out;
        const QStringList parts = _raw.split(QRegularExpression(QStringLiteral("[,;\\s]+")),
                                             AXC_STRING_SPLIT_SKIP_EMPTY_PARTS);
        for (QString p : parts) {
            p = p.trimmed().toLower();
            while (p.startsWith('*') || p.startsWith('.')) p.remove(0, 1);
            if (!p.isEmpty()) out.insert(p);
        }
        return out;
    }
} // namespace

SearchPanel::SearchPanel(QWidget* _parent)
    : QWidget(_parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(6, 4, 6, 4);
    lay->setSpacing(4);

    auto* bar = new QHBoxLayout;
    bar->setContentsMargins(0, 0, 0, 0);
    bar->setSpacing(4);

    m_query = new QLineEdit(this);
    m_query->setPlaceholderText(tr("Search in folder or open files..."));
    m_query->setFixedHeight(24);

    auto makeToggle = [this](const QString& _text, const QString& _tip) {
        auto* b = new QToolButton(this);
        b->setText(_text);
        b->setToolTip(_tip);
        b->setCheckable(true);
        b->setFixedSize(26, 24);
        b->setAutoRaise(true);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };
    m_caseBtn = makeToggle(QStringLiteral("Aa"), tr("Match Case"));
    m_regexBtn = makeToggle(QStringLiteral(".*"), tr("Regular Expression"));

    m_extFilter = new QLineEdit(this);
    m_extFilter->setPlaceholderText(tr("Extensions e.g. axc,ax,json"));
    m_extFilter->setToolTip(tr("Leave empty to search all text files; separate extensions with commas or spaces"));
    m_extFilter->setText(QStringLiteral("axc, ax, json, md, txt"));
    m_extFilter->setFixedWidth(150);
    m_extFilter->setFixedHeight(24);

    auto* goBtn = new QPushButton(tr("Search"), this);
    goBtn->setProperty("primary", true);
    goBtn->setFixedHeight(24);

    m_summary = new QLabel(tr("Ready"), this);
    m_summary->setStyleSheet(QStringLiteral("color:#a89984;padding:0 4px;"));

    bar->addWidget(m_query, 1);
    bar->addWidget(m_caseBtn);
    bar->addWidget(m_regexBtn);
    bar->addWidget(m_extFilter);
    bar->addWidget(goBtn);
    bar->addWidget(m_summary);
    lay->addLayout(bar);

    m_results = new QTreeWidget(this);
    m_results->setHeaderHidden(true);
    m_results->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_results->setUniformRowHeights(true);
    lay->addWidget(m_results, 1);

    connect(m_query, &QLineEdit::returnPressed, this, &SearchPanel::runSearch);
    connect(m_extFilter, &QLineEdit::returnPressed, this, &SearchPanel::runSearch);
    connect(goBtn, &QPushButton::clicked, this, &SearchPanel::runSearch);
    auto activate = [this](QTreeWidgetItem* _item, int) {
        if (!_item || !_item->parent()) return;
        const QString path = _item->data(0, Qt::UserRole).toString();
        const int line = _item->data(0, Qt::UserRole + 1).toInt();
        const int col = _item->data(0, Qt::UserRole + 2).toInt();
        const int len = _item->data(0, Qt::UserRole + 3).toInt();
        if (!path.isEmpty() && line > 0) emit matchActivated(path, line, col, len);
    };
    connect(m_results, &QTreeWidget::itemDoubleClicked, this, activate);
    connect(m_results, &QTreeWidget::itemActivated, this, activate);

    applySettings();
}

void SearchPanel::setRootDir(const QString& _dir) {
    m_rootDir = _dir;
}

void SearchPanel::setOpenDocsProvider(std::function<QList<QPair<QString, QString>>()> _fn) {
    m_openDocs = std::move(_fn);
}

void SearchPanel::focusSearch(const QString& _seed) {
    if (!_seed.isEmpty()) m_query->setText(_seed);
    m_query->setFocus();
    m_query->selectAll();
    if (!_seed.isEmpty()) runSearch();
}

void SearchPanel::applySettings() {
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setPointSize(Settings::outputFontSize());
    m_results->setFont(f);
}

void SearchPanel::runSearch() {
    m_results->clear();
    const QString pattern = m_query->text();
    if (pattern.isEmpty()) {
        m_summary->setText(tr("Enter search text"));
        return;
    }
    const bool cs = m_caseBtn->isChecked();
    const bool rx = m_regexBtn->isChecked();
    if (rx) {
        QRegularExpression re(pattern);
        if (!re.isValid()) {
            m_summary->setText(tr("Invalid regex: %1").arg(re.errorString()));
            return;
        }
    }

    int totalHits = 0;
    int totalFiles = 0;
    const QSet<QString> exts = parseExtFilter(m_extFilter->text());

    // collect open dirty/clean docs by canonical path so unsaved edits are searchable too
    QHash<QString, QString> openBuffers;
    if (m_openDocs) {
        for (const auto& doc : m_openDocs()) {
            if (!doc.first.isEmpty())
                openBuffers.insert(QFileInfo(doc.first).absoluteFilePath(), doc.second);
        }
    }

    if (!m_rootDir.isEmpty() && QDir(m_rootDir).exists()) {
        const QDir base(m_rootDir);
        QDirIterator it(m_rootDir, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
        while (it.hasNext() && totalHits < kMaxMatches) {
            const QString path = it.next();
            const QString rel = base.relativeFilePath(path);
            // skip hidden dirs (.git, .vscode, etc.) and build dirs
            if (rel.startsWith(QLatin1Char('.')) || rel.contains(QStringLiteral("/."))) continue;
            const QFileInfo fi(path);
            if (!exts.isEmpty() && !exts.contains(fi.suffix().toLower())) continue;
            const QString abs = fi.absoluteFilePath();
            if (openBuffers.contains(abs)) {
                searchText(abs, rel, openBuffers.value(abs), pattern, cs, rx, totalHits, totalFiles);
                continue;
            }
            if (fi.size() > kMaxFileBytes) continue;
            QFile f(abs);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const QByteArray raw = f.readAll();
            if (looksBinary(raw)) continue;
            searchText(abs, rel, QString::fromUtf8(raw), pattern, cs, rx, totalHits, totalFiles);
        }
    } else if (m_openDocs) {
        for (const auto& doc : m_openDocs()) {
            if (totalHits >= kMaxMatches) break;
            if (doc.first.isEmpty()) continue;
            const QFileInfo fi(doc.first);
            searchText(fi.absoluteFilePath(), fi.fileName(), doc.second, pattern, cs, rx, totalHits,
                       totalFiles);
        }
    }

    m_summary->setText(totalHits >= kMaxMatches
                           ? tr("%1+ matches in %2 files (limit reached)").arg(totalHits).arg(totalFiles)
                           : tr("%1 matches in %2 files").arg(totalHits).arg(totalFiles));
}

void SearchPanel::searchText(const QString& _path, const QString& _displayPath, const QString& _text,
                             const QString& _pattern, bool _caseSensitive, bool _regex, int& _totalHits,
                             int& _totalFiles) {
    QTreeWidgetItem* fileItem = nullptr;
    int fileHits = 0;
    const Qt::CaseSensitivity cs = _caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    QRegularExpression re;
    if (_regex) {
        QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
        if (!_caseSensitive) opts |= QRegularExpression::CaseInsensitiveOption;
        re = QRegularExpression(_pattern, opts);
    }

    const QStringList lines = _text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size() && _totalHits < kMaxMatches; ++i) {
        const QString& line = lines[i];
        int col = -1;
        int len = 0;
        if (_regex) {
            const auto m = re.match(line);
            if (m.hasMatch() && m.capturedLength() > 0) {
                col = m.capturedStart();
                len = m.capturedLength();
            }
        } else {
            col = line.indexOf(_pattern, 0, cs);
            len = _pattern.size();
        }
        if (col < 0) continue;

        if (!fileItem) {
            fileItem = new QTreeWidgetItem(m_results);
            fileItem->setIcon(0, gui::icons::fileIcon(QFileInfo(_path).suffix()));
            fileItem->setToolTip(0, _path);
            fileItem->setExpanded(true);
            ++_totalFiles;
        }
        QString snippet = line.trimmed();
        if (snippet.size() > 140) snippet = snippet.left(137) + QStringLiteral("...");
        auto* hitItem = new QTreeWidgetItem(fileItem);
        hitItem->setText(0, QStringLiteral("%1:  %2").arg(i + 1).arg(snippet));
        hitItem->setData(0, Qt::UserRole, _path);
        hitItem->setData(0, Qt::UserRole + 1, i + 1);
        hitItem->setData(0, Qt::UserRole + 2, col);
        hitItem->setData(0, Qt::UserRole + 3, len);
        ++fileHits;
        ++_totalHits;
    }
    if (fileItem)
        fileItem->setText(0, QStringLiteral("%1  (%2)").arg(_displayPath).arg(fileHits));
}

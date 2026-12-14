#include "WelcomePage.h"

#include "EditorTheme.h"
#include "Icons.h"
#include "Settings.h"

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPixmap>
#include <QPushButton>
#include <QShowEvent>
#include <QToolButton>
#include <QVBoxLayout>

WelcomePage::WelcomePage(QWidget* parent)
    : QWidget(parent) {
    auto* inner = new QWidget(this);
    inner->setMaximumWidth(560);

    auto* logo = new QLabel(inner);
    logo->setPixmap(QPixmap(QStringLiteral(":/ui/icons/axc-gui.png"))
                        .scaled(52, 52, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    logo->setFixedSize(52, 52);

    auto* title = new QLabel(QStringLiteral("AScript"), inner);
    QFont titleFont = title->font();
    titleFont.setPointSize(28);
    titleFont.setBold(true);
    title->setFont(titleFont);
    title->setProperty("role", QStringLiteral("title"));
    auto* subtitle = new QLabel(tr("Script Editor / Debugger"), inner);
    subtitle->setProperty("role", QStringLiteral("muted"));

    auto* titleText = new QVBoxLayout;
    titleText->setContentsMargins(0, 0, 0, 0);
    titleText->setSpacing(2);
    titleText->addWidget(title);
    titleText->addWidget(subtitle);

    auto* headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(0, 0, 0, 0);
    headerRow->setSpacing(14);
    headerRow->addWidget(logo, 0, Qt::AlignVCenter);
    headerRow->addLayout(titleText);
    headerRow->addStretch();

    auto makeButton = [this, inner](const QString& _text, const QString& _icon) {
        auto* b = new QPushButton(gui::icons::load(_icon), _text, inner);
        b->setFixedHeight(32);
        b->setCursor(Qt::PointingHandCursor);
        return b;
    };
    auto* newBtn = makeButton(tr("New Script"), QStringLiteral("file-plus"));
    auto* openBtn = makeButton(tr("Open File"), QStringLiteral("file"));
    auto* dirBtn = makeButton(tr("Open Folder"), QStringLiteral("folder-open"));
    auto* projBtn = makeButton(tr("Open Project"), QStringLiteral("folder"));
    connect(newBtn, &QPushButton::clicked, this, &WelcomePage::newRequested);
    connect(openBtn, &QPushButton::clicked, this, &WelcomePage::openFileRequested);
    connect(dirBtn, &QPushButton::clicked, this, &WelcomePage::openDirRequested);
    connect(projBtn, &QPushButton::clicked, this, &WelcomePage::openProjectRequested);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->setSpacing(8);
    buttonRow->addWidget(newBtn);
    buttonRow->addWidget(openBtn);
    buttonRow->addWidget(dirBtn);
    buttonRow->addWidget(projBtn);
    buttonRow->addStretch();

    auto* recentTitle = new QLabel(tr("Recent"), inner);
    recentTitle->setProperty("role", QStringLiteral("secondary"));
    m_recent = new QListWidget(inner);
    m_recent->setFrameShape(QFrame::NoFrame);
    m_recent->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_recent->setSelectionMode(QAbstractItemView::SingleSelection);
    auto openItem = [this](QListWidgetItem* _item) {
        if (_item) emit recentRequested(_item->data(Qt::UserRole).toString());
    };
    connect(m_recent, &QListWidget::itemClicked, this, openItem);

    auto* hint = new QLabel(
        tr("F5 Debug · Ctrl+F5 Run · Ctrl+S Save · Alt+Shift+F Format"), inner);
    hint->setProperty("role", QStringLiteral("hint"));

    auto* innerLay = new QVBoxLayout(inner);
    innerLay->setContentsMargins(0, 0, 0, 0);
    innerLay->setSpacing(8);
    innerLay->addLayout(headerRow);
    innerLay->addSpacing(16);
    innerLay->addLayout(buttonRow);
    innerLay->addSpacing(20);
    innerLay->addWidget(recentTitle);
    innerLay->addWidget(m_recent);
    innerLay->addSpacing(8);
    innerLay->addWidget(hint);

    auto* center = new QHBoxLayout;
    center->addStretch(1);
    center->addWidget(inner);
    center->addStretch(1);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(48, 32, 48, 32);
    lay->addStretch(1);
    lay->addLayout(center);
    lay->addStretch(1);

    refreshRecent();
}

void WelcomePage::refreshRecent() {
    m_recent->clear();
    const QStringList paths = Settings::recentPaths();
    if (paths.isEmpty()) {
        auto* item = new QListWidgetItem(tr("No recent items"), m_recent);
        item->setFlags(Qt::NoItemFlags);
        item->setForeground(theme::currentTheme().gray);
        m_recent->setFixedHeight(34);
        return;
    }
    for (const QString& path : paths) {
        const QFileInfo fi(path);
        const QString name = fi.isDir() ? fi.fileName() + "/" : fi.fileName();
        auto* item = new QListWidgetItem(m_recent); // item widget draws both lines
        item->setData(Qt::AccessibleTextRole, name);
        item->setData(Qt::UserRole, path);
        item->setToolTip(path);
        item->setSizeHint(QSize(0, 46));

        auto* row = new QWidget;
        row->setStyleSheet(QStringLiteral("background:transparent;"));
        auto* rowLay = new QHBoxLayout(row);
        rowLay->setContentsMargins(6, 3, 4, 3);
        rowLay->setSpacing(8);

        auto* iconLabel = new QLabel(row);
        iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        const QIcon ic = fi.isDir()
                             ? gui::icons::load(QStringLiteral("folder"), theme::currentTheme().warn)
                             : gui::icons::fileIcon(fi.suffix());
        iconLabel->setPixmap(ic.pixmap(18, 18));
        iconLabel->setFixedSize(20, 20);
        iconLabel->setAlignment(Qt::AlignCenter);

        auto* textCol = new QVBoxLayout;
        textCol->setContentsMargins(0, 0, 0, 0);
        textCol->setSpacing(0);
        auto* nameLabel = new QLabel(name, row);
        nameLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        nameLabel->setStyleSheet(QStringLiteral("background:transparent;"));
        auto* pathLabel = new QLabel(QDir::toNativeSeparators(path), row);
        pathLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        pathLabel->setProperty("role", QStringLiteral("muted"));
        QFont pathFont = pathLabel->font();
        pathFont.setPointSize(qMax(7, pathFont.pointSize() - 2));
        pathLabel->setFont(pathFont);
        textCol->addWidget(nameLabel);
        textCol->addWidget(pathLabel);

        auto* removeBtn = new QToolButton(row);
        removeBtn->setIcon(gui::icons::load(QStringLiteral("close")));
        removeBtn->setIconSize(QSize(12, 12));
        removeBtn->setFixedSize(22, 22);
        removeBtn->setToolTip(tr("Remove from recent list"));
        removeBtn->setAutoRaise(true);
        removeBtn->setCursor(Qt::PointingHandCursor);
        connect(removeBtn, &QToolButton::clicked, this, [this, path] {
            Settings::removeRecentPath(path);
            refreshRecent();
        });

        rowLay->addWidget(iconLabel);
        rowLay->addLayout(textCol, 1);
        rowLay->addWidget(removeBtn);
        m_recent->setItemWidget(item, row);
    }
    m_recent->setFixedHeight(qMin(paths.size(), 6) * 46 + 8);
    m_recent->setCurrentRow(-1);
}

void WelcomePage::showEvent(QShowEvent* _ev) {
    QWidget::showEvent(_ev);
    refreshRecent();
}

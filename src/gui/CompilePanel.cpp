#include "CompilePanel.h"

#include "Settings.h"
#include "core/project.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QTextDocument>
#include <QVBoxLayout>

CompilePanel::CompilePanel(QWidget* parent, const QString& _dir, const QString& _projectAx,
                           const QString& _projectName, const QString& _currentFile,
                           const std::function<bool(const QString&)>& _isDirty,
                           const QString& _selectedFile, bool _treeFirst)
    : EmbedWidget(parent),
      m_dir(_dir),
      m_projectAx(_projectAx),
      m_projectName(_projectName),
      m_currentFile(_currentFile),
      m_selectedFile(_selectedFile),
      m_isDirty(_isDirty),
      m_treeFirst(_treeFirst) {
    buildUi();
}

void CompilePanel::buildUi() {
    setFixedWidth(500);

    auto* titleRow = gui::titleRow(tr("Compile"), this, [this] { hide(); });

    m_scope = new QComboBox(this);
    m_scope->setFixedHeight(24);
    const QString file = m_selectedFile.isEmpty() ? m_currentFile : m_selectedFile;
    const QString suffix = QFileInfo(file).suffix();
    const bool fileOk = !file.isEmpty() && (suffix == "ax" || suffix == "axc");
    if (fileOk) m_scope->addItem(tr("File: %1").arg(QFileInfo(file).fileName()), int(ScopeFile));
    if (!m_projectAx.isEmpty())
        m_scope->addItem(tr("Project: %1").arg(m_projectName.isEmpty() ? QFileInfo(m_projectAx).completeBaseName() : m_projectName),
                         int(ScopeProject));
    if (!m_dir.isEmpty()) m_scope->addItem(tr("All .axc in File Tree"), int(ScopeTree));
    if (m_scope->count() == 0) m_scope->addItem(tr("No compile target"));

    int want = ScopeFile;
    if (m_treeFirst) want = m_projectAx.isEmpty() ? ScopeTree : ScopeProject;
    else if (!fileOk) want = m_projectAx.isEmpty() ? ScopeTree : ScopeProject;
    const int idx = m_scope->findData(int(want));
    m_scope->setCurrentIndex(idx >= 0 ? idx : 0);

    auto* dirRow = new QWidget(this);
    auto* dirLay = new QHBoxLayout(dirRow);
    dirLay->setContentsMargins(0, 0, 0, 0);
    dirLay->setSpacing(4);
    m_outDir = new QLineEdit(dirRow);
    m_outDir->setFixedHeight(24);
    m_outDir->setPlaceholderText(tr("Not set, please select"));
    m_outDir->setText(configuredOutDir());
    auto* browse = new QPushButton(tr("Browse..."), dirRow);
    browse->setFixedHeight(24);
    browse->setMinimumWidth(64);
    dirLay->addWidget(m_outDir, 1);
    dirLay->addWidget(browse);

    m_target = new QComboBox(this);
    m_target->setFixedHeight(24);
    m_target->addItem(tr("Bytecode (bc)"), int(alx::script::compile_target::bc));
    m_target->addItem(tr("AST (ast)"), int(alx::script::compile_target::ast));
    m_target->addItem(tr("Bytecode + AST (both)"), int(alx::script::compile_target::both));
    const int tidx = m_target->findData(Settings::compileTarget());
    m_target->setCurrentIndex(tidx >= 0 ? tidx : 0);

    auto* optRow = new QWidget(this);
    auto* optLay = new QHBoxLayout(optRow);
    optLay->setContentsMargins(0, 0, 0, 0);
    optLay->setSpacing(12);
    m_debug = new QCheckBox(tr("Debug Info"), optRow);
    m_debug->setToolTip(tr("Include statement locations in output (debug_enable)"));
    m_debug->setChecked(Settings::compileDebug());
    m_embed = new QCheckBox(tr("Embed Closure"), optRow);
    m_embed->setToolTip(tr("Inline all imports; link/env become compile errors"));
    m_embed->setChecked(Settings::compileEmbed());
    optLay->addWidget(m_debug);
    optLay->addWidget(m_embed);
    optLay->addStretch();

    auto* form = new QFormLayout;
    form->setHorizontalSpacing(8);
    form->setVerticalSpacing(8);
    form->addRow(tr("Scope"), m_scope);
    form->addRow(tr("Output Dir"), dirRow);
    form->addRow(tr("Target"), m_target);
    form->addRow(tr("Options"), optRow);

    m_result = new QPlainTextEdit(this);
    m_result->setObjectName(QStringLiteral("compileResult"));
    m_result->setReadOnly(true);
    m_result->setFixedHeight(120);
    m_result->setFont(QFont(Settings::editorFont(), Settings::outputFontSize()));
    m_result->document()->setDocumentMargin(6);
    m_result->setPlainText(tr("Output directory is required; compile results will appear here."));

    m_runBtn = new QPushButton(tr("Compile"), this);
    m_runBtn->setProperty("primary", true);
    m_runBtn->setFixedHeight(26);
    m_runBtn->setMinimumWidth(72);
    if (m_scope->currentData().isValid() == false) m_runBtn->setEnabled(false);
    auto* closeBtn = new QPushButton(tr("Close"), this);
    closeBtn->setFixedSize(64, 26);

    auto* btnRow = new QHBoxLayout;
    btnRow->addStretch();
    btnRow->addWidget(m_runBtn);
    btnRow->addWidget(closeBtn);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(10, 8, 10, 10);
    lay->setSpacing(8);
    lay->addLayout(titleRow);
    lay->addLayout(form);
    lay->addWidget(m_result);
    lay->addLayout(btnRow);

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir =
            QFileDialog::getExistingDirectory(this, tr("Select Output Directory"), m_outDir->text());
        if (dir.isEmpty()) return;
        m_outDir->setText(dir);
        m_outAuto = false; // a browsed directory survives scope changes
    });
    connect(m_outDir, &QLineEdit::textEdited, this, [this] { m_outAuto = false; });
    connect(m_scope, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        if (m_outAuto) m_outDir->setText(configuredOutDir());
    });
    connect(m_runBtn, &QPushButton::clicked, this, &CompilePanel::runCompile);
    connect(closeBtn, &QPushButton::clicked, this, [this] { hide(); });
}

void CompilePanel::runCompile() {
    if (!m_scope->currentData().isValid()) {
        setResult(tr("No target to compile"), true);
        return;
    }
    const QString outDir = m_outDir->text().trimmed();
    if (outDir.isEmpty()) {
        setResult(tr("Please select an output directory"), true);
        return;
    }
    if (!QFileInfo(outDir).isDir() && !QDir().mkpath(outDir)) {
        setResult(tr("Unable to create output directory: %1").arg(outDir), true);
        return;
    }
    const bool debug = m_debug->isChecked();
    const bool embed = m_embed->isChecked();
    const int targetFmt = m_target->currentData().toInt();
    Settings::setCompileDebug(debug);
    Settings::setCompileEmbed(embed);
    Settings::setCompileTarget(targetFmt);

    const int scope = m_scope->currentData().toInt();
    const QString target = m_selectedFile.isEmpty() ? m_currentFile : m_selectedFile;
    QStringList lines;
    QStringList dirty;
    int ok = 0, fail = 0;
    auto relName = [this](const QString& _file) {
        return m_dir.isEmpty() ? QFileInfo(_file).fileName() : QDir(m_dir).relativeFilePath(_file);
    };
    auto okLine = [&](const QString& _file, const QString& _out) {
        ++ok;
        lines.append(QStringLiteral("ok   %1 → %2").arg(relName(_file), _out));
    };
    auto failLine = [&](const QString& _file, const QString& _err) {
        ++fail;
        lines.append(QStringLiteral("FAIL %1: %2").arg(relName(_file), _err));
    };

    core::project::ax_config proj;
    bool hasProj = false;
    std::string perr;
    if (!m_projectAx.isEmpty())
        hasProj = core::project::parse_ax(m_projectAx.toStdString(), proj, perr);
    auto insideProj = [&](const QString& _file) {
        if (!hasProj) return false;
        const QString rel = QDir(QString::fromStdString(proj.dir)).relativeFilePath(_file);
        return !rel.startsWith(QLatin1String("..")) && !QDir::isAbsolutePath(rel);
    };

    auto compileAx = [&](const QString& _axFile) {
        const QString abs = QFileInfo(_axFile).absoluteFilePath();
        core::project::ax_config ax;
        std::string err;
        if (!core::project::parse_ax(abs.toStdString(), ax, err)) {
            failLine(abs, QString::fromStdString(err));
            return;
        }
        const QString out = QDir(outDir).filePath(QFileInfo(abs).completeBaseName() + ".axp");
        std::vector<std::string> extra;
        for (const QString& p : Settings::userLibraryDirs()) extra.push_back(p.toStdString());
        if (!core::project::compile(ax, embed, out.toStdString(), err, true, debug ? 1 : 0, extra,
                                    targetFmt))
            failLine(abs, QString::fromStdString(err));
        else
            okLine(abs, out);
    };
    auto compileScript = [&](const QString& _file, const QString& _out) {
        const QString abs = QFileInfo(_file).absoluteFilePath();
        if (m_isDirty && m_isDirty(abs)) {
            const QString name = relName(abs);
            if (!dirty.contains(name)) dirty.append(name);
        }
        std::string err;
        const core::project::ax_config* p = insideProj(abs) ? &proj : nullptr;
        std::vector<std::string> extra;
        for (const QString& q : Settings::userLibraryDirs()) extra.push_back(q.toStdString());
        if (!core::project::compile_file(abs.toStdString(), _out.toStdString(), debug, embed, p, err,
                                         true, extra,
                                         static_cast<alx::script::compile_target>(targetFmt)))
            failLine(abs, QString::fromStdString(err));
        else
            okLine(abs, _out);
    };

    if (scope == ScopeFile) {
        const QString abs = QFileInfo(target).absoluteFilePath();
        const QString sfx = QFileInfo(abs).suffix();
        if (sfx == "ax") {
            compileAx(abs);
        } else if (sfx == "axc") {
            const QString out = QDir(outDir).filePath(QFileInfo(abs).completeBaseName() + ".axp");
            compileScript(abs, out);
        } else {
            failLine(abs, tr("Not a .ax/.axc file"));
        }
    } else if (scope == ScopeProject) {
        if (m_projectAx.isEmpty()) failLine(m_projectAx, tr("No active project"));
        else compileAx(m_projectAx);
    } else if (m_dir.isEmpty()) {
        setResult(tr("No folder open"), true);
        return;
    } else {
        QStringList files;
        QDirIterator it(m_dir, QStringList() << "*.axc", QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) files.append(it.next());
        files.sort();
        if (files.isEmpty()) {
            setResult(tr("No .axc files found in file tree"), true);
            return;
        }
        for (const QString& file : files) {
            QString outName = QDir(m_dir).relativeFilePath(file);
            outName.chop(4); // .axc
            outName += ".axp";
            const QString out = QDir(outDir).filePath(outName);
            QDir().mkpath(QFileInfo(out).absolutePath());
            compileScript(file, out);
        }
    }

    QString text = lines.join('\n');
    if (!dirty.isEmpty())
        text.prepend(tr("Note: The following files have unsaved changes; compiling from disk:\n  ") +
                     dirty.join(QStringLiteral("\n  ")) + QStringLiteral("\n\n"));
    text += QStringLiteral("\n\n") + tr("Succeeded: %1 / Failed: %2").arg(ok).arg(fail);
    setResult(text, fail > 0);
    emit logMessage(tr("Compile: %1 succeeded / %2 failed").arg(ok).arg(fail));
}

QString CompilePanel::configuredOutDir() const {
    const int scope = m_scope->currentData().toInt();
    const QString file = m_selectedFile.isEmpty() ? m_currentFile : m_selectedFile;
    const QString fileSuffix = QFileInfo(file).suffix();
    QString axPath;
    if (scope == ScopeProject || scope == ScopeTree) axPath = m_projectAx;
    else if (fileSuffix == "ax") axPath = file;
    else axPath = m_projectAx; // .axc: the project's out applies when inside the project
    if (axPath.isEmpty()) return QString();

    core::project::ax_config ax;
    std::string err;
    if (!core::project::parse_ax(axPath.toStdString(), ax, err)) return QString();
    if (scope == ScopeFile && fileSuffix != "ax") {
        const QString rel =
            QDir(QString::fromStdString(ax.dir)).relativeFilePath(QFileInfo(file).absoluteFilePath());
        if (rel.startsWith(QLatin1String("..")) || QDir::isAbsolutePath(rel)) return QString();
    }
    return QString::fromStdString(ax.out); // empty = not configured
}

void CompilePanel::setResult(const QString& _text, bool _error) {
    m_result->setProperty("state", _error ? QStringLiteral("error") : QStringLiteral("ok"));
    m_result->style()->unpolish(m_result);
    m_result->style()->polish(m_result);
    m_result->setPlainText(_text);
}

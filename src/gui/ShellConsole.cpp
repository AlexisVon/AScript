#include "ShellConsole.h"

#include "Icons.h"
#include "Settings.h"

#include <QClipboard>
#include <QColor>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
    constexpr int kMaxHistory = 200;

    QColor ansiColor(int _code) {
        switch (_code) {
        case 30: return QColor(0x28, 0x28, 0x28);
        case 31: return QColor(0xcc, 0x24, 0x1d);
        case 32: return QColor(0x98, 0x97, 0x1a);
        case 33: return QColor(0xd7, 0x99, 0x21);
        case 34: return QColor(0x45, 0x85, 0x88);
        case 35: return QColor(0xb1, 0x62, 0x86);
        case 36: return QColor(0x68, 0x9d, 0x6a);
        case 37: return QColor(0xa8, 0x99, 0x84);
        case 90: return QColor(0x92, 0x83, 0x74);
        case 91: return QColor(0xfb, 0x49, 0x34);
        case 92: return QColor(0xb8, 0xbb, 0x26);
        case 93: return QColor(0xfa, 0xbd, 0x2f);
        case 94: return QColor(0x83, 0xa5, 0x98);
        case 95: return QColor(0xd3, 0x86, 0x9b);
        case 96: return QColor(0x8e, 0xc0, 0x7c);
        case 97: return QColor(0xeb, 0xdb, 0xb2);
        default: return QColor();
        }
    }

    QString unquotePath(QString _arg) {
        _arg = _arg.trimmed();
        if (_arg.size() >= 2 &&
            ((_arg.front() == QLatin1Char('"') && _arg.back() == QLatin1Char('"')) ||
             (_arg.front() == QLatin1Char('\'') && _arg.back() == QLatin1Char('\'')))) {
            return _arg.mid(1, _arg.size() - 2);
        }
        return _arg;
    }
} // namespace

ShellConsole::ShellConsole(QWidget* _parent)
    : QWidget(_parent), m_cwd(QDir::currentPath()) {
    m_output = new QPlainTextEdit(this);
    m_output->setReadOnly(true);
    m_output->setMaximumBlockCount(10000);
    m_output->document()->setDocumentMargin(6);

    m_cwdLabel = new QLabel(this);
    m_cwdLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_stopBtn = new QToolButton(this);
    m_stopBtn->setIcon(gui::icons::load(QStringLiteral("stop"), QColor(0xfb, 0x49, 0x34)));
    m_stopBtn->setIconSize(QSize(14, 14));
    m_stopBtn->setAutoRaise(true);
    m_stopBtn->setToolTip(tr("Interrupt current command (Ctrl+C)"));
    m_stopBtn->setCursor(Qt::PointingHandCursor);
    m_stopBtn->setEnabled(false);
    connect(m_stopBtn, &QToolButton::clicked, this, &ShellConsole::interrupt);

    auto* copyBtn = new QToolButton(this);
    copyBtn->setIcon(gui::icons::load(QStringLiteral("copy")));
    copyBtn->setIconSize(QSize(14, 14));
    copyBtn->setAutoRaise(true);
    copyBtn->setToolTip(tr("Copy all output"));
    copyBtn->setCursor(Qt::PointingHandCursor);
    connect(copyBtn, &QToolButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_output->toPlainText());
    });

    auto* clearBtn = new QToolButton(this);
    clearBtn->setIcon(gui::icons::load(QStringLiteral("trash")));
    clearBtn->setIconSize(QSize(14, 14));
    clearBtn->setAutoRaise(true);
    clearBtn->setToolTip(tr("Clear output (Ctrl+L)"));
    clearBtn->setCursor(Qt::PointingHandCursor);
    connect(clearBtn, &QToolButton::clicked, this, &ShellConsole::clear);

    auto* bar = new QHBoxLayout;
    bar->setContentsMargins(6, 2, 6, 0);
    bar->setSpacing(2);
    bar->addWidget(m_cwdLabel, 1);
    bar->addWidget(m_stopBtn);
    bar->addWidget(copyBtn);
    bar->addWidget(clearBtn);

    m_prompt = new QLabel(this);
    m_prompt->setProperty("role", QStringLiteral("info"));
    m_prompt->setContentsMargins(4, 0, 4, 0);
    m_input = new QLineEdit(this);
    m_input->setFixedHeight(24);
    m_input->setPlaceholderText(tr("Enter shell command (Up/Down: history, Ctrl+C: interrupt, Ctrl+L: clear)"));
    m_input->installEventFilter(this);

    auto* inputRow = new QHBoxLayout;
    inputRow->setContentsMargins(2, 0, 2, 0);
    inputRow->setSpacing(2);
    inputRow->addWidget(m_prompt);
    inputRow->addWidget(m_input, 1);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(2);
    lay->addLayout(bar);
    lay->addWidget(m_output, 1);
    lay->addLayout(inputRow);

    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, &QProcess::readyReadStandardOutput, this, &ShellConsole::onReadyRead);
    connect(m_proc, &QProcess::finished, this, &ShellConsole::onFinished);
    connect(m_proc, &QProcess::errorOccurred, this, &ShellConsole::onErrorOccurred);

    m_killTimer = new QTimer(this);
    m_killTimer->setSingleShot(true);
    m_killTimer->setInterval(1500);
    connect(m_killTimer, &QTimer::timeout, this, [this] {
        if (m_proc->state() != QProcess::NotRunning) m_proc->kill();
    });

    connect(m_input, &QLineEdit::returnPressed, this, &ShellConsole::onReturnPressed);
    applySettings();
    updateCwdUi();
}

ShellConsole::~ShellConsole() {
    m_killTimer->stop();
    if (m_proc->state() != QProcess::NotRunning) {
        m_proc->kill();
        m_proc->waitForFinished(500);
    }
}

void ShellConsole::applySettings() {
    QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    f.setPointSize(Settings::outputFontSize());
    m_output->setFont(f);
    m_input->setFont(f);
    m_prompt->setFont(f);
}

void ShellConsole::setWorkingDirectory(const QString& _dir) {
    if (_dir.isEmpty() || !QFileInfo(_dir).isDir()) return;
    const QString abs = QDir(_dir).absolutePath();
    if (abs == m_cwd) return;
    if (m_proc->state() != QProcess::NotRunning) return;
    m_prevCwd = m_cwd;
    m_cwd = abs;
    updateCwdUi();
}

void ShellConsole::focusInput() {
    m_input->setFocus();
}

void ShellConsole::clear() {
    m_output->clear();
}

bool ShellConsole::eventFilter(QObject* _obj, QEvent* _ev) {
    if (_obj == m_input && _ev->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(_ev);
        if (ke->modifiers() == Qt::ControlModifier && ke->key() == Qt::Key_L) {
            clear();
            return true;
        }
        if (ke->modifiers() == Qt::ControlModifier && ke->key() == Qt::Key_C &&
            !m_input->hasSelectedText() && m_proc->state() != QProcess::NotRunning) {
            interrupt();
            return true;
        }
        if (m_proc->state() == QProcess::NotRunning) {
            if (ke->key() == Qt::Key_Up) {
                if (m_history.isEmpty() || m_histIdx <= 0) return true;
                if (m_histIdx == m_history.size()) m_histDraft = m_input->text();
                --m_histIdx;
                m_input->setText(m_history[m_histIdx]);
                return true;
            }
            if (ke->key() == Qt::Key_Down) {
                if (m_histIdx >= m_history.size()) return true;
                ++m_histIdx;
                m_input->setText(m_histIdx == m_history.size() ? m_histDraft : m_history[m_histIdx]);
                return true;
            }
        }
    }
    return QWidget::eventFilter(_obj, _ev);
}

void ShellConsole::onReturnPressed() {
    const QString raw = m_input->text();
    m_input->clear();

    if (m_proc->state() != QProcess::NotRunning) {
        m_proc->write((raw + QLatin1Char('\n')).toUtf8());
        appendPlain(raw + QLatin1Char('\n'), QColor(0x92, 0x83, 0x74));
        return;
    }

    const QString cmd = raw.trimmed();
    if (cmd.isEmpty()) return;

    if (m_history.isEmpty() || m_history.last() != cmd) {
        m_history.append(cmd);
        if (m_history.size() > kMaxHistory) m_history.removeFirst();
    }
    m_histIdx = m_history.size();
    m_histDraft.clear();

    if (cmd == QLatin1String("clear") || cmd == QLatin1String("cls")) {
        clear();
        return;
    }
    if (cmd == QLatin1String("cd") || cmd.startsWith(QLatin1String("cd ")) || cmd.startsWith(QLatin1String("cd\t"))) {
        appendPlain(m_prompt->text() + QLatin1Char(' ') + cmd + QLatin1Char('\n'), QColor(0x83, 0xa5, 0x98));
        runBuiltinCd(cmd.mid(2));
        return;
    }

    startCommand(cmd);
}

void ShellConsole::runBuiltinCd(const QString& _arg) {
    QString target = unquotePath(_arg);
    if (target.isEmpty() || target == QLatin1String("~")) {
        target = QDir::homePath();
    } else if (target == QLatin1String("-")) {
        target = m_prevCwd.isEmpty() ? m_cwd : m_prevCwd;
    } else if (target.startsWith(QLatin1String("~/")) || target.startsWith(QLatin1String("~\\"))) {
        target = QDir::homePath() + target.mid(1);
    }

    const QDir resolved = QDir(m_cwd).absoluteFilePath(target);
    if (!resolved.exists()) {
        appendPlain(tr("cd: directory not found: %1\n").arg(target), QColor(0xfb, 0x49, 0x34));
        return;
    }
    m_prevCwd = m_cwd;
    m_cwd = resolved.canonicalPath();
    if (m_cwd.isEmpty()) m_cwd = resolved.absolutePath();
    updateCwdUi();
}

void ShellConsole::startCommand(const QString& _cmd) {
    appendPlain(m_prompt->text() + QLatin1Char(' ') + _cmd + QLatin1Char('\n'), QColor(0x83, 0xa5, 0x98));
    m_fmt = QTextCharFormat();
    m_escBuf.clear();
    m_interrupted = false;

    m_proc->setWorkingDirectory(m_cwd);
#ifdef Q_OS_WIN
    m_proc->start(QStringLiteral("cmd.exe"), {QStringLiteral("/C"), _cmd});
#else
    const QString shell = qEnvironmentVariable("SHELL", QStringLiteral("/bin/sh"));
    m_proc->start(shell, {QStringLiteral("-c"), _cmd});
#endif
    setRunningUi(true);
}

void ShellConsole::interrupt() {
    if (m_proc->state() == QProcess::NotRunning) return;
    m_interrupted = true;
    m_proc->terminate();
    m_killTimer->start();
}

void ShellConsole::onReadyRead() {
    const QByteArray bytes = m_proc->readAllStandardOutput();
    if (!bytes.isEmpty()) appendAnsi(QString::fromLocal8Bit(bytes));
}

void ShellConsole::onFinished(int _exitCode, QProcess::ExitStatus _status) {
    m_killTimer->stop();
    onReadyRead();
    if (!m_escBuf.isEmpty()) {
        appendPlain(m_escBuf);
        m_escBuf.clear();
    }
    setRunningUi(false);

    if (m_interrupted || _status == QProcess::CrashExit) {
        appendPlain(tr("[Interrupted]\n"), QColor(0xfa, 0xbd, 0x2f));
    } else if (_exitCode != 0) {
        appendPlain(tr("[exit %1]\n").arg(_exitCode), QColor(0xfb, 0x49, 0x34));
    }
}

void ShellConsole::onErrorOccurred(QProcess::ProcessError _error) {
    if (_error == QProcess::FailedToStart) {
        m_killTimer->stop();
        setRunningUi(false);
        appendPlain(tr("Failed to start: %1\n").arg(m_proc->errorString()), QColor(0xfb, 0x49, 0x34));
    }
}

void ShellConsole::appendAnsi(const QString& _text) {
    QString data = m_escBuf + _text;
    m_escBuf.clear();
    data.replace(QLatin1String("\r\n"), QLatin1String("\n"));

    QScrollBar* sb = m_output->verticalScrollBar();
    const bool atBottom = sb->value() >= sb->maximum() - 2;
    const int keep = sb->value();
    const int before = m_output->blockCount();

    QTextCursor c(m_output->document());
    c.movePosition(QTextCursor::End);

    int i = 0;
    const int n = data.size();
    QString chunk;
    auto flushChunk = [&] {
        if (chunk.isEmpty()) return;
        c.insertText(chunk, m_fmt);
        chunk.clear();
    };

    while (i < n) {
        const QChar ch = data[i];
        if (ch == QLatin1Char('\r')) {
            flushChunk();
            c.movePosition(QTextCursor::StartOfBlock, QTextCursor::MoveAnchor);
            c.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
            c.removeSelectedText();
            ++i;
            continue;
        }
        if (ch != QLatin1Char('\x1b')) {
            chunk.append(ch);
            ++i;
            continue;
        }
        flushChunk();
        if (i + 1 >= n) {
            m_escBuf = data.mid(i);
            break;
        }
        const QChar next = data[i + 1];
        if (next == QLatin1Char('[')) {
            int j = i + 2;
            while (j < n && (data[j] < QLatin1Char('@') || data[j] > QLatin1Char('~'))) ++j;
            if (j >= n) {
                m_escBuf = data.mid(i);
                break;
            }
            if (data[j] == QLatin1Char('m')) applySgr(data.mid(i + 2, j - i - 2));
            i = j + 1;
        } else if (next == QLatin1Char(']')) {
            int j = i + 2;
            while (j < n && data[j] != QLatin1Char('\a')) {
                if (data[j] == QLatin1Char('\x1b') && j + 1 < n && data[j + 1] == QLatin1Char('\\')) {
                    j += 2;
                    break;
                }
                ++j;
            }
            if (j >= n) {
                m_escBuf = data.mid(i);
                break;
            }
            i = (data[j] == QLatin1Char('\a')) ? j + 1 : j;
        } else {
            i += 2;
        }
    }
    flushChunk();

    const int inserted = static_cast<int>(data.count(QLatin1Char('\n')));
    const int trimmed = qMax(0, before + inserted - m_output->blockCount());
    const int shift = trimmed * m_output->fontMetrics().lineSpacing();
    sb->setValue(atBottom ? sb->maximum() : qMax(0, keep - shift));
}

void ShellConsole::appendPlain(const QString& _text, const QColor& _color) {
    QScrollBar* sb = m_output->verticalScrollBar();
    const bool atBottom = sb->value() >= sb->maximum() - 2;
    const int keep = sb->value();
    const int before = m_output->blockCount();

    QTextCharFormat fmt;
    if (_color.isValid()) fmt.setForeground(_color);
    QTextCursor c(m_output->document());
    c.movePosition(QTextCursor::End);
    c.insertText(_text, fmt);

    const int inserted = static_cast<int>(_text.count(QLatin1Char('\n')));
    const int trimmed = qMax(0, before + inserted - m_output->blockCount());
    const int shift = trimmed * m_output->fontMetrics().lineSpacing();
    sb->setValue(atBottom ? sb->maximum() : qMax(0, keep - shift));
}

void ShellConsole::applySgr(const QString& _params) {
    if (_params.isEmpty()) {
        m_fmt = QTextCharFormat();
        return;
    }
    for (const QString& part : _params.split(QLatin1Char(';'))) {
        bool ok = false;
        const int code = part.isEmpty() ? 0 : part.toInt(&ok);
        if (!ok) continue;
        if (code == 0) {
            m_fmt = QTextCharFormat();
        } else if (code == 1) {
            m_fmt.setFontWeight(QFont::Bold);
        } else if (code == 22) {
            m_fmt.setFontWeight(QFont::Normal);
        } else if (code == 39) {
            m_fmt.clearForeground();
        } else {
            const QColor col = ansiColor(code);
            if (col.isValid()) m_fmt.setForeground(col);
        }
    }
}

void ShellConsole::updateCwdUi() {
    m_cwdLabel->setText(m_cwdLabel->fontMetrics().elidedText(m_cwd, Qt::ElideLeft, 480));
    m_cwdLabel->setToolTip(m_cwd);
    QString base = QFileInfo(m_cwd).fileName();
    if (base.isEmpty()) base = m_cwd;
#ifdef Q_OS_WIN
    m_prompt->setText(base + QStringLiteral(">"));
#else
    m_prompt->setText(base + QStringLiteral(" $"));
#endif
}

void ShellConsole::setRunningUi(bool _running) {
    m_stopBtn->setEnabled(_running);
    m_input->setPlaceholderText(_running ? tr("Command running (input sent to stdin, Ctrl+C: interrupt)")
                                         : tr("Enter shell command (Up/Down: history, Ctrl+C: interrupt, Ctrl+L: clear)"));
}

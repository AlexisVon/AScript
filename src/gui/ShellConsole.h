#ifndef AGUI_SHELLCONSOLE_H
#define AGUI_SHELLCONSOLE_H

#include <QProcess>
#include <QString>
#include <QStringList>
#include <QTextCharFormat>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTimer;
class QToolButton;

// ShellConsole — lightweight system shell tab (QProcess + built-in cd/clear + basic ANSI SGR)
class ShellConsole : public QWidget {
    Q_OBJECT

public:
    explicit ShellConsole(QWidget* _parent = nullptr);
    ~ShellConsole() override;

    void applySettings();
    void setWorkingDirectory(const QString& _dir);
    void focusInput();
    void clear();

protected:
    bool eventFilter(QObject* _obj, QEvent* _ev) override;

private:
    void onReturnPressed();
    void runBuiltinCd(const QString& _arg);
    void startCommand(const QString& _cmd);
    void interrupt();
    void onReadyRead();
    void onFinished(int _exitCode, QProcess::ExitStatus _status);
    void onErrorOccurred(QProcess::ProcessError _error);
    void appendAnsi(const QString& _text);
    void appendPlain(const QString& _text, const QColor& _color = QColor());
    void applySgr(const QString& _params);
    void updateCwdUi();
    void setRunningUi(bool _running);

    QPlainTextEdit* m_output = nullptr;
    QLineEdit* m_input = nullptr;
    QLabel* m_cwdLabel = nullptr;
    QLabel* m_prompt = nullptr;
    QToolButton* m_stopBtn = nullptr;
    QProcess* m_proc = nullptr;
    QTimer* m_killTimer = nullptr;

    QString m_cwd;
    QString m_prevCwd;
    QStringList m_history;
    int m_histIdx = 0;
    QString m_histDraft;
    QTextCharFormat m_fmt;
    QString m_escBuf;
    bool m_interrupted = false;
};

#endif // AGUI_SHELLCONSOLE_H

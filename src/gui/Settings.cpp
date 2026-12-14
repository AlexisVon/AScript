#include "Settings.h"

#include "proto/config.h"

#include "core/project.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLocale>
#include <QSettings>

namespace {

    // config file: ~/.config/AScript/AScript.conf
    QSettings& q() {
        static QSettings s(QStringLiteral("AScript"), QStringLiteral("AScript"));
        return s;
    }

    // frame_number — 0 or an in-range value; a stale value falls back to the default
    alx::uint_64 frame_number(const char* _key, alx::uint_64 _def, alx::uint_64 _lo, alx::uint_64 _hi) {
        const alx::uint_64 v =
            q().value(QLatin1String(_key), static_cast<qulonglong>(_def)).toULongLong();
        return v == 0 || (v >= _lo && v <= _hi) ? v : _def;
    }

} // namespace

QString Settings::editorFont() {
    return q().value(QStringLiteral("editor/fontFamily"), QStringLiteral("Fira Code")).toString();
}

int Settings::editorFontSize() {
    return q().value(QStringLiteral("editor/fontSize"), 9).toInt();
}

QString Settings::editorTheme() {
    return q().value(QStringLiteral("editor/theme"), QStringLiteral("gruvbox")).toString();
}

void Settings::setEditorTheme(const QString& _id) {
    q().setValue(QStringLiteral("editor/theme"), _id);
}

int Settings::outputFontSize() {
    return q().value(QStringLiteral("output/fontSize"), 9).toInt();
}

int Settings::uiScalePercent() {
    const int pct = q().value(QStringLiteral("ui/scale"), 100).toInt();
    switch (pct) {
    case 100:
    case 125:
    case 150:
    case 175:
    case 200: return pct;
    default: return 100; // only the settings page writes this; anything else is stale
    }
}

void Settings::setUiScalePercent(int _pct) {
    q().setValue(QStringLiteral("ui/scale"), _pct);
}

QString Settings::uiLanguage() {
    const QString v = q().value(QStringLiteral("ui/language"), QStringLiteral("auto")).toString();
    if (v == QLatin1String("en") || v == QLatin1String("zh_CN")) return v;
    return QStringLiteral("auto");
}

void Settings::setUiLanguage(const QString& _lang) {
    q().setValue(QStringLiteral("ui/language"), _lang);
}

QString Settings::effectiveLanguage() {
    const QString v = uiLanguage();
    if (v != QLatin1String("auto")) return v;
    return QLocale::system().language() == QLocale::Chinese
               ? QStringLiteral("zh_CN")
               : QStringLiteral("en");
}

bool Settings::formatOnSave() {
    return q().value(QStringLiteral("editor/formatOnSave"), true).toBool();
}

void Settings::setFormatOnSave(bool _on) {
    q().setValue(QStringLiteral("editor/formatOnSave"), _on);
}

QStringList Settings::userLibraryDirs() {
    return q().value(QStringLiteral("lib/userDirs")).toStringList();
}

void Settings::setUserLibraryDirs(const QStringList& _dirs) {
    q().setValue(QStringLiteral("lib/userDirs"), _dirs);
}

QStringList Settings::systemLibraryDirs() {
    QStringList out;
    for (const auto& p : core::project::system_library_paths())
        out << QString::fromStdString(p);
    return out;
}

bool Settings::completionEnabled() {
    return q().value(QStringLiteral("completion/enabled"), true).toBool();
}

int Settings::completionDelay() {
    return q().value(QStringLiteral("completion/delay"), 300).toInt();
}

int Settings::completionWindowItems() {
    return q().value(QStringLiteral("completion/windowItems"), 8).toInt();
}

int Settings::completionListLimit() {
    return q().value(QStringLiteral("completion/listLimit"), 32).toInt();
}

int Settings::completionCacheLimit() {
    return q().value(QStringLiteral("completion/cacheLimit"), 64).toInt();
}

void Settings::setCompletionCacheLimit(int _entries) {
    q().setValue(QStringLiteral("completion/cacheLimit"), qMax(0, _entries));
}

bool Settings::completionShowDesc() {
    return q().value(QStringLiteral("completion/showDesc"), true).toBool();
}

int Settings::completionFontSize() {
    return q().value(QStringLiteral("completion/fontSize"), 9).toInt();
}

bool Settings::hoverEnabled() {
    return q().value(QStringLiteral("hover/enabled"), true).toBool();
}

int Settings::hoverFontSize() {
    return q().value(QStringLiteral("hover/fontSize"), 9).toInt();
}

QStringList Settings::recentPaths() {
    QStringList out;
    for (const QString& p : q().value(QStringLiteral("recent/files")).toStringList())
        if (QFileInfo::exists(p)) out.append(p);
    return out.mid(0, 10);
}

void Settings::addRecentPath(const QString& _path) {
    if (_path.isEmpty()) return;
    const QString abs = QFileInfo(_path).absoluteFilePath();
    QStringList list = q().value(QStringLiteral("recent/files")).toStringList();
    list.removeAll(abs);
    list.prepend(abs);
    while (list.size() > 10) list.removeLast();
    q().setValue(QStringLiteral("recent/files"), list);
}

void Settings::removeRecentPath(const QString& _path) {
    if (_path.isEmpty()) return;
    const QString abs = QFileInfo(_path).absoluteFilePath();
    QStringList list = q().value(QStringLiteral("recent/files")).toStringList();
    list.removeAll(abs);
    list.removeAll(_path);
    q().setValue(QStringLiteral("recent/files"), list);
}

bool Settings::compileDebug() {
    return q().value(QStringLiteral("compile/debug"), false).toBool();
}

bool Settings::compileEmbed() {
    return q().value(QStringLiteral("compile/embed"), false).toBool();
}

int Settings::compileTarget() {
    const int t = q().value(QStringLiteral("compile/target"), 0).toInt();
    return (t >= 0 && t <= 2) ? t : 0;
}

void Settings::setCompileDebug(bool _on) {
    q().setValue(QStringLiteral("compile/debug"), _on);
}

void Settings::setCompileEmbed(bool _on) {
    q().setValue(QStringLiteral("compile/embed"), _on);
}

void Settings::setCompileTarget(int _target) {
    q().setValue(QStringLiteral("compile/target"), _target);
}

bool Settings::runnerEnabled() {
    return q().value(QStringLiteral("runner/enabled"), true).toBool();
}

QString Settings::runnerPath() {
    const QString configured = q().value(QStringLiteral("runner/path")).toString();
    if (!configured.isEmpty()) return configured;
    return QCoreApplication::applicationDirPath() + QStringLiteral("/axc-runner");
}

bool Settings::debugOnRun() {
    return q().value(QStringLiteral("runner/debug"), false).toBool();
}

bool Settings::multiThreadDebug() {
    return q().value(QStringLiteral("debug/multiThread"), false).toBool();
}

int Settings::debugViewLimit() {
    return qBound(1, q().value(QStringLiteral("debug/viewLimit"), 4).toInt(), 9);
}

alx::uint_32 Settings::runWallMs() {
    return static_cast<alx::uint_32>(q().value(QStringLiteral("runner/wallMs"), 0).toUInt());
}

alx::uint_64 Settings::runMemBytes() {
    return static_cast<alx::uint_64>(q().value(QStringLiteral("runner/memBytes"), 0).toULongLong());
}

alx::uint_64 Settings::runFrameMs() {
    return frame_number("runner/frameMs", proto::config::kFrameMsDefault, proto::config::kFrameMsMin,
                        proto::config::kFrameMsMax);
}

alx::uint_64 Settings::runFrameBytes() {
    return frame_number("runner/frameBytes", proto::config::kFrameBytesDefault,
                        proto::config::kFrameBytesMin, proto::config::kFrameBytesMax);
}

alx::uint_64 Settings::runTrimBytes() {
    return frame_number("runner/trimBytes", proto::config::kTrimBytesDefault, proto::config::kTrimBytesMin,
                        proto::config::kTrimBytesMax);
}

bool Settings::runLogFile() {
    return q().value(QStringLiteral("runner/logFile"), true).toBool();
}

void Settings::setRunnerEnabled(bool _on) {
    q().setValue(QStringLiteral("runner/enabled"), _on);
}

void Settings::setRunnerPath(const QString& _path) {
    q().setValue(QStringLiteral("runner/path"), _path);
}

void Settings::setRunWallMs(alx::uint_32 _ms) {
    q().setValue(QStringLiteral("runner/wallMs"), _ms);
}

void Settings::setRunMemBytes(alx::uint_64 _bytes) {
    q().setValue(QStringLiteral("runner/memBytes"), static_cast<qulonglong>(_bytes));
}

void Settings::setRunFrameMs(alx::uint_64 _ms) {
    q().setValue(QStringLiteral("runner/frameMs"), static_cast<qulonglong>(_ms));
}

void Settings::setRunFrameBytes(alx::uint_64 _bytes) {
    q().setValue(QStringLiteral("runner/frameBytes"), static_cast<qulonglong>(_bytes));
}

void Settings::setRunTrimBytes(alx::uint_64 _bytes) {
    q().setValue(QStringLiteral("runner/trimBytes"), static_cast<qulonglong>(_bytes));
}

void Settings::setRunLogFile(bool _on) {
    q().setValue(QStringLiteral("runner/logFile"), _on);
}

int Settings::breakpointKeepDays() {
    return q().value(QStringLiteral("debug/breakpointKeepDays"), 30).toInt();
}

void Settings::setBreakpointKeepDays(int _days) {
    q().setValue(QStringLiteral("debug/breakpointKeepDays"), qMax(0, _days));
}

int Settings::logKeepDays() {
    return q().value(QStringLiteral("runner/logKeepDays"), 7).toInt();
}

void Settings::setLogKeepDays(int _days) {
    q().setValue(QStringLiteral("runner/logKeepDays"), _days);
}

void Settings::setDebugOnRun(bool _on) {
    q().setValue(QStringLiteral("runner/debug"), _on);
}

void Settings::setMultiThreadDebug(bool _on) {
    q().setValue(QStringLiteral("debug/multiThread"), _on);
}

void Settings::setDebugViewLimit(int _limit) {
    q().setValue(QStringLiteral("debug/viewLimit"), qBound(1, _limit, 9));
}

const QList<ShortcutDef>& Settings::allShortcuts() {
    // function-local static: lazily built on the first call — QKeySequence
    // StandardKey construction needs a running QGuiApplication, so a namespace
    // static here would crash during static init
    static const QList<ShortcutDef> list = {
        {"file.new", QT_TRANSLATE_NOOP("Settings", "New"), QKeySequence::New},
        {"file.open", QT_TRANSLATE_NOOP("Settings", "Open"), QKeySequence::Open},
        {"file.save", QT_TRANSLATE_NOOP("Settings", "Save"), QKeySequence::Save},
        {"file.saveAs", QT_TRANSLATE_NOOP("Settings", "Save As"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)},
        {"file.saveAll", QT_TRANSLATE_NOOP("Settings", "Save All"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S)},
        {"file.close", QT_TRANSLATE_NOOP("Settings", "Close Tab"), QKeySequence(Qt::CTRL | Qt::Key_W)},
        {"file.exit", QT_TRANSLATE_NOOP("Settings", "Exit"), QKeySequence::Quit},
        {"edit.undo", QT_TRANSLATE_NOOP("Settings", "Undo"), QKeySequence::Undo},
        {"edit.redo", QT_TRANSLATE_NOOP("Settings", "Redo"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z)},
        {"edit.cut", QT_TRANSLATE_NOOP("Settings", "Cut"), QKeySequence::Cut},
        {"edit.copy", QT_TRANSLATE_NOOP("Settings", "Copy"), QKeySequence::Copy},
        {"edit.paste", QT_TRANSLATE_NOOP("Settings", "Paste"), QKeySequence::Paste},
        {"edit.comment", QT_TRANSLATE_NOOP("Settings", "Toggle Line Comment"), QKeySequence(Qt::CTRL | Qt::Key_Slash)},
        {"edit.find", QT_TRANSLATE_NOOP("Settings", "Find"), QKeySequence::Find},
        {"edit.replace", QT_TRANSLATE_NOOP("Settings", "Replace"), QKeySequence(Qt::CTRL | Qt::Key_H)},
        {"edit.findInFiles", QT_TRANSLATE_NOOP("Settings", "Find in Files"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F)},
        {"edit.gotoLine", QT_TRANSLATE_NOOP("Settings", "Go to Line"), QKeySequence(Qt::CTRL | Qt::Key_G)},
        {"edit.gotoDef", QT_TRANSLATE_NOOP("Settings", "Go to Definition"), QKeySequence(Qt::Key_F12)},
        {"edit.navBack", QT_TRANSLATE_NOOP("Settings", "Navigate Back"), QKeySequence(Qt::ALT | Qt::Key_Left)},
        {"line.cut", QT_TRANSLATE_NOOP("Settings", "Cut Line"), QKeySequence::Cut},
        {"line.copy", QT_TRANSLATE_NOOP("Settings", "Copy Line"), QKeySequence::Copy},
        {"line.paste", QT_TRANSLATE_NOOP("Settings", "Paste Line"), QKeySequence::Paste},
        {"line.moveUp", QT_TRANSLATE_NOOP("Settings", "Move Line Up"), QKeySequence(Qt::ALT | Qt::Key_Up)},
        {"line.moveDown", QT_TRANSLATE_NOOP("Settings", "Move Line Down"), QKeySequence(Qt::ALT | Qt::Key_Down)},
        {"line.insertBelow", QT_TRANSLATE_NOOP("Settings", "Insert Line Below"), QKeySequence(Qt::CTRL | Qt::Key_Return)},
        {"line.insertAbove", QT_TRANSLATE_NOOP("Settings", "Insert Line Above"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Return)},
        {"debug.run", QT_TRANSLATE_NOOP("Settings", "Run / Continue"), QKeySequence(Qt::Key_F5)},
        {"debug.runNoDebug", QT_TRANSLATE_NOOP("Settings", "Run Without Debugging"), QKeySequence(Qt::CTRL | Qt::Key_F5)},
        {"debug.rerun", QT_TRANSLATE_NOOP("Settings", "Rerun"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F5)},
        {"debug.stepOver", QT_TRANSLATE_NOOP("Settings", "Step Over"), QKeySequence(Qt::Key_F10)},
        {"debug.stepInto", QT_TRANSLATE_NOOP("Settings", "Step Into"), QKeySequence(Qt::Key_F11)},
        {"debug.stepOut", QT_TRANSLATE_NOOP("Settings", "Step Out"), QKeySequence(Qt::SHIFT | Qt::Key_F11)},
        {"debug.runToCursor", QT_TRANSLATE_NOOP("Settings", "Run to Cursor"), QKeySequence(Qt::CTRL | Qt::Key_F10)},
        {"debug.logpoint", QT_TRANSLATE_NOOP("Settings", "Logpoint (Current Line)"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_L)},
        {"debug.condition", QT_TRANSLATE_NOOP("Settings", "Conditional Breakpoint (Current Line)"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C)},
        {"console.open", QT_TRANSLATE_NOOP("Settings", "Open Console"), QKeySequence(Qt::CTRL | Qt::Key_QuoteLeft)},
        {"console.reset", QT_TRANSLATE_NOOP("Settings", "Reset Console"), QKeySequence()},
        {"debug.interrupt", QT_TRANSLATE_NOOP("Settings", "Interrupt"), QKeySequence(Qt::Key_Escape)},
        {"view.ast", QT_TRANSLATE_NOOP("Settings", "View AST"), QKeySequence(Qt::ALT | Qt::Key_A)},
        {"tool.compile", QT_TRANSLATE_NOOP("Settings", "Compile"), QKeySequence(Qt::CTRL | Qt::Key_B)},
        {"tool.format", QT_TRANSLATE_NOOP("Settings", "Format"), QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_F)},
    };
    return list;
}

QKeySequence Settings::shortcut(const QString& _id) {
    for (const auto& s : allShortcuts())
        if (_id == QLatin1String(s.id)) {
            const QString v = q().value(QStringLiteral("shortcut/") + _id).toString();
            return v.isEmpty() ? s.def : QKeySequence::fromString(v);
        }
    return {};
}

void Settings::resetShortcut(const QString& _id) {
    q().remove(QStringLiteral("shortcut/") + _id);
}

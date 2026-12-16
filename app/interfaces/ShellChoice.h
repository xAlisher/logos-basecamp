#pragma once

#include <QString>

// Which shell Basecamp starts with, shared by the host (app/window.cpp) and
// the shell's Settings page (src/ShellPrefs). Basecampium is the default shell,
// shown to people as "Basecamp"; the shell built into the host stays as
// "Basecamp Legacy".
//
// [BasecampShell] shell= holds the choice:
//   missing        → the default shell (a fresh profile)
//   "legacy"       → Basecamp Legacy ("" and "default" mean the same)
//   "basecampium"  → the default shell, chosen explicitly
namespace ShellChoice {

inline QString defaultShell() { return QStringLiteral("basecampium"); }
inline QString legacyValue() { return QStringLiteral("legacy"); }
inline QString settingsKey() { return QStringLiteral("BasecampShell/shell"); }
// The Basecamp shell's layout ("desktop", or missing = tabs). The host only
// clears it: a fallback to Legacy puts the layout back to tabs too, so trying
// Basecamp again doesn't start in the layout that failed.
inline QString layoutKey() { return QStringLiteral("BasecampShell/layout"); }

inline bool isLegacy(const QString& id)
{
    return id.isEmpty() || id == QLatin1String("legacy") || id == QLatin1String("default");
}

// The shell to start: "" = Basecamp Legacy (plugins/main_ui).
//   env              BASECAMP_SHELL, wins when set
//   hasSaved/saved   the Settings choice, if any
//   defaultAvailable the default shell ships with this host
// Only shells shipped with the host are started: anything else means Legacy,
// so a stray settings value can't make the host load an arbitrary library.
inline QString startShell(const QString& env, bool hasSaved, const QString& saved, bool defaultAvailable)
{
    QString wanted;
    if (!env.isEmpty())
        wanted = env;
    else if (hasSaved)
        wanted = saved;
    else
        wanted = defaultShell();
    if (isLegacy(wanted) || wanted != defaultShell() || !defaultAvailable)
        return QString();
    return wanted;
}

// A start that left its "starting" marker behind (the shell crashed, or the
// app was killed early) is a strike. A shell someone chose falls back to Legacy
// on the first strike; the default shell, which nobody chose, on the second in
// a row, so one killed run doesn't move a fresh profile off it for good.
inline int strikesToFallBack(bool explicitChoice) { return explicitChoice ? 1 : 2; }

// What Settings and messages call a shell.
inline QString displayName(const QString& id)
{
    return isLegacy(id) ? QStringLiteral("Basecamp Legacy") : QStringLiteral("Basecamp");
}

} // namespace ShellChoice

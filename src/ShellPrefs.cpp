#include "ShellPrefs.h"

#include "ShellChoice.h"

#include <QSettings>

ShellPrefs::ShellPrefs(QObject* parent) : QObject(parent) {}

QString ShellPrefs::chosen() const
{
    QSettings s;
    if (!s.contains(ShellChoice::settingsKey()))
        return ShellChoice::defaultShell();
    return ShellChoice::isLegacy(s.value(ShellChoice::settingsKey()).toString())
               ? ShellChoice::legacyValue()
               : ShellChoice::defaultShell();
}

QString ShellPrefs::running() const
{
#ifdef BASECAMPIUM
    return ShellChoice::defaultShell();
#else
    return ShellChoice::legacyValue();
#endif
}

void ShellPrefs::choose(const QString& id)
{
    const QString value = ShellChoice::isLegacy(id) ? ShellChoice::legacyValue() : ShellChoice::defaultShell();
    if (value == chosen())
        return;
    QSettings s;
    s.setValue(ShellChoice::settingsKey(), value);
    // A deliberate choice starts clean: no strikes left from an earlier crash.
    s.remove(QStringLiteral("BasecampShell/strikes"));
    emit chosenChanged();
}

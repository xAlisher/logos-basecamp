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

QString ShellPrefs::homeApp() const
{
    return QSettings().value(QStringLiteral("BasecampShell/home")).toString();
}

void ShellPrefs::chooseHome(const QString& app)
{
    if (app == homeApp())
        return;
    QSettings s;
    if (app.isEmpty())
        s.remove(QStringLiteral("BasecampShell/home"));
    else
        s.setValue(QStringLiteral("BasecampShell/home"), app);
    emit homeAppChanged();
}

bool ShellPrefs::toastsMuted() const
{
    return QSettings().value(QStringLiteral("BasecampShell/toastsMuted"), false).toBool();
}

void ShellPrefs::setToastsMuted(bool muted)
{
    if (muted == toastsMuted())
        return;
    QSettings s;
    if (muted)
        s.setValue(QStringLiteral("BasecampShell/toastsMuted"), true);
    else
        s.remove(QStringLiteral("BasecampShell/toastsMuted"));
    emit toastsMutedChanged();
}

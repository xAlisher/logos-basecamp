#include "ShellPrefs.h"

#include "ShellChoice.h"

#include <QSettings>

namespace {
const char* kWallpaperKey = "BasecampShell/wallpaper";
const char* kFitKey = "BasecampShell/wallpaperFit";
const char* kBuiltinWallpaper = ":/qt/qml/Basecamp/Icons/Basecamp/Icons/glowing-tents.jpg";
} // namespace

ShellPrefs::ShellPrefs(QObject* parent) : QObject(parent)
{
#ifdef BASECAMPIUM
    // Read once: the layout is built at start-up and changes on the next one.
    // BASECAMP_LAYOUT=tabs|desktop overrides it for one run (tests, safe start).
    const QString env = qEnvironmentVariable("BASECAMP_LAYOUT");
    m_runningLayout = (env == QLatin1String("tabs") || env == QLatin1String("desktop")) ? env : layout();
#endif
}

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

QString ShellPrefs::layout() const
{
    return QSettings().value(ShellChoice::layoutKey()).toString() == QLatin1String("desktop")
               ? QStringLiteral("desktop") : QStringLiteral("tabs");
}

void ShellPrefs::chooseLayout(const QString& layout)
{
    if ((layout != QLatin1String("tabs") && layout != QLatin1String("desktop")) || layout == this->layout())
        return;
    QSettings s;
    if (layout == QLatin1String("tabs"))
        s.remove(ShellChoice::layoutKey());
    else
        s.setValue(ShellChoice::layoutKey(), layout);
    // A deliberate choice starts clean, as a shell choice does, and counts as
    // choosing this shell: if it then fails to start, Basecamp falls back to
    // Legacy at the first strike (ShellChoice::strikesToFallBack).
    s.remove(QStringLiteral("BasecampShell/strikes"));
    if (!s.contains(ShellChoice::settingsKey()))
        s.setValue(ShellChoice::settingsKey(), running());
    emit layoutChanged();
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

QString ShellPrefs::wallpaper() const
{
    const QString v = QSettings().value(QLatin1String(kWallpaperKey)).toString();
    return v == QLatin1String("plain") ? v : QStringLiteral("basecamp");
}

void ShellPrefs::setWallpaper(const QString& id)
{
    if ((id != QLatin1String("basecamp") && id != QLatin1String("plain")) || id == wallpaper())
        return;
    QSettings().setValue(QLatin1String(kWallpaperKey), id);
    emit wallpaperChanged();
}

QString ShellPrefs::wallpaperFit() const
{
    const QString v = QSettings().value(QLatin1String(kFitKey)).toString();
    return (v == QLatin1String("fill") || v == QLatin1String("stretch")) ? v : QStringLiteral("fit");
}

void ShellPrefs::setWallpaperFit(const QString& fit)
{
    if ((fit != QLatin1String("fit") && fit != QLatin1String("fill") && fit != QLatin1String("stretch"))
        || fit == wallpaperFit())
        return;
    QSettings().setValue(QLatin1String(kFitKey), fit);
    emit wallpaperChanged();
}

QString ShellPrefs::wallpaperPath() const
{
    return wallpaper() == QLatin1String("plain") ? QString() : QLatin1String(kBuiltinWallpaper);
}

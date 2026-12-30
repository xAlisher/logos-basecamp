#include "WelcomeState.h"

#include <QDir>
#include <QSettings>

namespace {

const char* const kClosedKey = "welcome/closed";

QString statePath(const QString& baseDir)
{
    return QDir(baseDir).filePath(QStringLiteral("welcome.ini"));
}

} // namespace

namespace WelcomeState {

bool closed(const QString& baseDir)
{
    return QSettings(statePath(baseDir), QSettings::IniFormat).value(kClosedKey).toBool();
}

bool close(const QString& baseDir)
{
    // QSettings does not create missing parent directories.
    QDir().mkpath(baseDir);
    QSettings settings(statePath(baseDir), QSettings::IniFormat);
    settings.setValue(kClosedKey, true);
    settings.sync();
    return settings.status() == QSettings::NoError;
}

} // namespace WelcomeState

#include "OpenAppsStore.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace {
constexpr auto kAppsKey = "apps";
constexpr auto kFrontKey = "front";
constexpr auto kSectionKey = "section";
constexpr auto kOrderKey = "order";
constexpr auto kTitlesKey = "titles";
constexpr auto kIconsKey = "icons";
constexpr auto kReopeningKey = "reopening";
}

OpenAppsStore::OpenAppsStore(QString filePath)
    : m_path(std::move(filePath))
{
    QSettings settings(m_path, QSettings::IniFormat);
    // A hand-edited file: no blanks, no app twice, a front that is open.
    const auto read = [&settings](const char* key) {
        QStringList names = settings.value(key).toStringList();
        names.removeAll(QString());
        names.removeDuplicates();
        return names;
    };
    m_apps.names = read(kAppsKey);
    m_apps.order = read(kOrderKey);
    m_apps.section = settings.value(kSectionKey).toString();
    const QString front = settings.value(kFrontKey).toString();
    if (m_apps.names.contains(front)) m_apps.front = front;
    m_reopening = settings.value(kReopeningKey, false).toBool();
    const auto readEach = [this, &settings](const char* key) {
        QHash<QString, QString> each;
        settings.beginGroup(key);
        for (const QString& name : std::as_const(m_apps.names))
            if (const QString value = settings.value(name).toString(); !value.isEmpty()) each.insert(name, value);
        settings.endGroup();
        return each;
    };
    m_apps.titles = readEach(kTitlesKey);
    m_apps.icons = readEach(kIconsKey);
}

void OpenAppsStore::setApps(const Apps& apps)
{
    if (apps == m_apps && !m_unsaved) return;
    m_apps = apps;
    save();
}

bool OpenAppsStore::setReopening(bool reopening)
{
    if (reopening == m_reopening && !m_unsaved) return true;
    m_reopening = reopening;
    if (save()) return true;
    if (reopening) m_reopening = false;
    return false;
}

bool OpenAppsStore::save()
{
    // QSettings makes no folder, and fails silently without one.
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QSettings settings(m_path, QSettings::IniFormat);
    settings.setValue(kAppsKey, m_apps.names);
    settings.setValue(kFrontKey, m_apps.front);
    settings.setValue(kSectionKey, m_apps.section);
    settings.setValue(kOrderKey, m_apps.order);
    const auto writeEach = [&settings](const char* key, const QHash<QString, QString>& each) {
        settings.remove(key);
        settings.beginGroup(key);
        for (auto it = each.cbegin(); it != each.cend(); ++it) settings.setValue(it.key(), it.value());
        settings.endGroup();
    };
    writeEach(kTitlesKey, m_apps.titles);
    writeEach(kIconsKey, m_apps.icons);
    if (m_reopening)
        settings.setValue(kReopeningKey, true);
    else
        settings.remove(kReopeningKey);
    settings.sync();
    m_unsaved = settings.status() != QSettings::NoError;
    if (m_unsaved)
        qWarning() << "OpenAppsStore: failed to write" << m_path << "status:" << settings.status();
    return !m_unsaved;
}

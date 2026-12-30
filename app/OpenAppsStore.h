#pragma once

#include <QString>
#include <QStringList>

// The workspace apps open when Basecamp last quit, in the order they opened,
// the one in front and the section shown: what FrameService::restoreApps
// brings back; and the shell's own order, for the shell. With them,
// whether a start reopening them didn't get 15 s in, so an app that brings
// Basecamp down isn't reopened at every start. <user dir>/open-apps.ini.
class OpenAppsStore {
public:
    struct Apps {
        QStringList names;
        QString front;
        QString section;
        QStringList order;
        bool operator==(const Apps& o) const
        {
            return names == o.names && front == o.front && section == o.section && order == o.order;
        }
    };

    explicit OpenAppsStore(QString filePath);

    Apps apps() const { return m_apps; }
    // Writes only a change.
    void setApps(const Apps& apps);

    // Set while a start reopens them, until 15 s after they came. False if
    // it couldn't be written: a mark then isn't set. A write that failed is
    // made again at the next call, changed or not.
    bool reopening() const { return m_reopening; }
    bool setReopening(bool reopening);

private:
    bool save();

    QString m_path;
    bool m_unsaved = false;
    Apps m_apps;
    bool m_reopening = false;
};

#pragma once

#include <QAbstractItemModel>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

// FrameClient — the shell's C++ hand on Basecamp's frame service
// (basecamp.api.frame, `backend.frame`): typed reads of its apps, the app in
// front and the section shown, and its actions. It holds no state of its own:
// each read goes to the service, through its metaobject, as the shell may not
// name a host class. QML binds to the service itself.
class FrameClient : public QObject
{
    Q_OBJECT

public:
    struct App {
        QString name;
        QString title;
        // A ShellSection: the workspace, or the section it is shown as.
        int section = 0;
        bool stopped = false;
        // The URL of its icon, empty if it has none.
        QString iconPath;
    };

    // `service` is borrowed: the host's, and it outlives the shell.
    explicit FrameClient(QObject* service, QObject* parent = nullptr);

    QObject* service() const { return m_service; }
    // Reads and asks nothing more: the shell is going.
    void detach();
    // Rows are only added and removed (FrameService's FrameApps).
    QAbstractItemModel* apps() const { return m_apps; }
    int count() const;
    App at(int row) const;
    // -1 if it isn't open.
    int rowOf(const QString& name) const;
    QString front() const;
    // A ShellSection.
    int section() const;
    // What keepOrder was last given before this start.
    QStringList lastOrder() const;
    // Those on their way, brought back, opened or reopened: name, title, icon.
    QList<App> comingApps() const;
    bool isLoading(const QString& name) const;
    bool isComing(const QString& name) const;
    // Whether the launcher has it: installed, or it couldn't open.
    bool isInstalled(const QString& name) const;

public slots:
    // Slots, so a view's signals connect to them; each answers whether
    // Basecamp took it.
    bool open(const QString& name);
    bool close(const QString& name);
    bool reopen(const QString& name);
    bool bringToFront(const QString& name);
    bool go(int section);
    // FrameService's restoreApps and keepOrder.
    bool restoreApps();
    bool keepOrder(const QStringList& order);

signals:
    void frontChanged();
    void sectionChanged();
    void comingAppsChanged();

private:
    template <typename... Arguments>
    bool ask(const char* method, const Arguments&... arguments);
    QVariant read(const char* property) const;

    QPointer<QObject> m_service;
    QPointer<QAbstractItemModel> m_apps;
    QHash<QByteArray, int> m_roles;
};

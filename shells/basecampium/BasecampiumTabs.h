#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QStringList>

// The tabs of Basecampium's bar, in the order they opened: a tab for each app
// open in the workspace, by its name, and one for each section shown, the
// workspace's being the New tab. BasecampiumFrame keeps it; TabStrip.qml draws
// it, and has the words and icons of the sections.
class BasecampiumTabs : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role {
        KeyRole = Qt::UserRole + 1,
        // An app's; a section's tab has its section's name instead.
        TitleRole,
        IconPathRole,
        SectionRole,
        CurrentRole,
    };

    // The key of a section's tab: "section:settings". An app's is its name.
    static QString sectionKey(int section);
    // The section of such a key, -1 for an app's.
    static int sectionOf(const QString& key);
    static QString newTab();

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool contains(const QString& key) const { return rowOf(key) >= 0; }
    // -1 for none.
    int rowOf(const QString& key) const;
    // Empty past the ends.
    QString keyAt(int row) const { return m_tabs.value(row).key; }
    // The tab of what shows, marked; empty while what showed goes.
    QString current() const { return m_current; }
    // The tab to show once this one goes: the next, else the one before, else
    // the New tab.
    QString beside(const QString& key) const;
    // None for a tab that has gone, as a menu's may meanwhile.
    QStringList others(const QString& key) const;
    // Those to its right.
    QStringList after(const QString& key) const;

    // All but the New tab, in their order.
    QStringList order() const;
    // One's at the last quit: a tab in it goes back to its place among them,
    // once.
    void setLastOrder(const QStringList& order) { m_lastOrder = m_toPlace = order; }

    // Last, but before the New tab.
    void add(const QString& key, const QString& title = {}, const QString& iconPath = {});
    void remove(const QString& key);
    // The tab removed last and not here again, and forgets it; empty for none.
    QString takeLastRemoved();
    void mark(const QString& key);

private:
    struct Tab {
        QString key;
        QString title;
        QString iconPath;
    };

    int placeFor(const QString& key);

    QList<Tab> m_tabs;
    QStringList m_lastOrder;
    QStringList m_toPlace;   // of it, not here yet
    QStringList m_removed;   // the last one last
    QString m_current;
};

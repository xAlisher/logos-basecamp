#include "BasecampiumTabs.h"

#include "ShellSections.h"

#include <utility>

namespace {
constexpr QLatin1StringView kSection("section:");
}

QString BasecampiumTabs::sectionKey(int section)
{
    return kSection + ShellSection::nameOf(section);
}

int BasecampiumTabs::sectionOf(const QString& key)
{
    return key.startsWith(kSection) ? ShellSection::fromName(key.mid(kSection.size())) : -1;
}

QString BasecampiumTabs::newTab()
{
    return sectionKey(ShellSection::Workspace);
}

int BasecampiumTabs::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(m_tabs.size());
}

QVariant BasecampiumTabs::data(const QModelIndex& index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) return {};
    const Tab& tab = m_tabs.at(index.row());
    switch (role) {
    case KeyRole: return tab.key;
    case TitleRole: return tab.title;
    case IconPathRole: return tab.iconPath;
    case SectionRole: return tab.key.startsWith(kSection) ? tab.key.mid(kSection.size()) : QString();
    case CurrentRole: return tab.key == m_current;
    }
    return {};
}

QHash<int, QByteArray> BasecampiumTabs::roleNames() const
{
    return {{KeyRole, "key"}, {TitleRole, "title"}, {IconPathRole, "iconPath"},
            {SectionRole, "section"}, {CurrentRole, "current"}};
}

int BasecampiumTabs::rowOf(const QString& key) const
{
    for (int row = 0; row < m_tabs.size(); ++row)
        if (m_tabs.at(row).key == key) return row;
    return -1;
}

QString BasecampiumTabs::beside(const QString& key) const
{
    const int row = rowOf(key);
    if (row >= 0 && row + 1 < m_tabs.size()) return m_tabs.at(row + 1).key;
    return row > 0 ? m_tabs.at(row - 1).key : newTab();
}

QStringList BasecampiumTabs::others(const QString& key) const
{
    QStringList keys;
    if (!contains(key)) return keys;
    for (const Tab& tab : m_tabs)
        if (tab.key != key) keys << tab.key;
    return keys;
}

QStringList BasecampiumTabs::after(const QString& key) const
{
    return others(key).mid(rowOf(key));
}

QStringList BasecampiumTabs::order() const
{
    QStringList keys;
    for (const Tab& tab : m_tabs)
        if (tab.key != newTab()) keys << tab.key;
    return keys;
}

void BasecampiumTabs::add(const QString& key, const QString& title, const QString& iconPath)
{
    if (const int row = rowOf(key); row >= 0) {
        if (title.isEmpty()) return;
        m_tabs[row] = {key, title, iconPath};
        emit dataChanged(index(row), index(row), {TitleRole, IconPathRole});
        return;
    }
    m_removed.removeIf([&key](const Removed& tab) { return tab.key == key; });
    int row = m_current == newTab() ? rowOf(m_current) : int(m_tabs.size());
    if (key == m_taken.key) row = qMin(int(m_tabs.size()), std::exchange(m_taken, {{}, 0}).row);
    beginInsertRows({}, row, row);
    m_tabs.insert(row, {key, title, iconPath});
    endInsertRows();
}

void BasecampiumTabs::remove(const QString& key)
{
    const int row = rowOf(key);
    if (row < 0) return;
    beginRemoveRows({}, row, row);
    m_tabs.removeAt(row);
    endRemoveRows();
    if (key == m_current) m_current.clear();
    if (key != newTab()) m_removed.append({key, row});
}

void BasecampiumTabs::move(const QString& key, int row)
{
    const int from = rowOf(key);
    if (from < 0) return;
    const int to = qBound(0, row, int(m_tabs.size()) - 1);
    if (to == from) return;
    // Qt's place for it is before the row moves away.
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_tabs.move(from, to);
    endMoveRows();
}

QString BasecampiumTabs::takeLastRemoved()
{
    m_taken = m_removed.isEmpty() ? Removed{{}, 0} : m_removed.takeLast();
    return m_taken.key;
}

void BasecampiumTabs::mark(const QString& key)
{
    if (key == m_current) return;
    for (const QString& changed : {std::exchange(m_current, key), key})
        if (const int row = rowOf(changed); row >= 0)
            emit dataChanged(index(row), index(row), {CurrentRole});
}

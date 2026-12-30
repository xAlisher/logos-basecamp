#include "ClosedApps.h"

#include <QScopedValueRollback>

#include <algorithm>
#include <utility>

ClosedApps::ClosedApps(std::function<bool()> starting, QObject* parent)
    : QObject(parent)
    , m_starting(std::move(starting))
{
    m_limit.setSingleShot(true);
    m_limit.setInterval(15000);
    connect(&m_limit, &QTimer::timeout, this, &ClosedApps::takeDownNow);
}

void ClosedApps::add(const QString& name, std::function<void()> step)
{
    m_steps.append({name, std::move(step)});
    QMetaObject::invokeMethod(this, &ClosedApps::next, Qt::QueuedConnection);
}

bool ClosedApps::contains(const QString& name) const
{
    return std::any_of(m_steps.cbegin(), m_steps.cend(), [&](const auto& step) { return step.first == name; });
}

void ClosedApps::next()
{
    if (m_busy || m_steps.isEmpty()) return;
    if (!m_now && m_starting()) {
        if (!m_limit.isActive()) m_limit.start();
        return;
    }
    do takeStep(); while (m_now && !m_steps.isEmpty());
    // One a turn: a click or a key goes between them.
    QMetaObject::invokeMethod(this, &ClosedApps::next, Qt::QueuedConnection);
}

void ClosedApps::takeDownNow()
{
    // Asked within a step: next() goes on with the others after it.
    m_now = !m_steps.isEmpty();
    while (!m_busy && !m_steps.isEmpty()) takeStep();
}

void ClosedApps::takeStep()
{
    {
        const QScopedValueRollback busy(m_busy, true);
        const auto step = m_steps.first().second;
        step();
        m_steps.removeFirst();
    }
    if (!m_steps.isEmpty()) return;
    m_now = false;
    m_limit.stop();
    emit gone();
}

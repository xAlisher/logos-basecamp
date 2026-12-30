#pragma once

#include <QObject>
#include <QPair>
#include <QStringList>
#include <QTimer>

#include <functional>

// What is left of closed apps: their views, processes and backends. Taking
// them down keeps the main thread busy for up to a second, and the core then
// refuses the first calls of an app that starts meanwhile
// (logos-basecamp#558). So each step waits until no app starts, and the next
// start waits for the steps.
class ClosedApps : public QObject {
    Q_OBJECT

public:
    // `starting`: whether an app starts now; tell next() when that changes.
    explicit ClosedApps(std::function<bool()> starting, QObject* parent = nullptr);

    // A step of taking `name` down, after those before it; never within this
    // call: a click's view may go with it.
    void add(const QString& name, std::function<void()> step);
    // Until its last step is done.
    bool contains(const QString& name) const;
    bool isEmpty() const { return m_steps.isEmpty(); }
    // All of it at once, whatever starts: quitting, or its files go.
    void takeDownNow();
    // How long an app may start before the steps no longer wait for it.
    void setLimitMs(int ms) { m_limit.setInterval(ms); }

public slots:
    // The next step, if no app starts.
    void next();

signals:
    // Nothing is left.
    void gone();

private:
    void takeStep();

    const std::function<bool()> m_starting;
    QList<QPair<QString, std::function<void()>>> m_steps;
    // A step may run an event loop of its own.
    bool m_busy = false;
    bool m_now = false;
    QTimer m_limit;
};

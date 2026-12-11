#pragma once

#include <QObject>
#include <QString>

// Home's widget grid as it was left (src/Basecamp/Shell/HomeGrid.js
// settingsOf): which widgets are hidden and one layout per column count,
// kept as JSON in the shell's settings. The page makes it safe on reading
// (fromSettings); this only stores text of a bounded size.
class HomeLayoutStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY layoutChanged)

public:
    // More than home ever writes (four widgets, four layouts).
    static constexpr int kMaxBytes = 16 * 1024;

    explicit HomeLayoutStore(QObject* parent = nullptr);

    QString layout() const { return m_layout; }
    // Refused (and not stored) past kMaxBytes.
    void setLayout(const QString& layout);

signals:
    void layoutChanged();

private:
    QString m_layout;
};

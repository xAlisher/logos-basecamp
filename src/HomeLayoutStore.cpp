#include "HomeLayoutStore.h"

#include <QSettings>

namespace {
const QString kKey = QStringLiteral("Home/layout");
}

HomeLayoutStore::HomeLayoutStore(QObject* parent)
    : QObject(parent)
    , m_layout(QSettings().value(kKey).toString())
{
    if (m_layout.size() > kMaxBytes)
        m_layout.clear();
}

void HomeLayoutStore::setLayout(const QString& layout)
{
    if (layout == m_layout || layout.size() > kMaxBytes)
        return;
    m_layout = layout;
    QSettings().setValue(kKey, m_layout);
    emit layoutChanged();
}

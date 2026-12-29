#include "ui/monitor_card.h"

#include "ui/elided_label.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>

namespace monitor
{

MonitorCard::MonitorCard(const QString& title, QWidget* parent)
    : TouchToolButton(parent)
{
    setObjectName(QStringLiteral("monitorCard"));
    setAccessibleName(title);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 7, 10, 7);
    auto* content = new QWidget(this);
    content->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(content);

    auto* cardLayout = new QVBoxLayout(content);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(4);

    auto* heading = new QHBoxLayout();
    auto* titleLabel = new QLabel(title, content);
    titleLabel->setObjectName(QStringLiteral("cardTitle"));
    heading->addWidget(titleLabel, 1);
    m_arrowLabel = new QLabel(QStringLiteral("→"), content);
    m_arrowLabel->setObjectName(QStringLiteral("cardArrow"));
    heading->addWidget(m_arrowLabel);
    cardLayout->addLayout(heading);

    m_hardwareNameLabel = new ElidedLabel(content);
    m_hardwareNameLabel->setObjectName(QStringLiteral("hardwareName"));
    m_hardwareNameLabel->hide();
    cardLayout->addWidget(m_hardwareNameLabel);

    auto* separator = new QFrame(content);
    separator->setObjectName(QStringLiteral("cardSeparator"));
    cardLayout->addWidget(separator);

    m_bodyLayout = new QVBoxLayout();
    m_bodyLayout->setContentsMargins(0, 0, 0, 0);
    m_bodyLayout->setSpacing(4);
    cardLayout->addLayout(m_bodyLayout, 1);
    setCursor(Qt::PointingHandCursor);
}

void MonitorCard::setHardwareName(const QString& name)
{
    m_hardwareNameLabel->setFullText(name);
    m_hardwareNameLabel->setVisible(!name.isEmpty());
}

void MonitorCard::setInteractive(bool interactive)
{
    if (isEnabled() == interactive)
        return;

    setEnabled(interactive);
    m_arrowLabel->setVisible(interactive);
    setCursor(interactive ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

QVBoxLayout* MonitorCard::bodyLayout() const noexcept
{
    return m_bodyLayout;
}

} // namespace monitor


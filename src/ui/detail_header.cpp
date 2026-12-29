#include "ui/detail_header.h"

#include "ui/connection_status_widget.h"
#include "ui/elided_label.h"
#include "ui/touch_tool_button.h"

#include <QHBoxLayout>

namespace monitor
{

DetailHeader::DetailHeader(QWidget* parent)
    : QWidget(parent)
{
    setFixedHeight(40);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    auto* backButton = new TouchToolButton(this);
    backButton->setObjectName(QStringLiteral("backButton"));
    backButton->setText(QStringLiteral("← 返回"));
    backButton->setAutoRaise(true);
    backButton->setCursor(Qt::PointingHandCursor);
    backButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    backButton->setMinimumSize(72, 40);

    m_titleLabel = new ElidedLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("detailTitle"));
    m_titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    layout->addWidget(backButton);
    layout->addWidget(m_titleLabel, 1);
    m_connectionStatus = new ConnectionStatusWidget(this);
    layout->addWidget(m_connectionStatus);

    connect(backButton, &QToolButton::clicked, this, &DetailHeader::backRequested);
}

void DetailHeader::setSnapshot(const QString& title, const MonitorSnapshot& snapshot)
{
    m_titleLabel->setFullText(title);
    m_connectionStatus->setSnapshot(snapshot);
}

} // namespace monitor


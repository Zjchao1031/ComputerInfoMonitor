#include "ui/cpu_sensor_tree.h"

#include "reading_display.h"
#include "ui/theme.h"

#include <QAbstractItemModel>
#include <QAbstractListModel>
#include <QCache>
#include <QColor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QHideEvent>
#include <QModelIndex>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSize>
#include <QStringLiteral>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTouchEvent>
#include <QVariant>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace monitor
{

namespace
{

constexpr int kRowHeight = 20;
constexpr int kValueColumnWidth = 84;
constexpr int kHorizontalPadding = 4;
constexpr int kSensorIndent = 14;
// 在 1024×600 屏幕上保留约四屏行图，避免遍历长列表时持续积累位图。
constexpr int kCachedRows = 96;

struct CoreSortKey
{
    int coreFamily{0};
    int coreIndex{0};
    int variant{0};
};

CoreSortKey coreSortKey(const QString& sensorName)
{
    static const QRegularExpression coreExpression(QStringLiteral(R"(^([PE])-Core\s*#([0-9]+)(?:\s+(.*))?$)"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = coreExpression.match(sensorName.trimmed());
    if (!match.hasMatch())
        return CoreSortKey{};

    CoreSortKey key;
    key.coreFamily = match.captured(1).compare(QStringLiteral("P"), Qt::CaseInsensitive) == 0 ? 1 : 2;

    bool indexIsValid = false;
    key.coreIndex = match.captured(2).toInt(&indexIsValid);
    if (!indexIsValid)
        return CoreSortKey{};

    key.variant = match.captured(3).trimmed().isEmpty() ? 0 : 1;
    return key;
}

bool temperatureSensorLessThan(const CoreSortKey& leftKey, const CoreSortKey& rightKey)
{
    if (leftKey.coreFamily != rightKey.coreFamily)
        return leftKey.coreFamily < rightKey.coreFamily;

    if (leftKey.coreFamily == 0)
        return false;

    if (leftKey.coreIndex != rightKey.coreIndex)
        return leftKey.coreIndex < rightKey.coreIndex;

    return leftKey.variant < rightKey.variant;
}

bool available(const SensorReading& sensor)
{
    return hasReading(sensor.current);
}

QString sensorValueText(const SensorReading& sensor)
{
    if (available(sensor))
        return QStringLiteral("%1 %2").arg(readingNumber(*sensor.current.value, 1), sensor.current.unit);

    return QStringLiteral("--");
}

} // namespace

class CpuSensorModel final : public QAbstractListModel
{
public:
    enum RowRole
    {
        NameRole = Qt::UserRole + 1,
        ValueRole,
        IsGroupRole,
        AvailableRole
    };

    struct Row
    {
        qsizetype groupIndex;
        qsizetype sensorIndex;
        QString name;
        QString valueText;
        bool available{false};
    };

    [[nodiscard]] const Row& rowAt(int index) const
    {
        return m_rows.at(index);
    }

    [[nodiscard]] const QString& cacheKey(const Row& row) const
    {
        if (row.sensorIndex < 0)
            return row.name;
        return m_groups.at(row.groupIndex).sensors.at(row.sensorIndex).sensorId;
    }

    explicit CpuSensorModel(QObject* parent = nullptr)
        : QAbstractListModel(parent)
    {
    }

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override
    {
        return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
    }

    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override
    {
        const int count = static_cast<int>(m_rows.size());
        if (!index.isValid() || index.row() < 0 || index.row() >= count)
            return {};

        const Row& row = m_rows.at(index.row());
        switch (role)
        {
        case Qt::DisplayRole:
        case NameRole:
        case Qt::ToolTipRole:
            return row.name;
        case Qt::AccessibleTextRole:
            return row.valueText.isEmpty() ? row.name : row.name + QLatin1Char(' ') + row.valueText;
        case ValueRole:
            return row.valueText;
        case IsGroupRole:
            return row.sensorIndex < 0;
        case AvailableRole:
            return row.available;
        default:
            return {};
        }
    }

    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override
    {
        if (!index.isValid())
            return Qt::NoItemFlags;

        return Qt::ItemIsEnabled;
    }

    [[nodiscard]] std::optional<int> setGroups(const QVector<SensorGroup>& groups, int firstRow)
    {
        if (m_groups.constData() == groups.constData() && m_groups.size() == groups.size())
            return std::nullopt;

        if (!topologyMatches(groups))
        {
            const auto anchor = firstRow > 0 ? rowKey(firstRow) : std::nullopt;
            beginResetModel();
            m_groups = groups;
            rebuildRows();
            endResetModel();

            // 同一标识可能出现多次。原位置仍匹配就不移动，否则再查找原分组或传感器。
            if (anchor && rowKey(firstRow) != anchor)
            {
                for (int i = 0; i < rowCount(); ++i)
                {
                    if (rowKey(i) == anchor)
                        return i;
                }
            }
            return firstRow;
        }

        // 按上次排序建立的行映射查找原始读数，仅使显示文字变化的连续行失效。
        int firstChanged = -1;
        for (int row = 0; row < m_rows.size(); ++row)
        {
            if (updateValue(m_rows[row], groups))
            {
                if (firstChanged < 0)
                    firstChanged = row;
            }
            else if (firstChanged >= 0)
            {
                notifyChanged(firstChanged, row - 1);
                firstChanged = -1;
            }
        }
        if (firstChanged >= 0)
            notifyChanged(firstChanged, rowCount() - 1);

        m_groups = groups;
        return std::nullopt;
    }

private:
    [[nodiscard]] std::optional<std::pair<SensorCategory, QString>> rowKey(int index) const
    {
        if (index < 0 || index >= rowCount())
            return std::nullopt;
        const Row& row = m_rows.at(index);
        const SensorGroup& group = m_groups.at(row.groupIndex);
        if (row.sensorIndex < 0)
            return std::make_pair(group.category, QString{});
        const QString& id = group.sensors.at(row.sensorIndex).sensorId;
        if (id.isEmpty())
            return std::nullopt;
        return std::make_pair(group.category, id);
    }

    void notifyChanged(int first, int last)
    {
        emit dataChanged(index(first), index(last), {ValueRole, AvailableRole, Qt::AccessibleTextRole});
    }

    [[nodiscard]] bool updateValue(Row& row, const QVector<SensorGroup>& groups)
    {
        if (row.sensorIndex < 0)
            return false;

        const auto& previous = m_groups.at(row.groupIndex).sensors.at(row.sensorIndex).current;
        const auto& sensor = groups.at(row.groupIndex).sensors.at(row.sensorIndex);
        if (previous.value == sensor.current.value && previous.unit == sensor.current.unit)
            return false;

        const QString text = sensorValueText(sensor);
        if (row.valueText == text)
            return false;

        row.valueText = text;
        row.available = available(sensor);
        return true;
    }

    [[nodiscard]] bool topologyMatches(const QVector<SensorGroup>& groups) const
    {
        if (m_groups.size() != groups.size())
            return false;

        for (qsizetype i = 0; i < groups.size(); ++i)
        {
            const SensorGroup& oldGroup = m_groups.at(i);
            const SensorGroup& group = groups.at(i);
            if (oldGroup.category != group.category || oldGroup.title != group.title || oldGroup.sensors.size() != group.sensors.size())
                return false;

            for (qsizetype j = 0; j < group.sensors.size(); ++j)
            {
                const SensorReading& oldSensor = oldGroup.sensors.at(j);
                const SensorReading& sensor = group.sensors.at(j);
                if (oldSensor.sensorId != sensor.sensorId || oldSensor.name != sensor.name || oldSensor.type != sensor.type)
                    return false;
            }
        }
        return true;
    }

    void rebuildRows()
    {
        struct VisibleSensor
        {
            qsizetype index;
            CoreSortKey sortKey;
        };

        m_rows.clear();
        for (qsizetype i = 0; i < m_groups.size(); ++i)
        {
            const SensorGroup& group = m_groups.at(i);
            const bool temperature = group.category == SensorCategory::Temperature;
            QVector<VisibleSensor> visible;
            visible.reserve(group.sensors.size());
            for (qsizetype j = 0; j < group.sensors.size(); ++j)
            {
                const SensorReading& sensor = group.sensors.at(j);
                if (shouldDisplaySensor(sensor))
                    visible.append({j, temperature ? coreSortKey(sensor.name) : CoreSortKey{}});
            }

            if (visible.isEmpty())
                continue;
            if (temperature)
            {
                std::stable_sort(visible.begin(), visible.end(), [](const VisibleSensor& left, const VisibleSensor& right)
                {
                    return temperatureSensorLessThan(left.sortKey, right.sortKey);
                });
            }

            m_rows.append({i, -1, QStringLiteral("%1 (%2)").arg(group.title).arg(visible.size()), {}, true});
            for (const auto& item : std::as_const(visible))
            {
                const SensorReading& sensor = group.sensors.at(item.index);
                const auto& name = QStringView(sensor.name).trimmed().isEmpty() ? sensor.sensorId : sensor.name;
                m_rows.append({i, item.index, name, sensorValueText(sensor), available(sensor)});
            }
        }
    }

    QVector<SensorGroup> m_groups;
    QVector<Row> m_rows;
};

class SensorRowDelegate final : public QStyledItemDelegate
{
public:
    explicit SensorRowDelegate(const CpuSensorModel& model, const QFont& font, QObject* parent = nullptr)
        : QStyledItemDelegate(parent)
        , m_model(model)
        , m_rowFont(font)
        , m_groupFont(font)
        , m_nameColor(QColor(theme::kTextPrimary))
        , m_valueColor(QColor(theme::kTextSecondary))
        , m_offlineColor(QColor(theme::kOffline))
        , m_groupColor(QColor(theme::kAccentCyan))
    {
        m_groupFont.setWeight(QFont::DemiBold);
    }

    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        Q_UNUSED(option)
        Q_UNUSED(index)
        return QSize(0, kRowHeight);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        if (painter == nullptr || !index.isValid() || index.model() != &m_model || index.row() >= m_model.rowCount())
            return;

        if (option.rect.width() <= 0 || option.rect.height() <= 0)
            return;

        const qreal devicePixelRatio = option.widget != nullptr ? option.widget->devicePixelRatioF() : 1.0;
        // 重排后按传感器标识复用行图，仍核对名称和行类型，避免同名或同标识的行串图。
        const auto& row = m_model.rowAt(index.row());
        const auto& key = m_model.cacheKey(row);
        auto* cachedRow = m_rows.object(key);
        if (cachedRow == nullptr || cachedRow->logicalWidth != option.rect.width() || cachedRow->devicePixelRatio != devicePixelRatio
            || cachedRow->isGroup != (row.sensorIndex < 0) || cachedRow->name != row.name)
        {
            cachedRow = new CachedRow(createRowPixmap(row, option.rect.width(), devicePixelRatio));
            m_rows.insert(key, cachedRow);
        }
        else if (!cachedRow->isGroup)
        {
            refreshCachedValue(*cachedRow, row);
        }

        painter->save();
        painter->setClipRect(option.rect);
        painter->drawPixmap(option.rect.topLeft(), cachedRow->pixmap);
        painter->restore();
    }

    void setRowCount(int count)
    {
        if (count == 0)
            m_rows.clear();
        m_rows.setMaxCost(std::clamp(count, 1, kCachedRows));
    }

    void clearCache()
    {
        m_rows.clear();
    }

private:
    struct CachedRow
    {
        QPixmap pixmap;
        int logicalWidth{0};
        qreal devicePixelRatio{1.0};
        bool isGroup{false};
        QString name;
        QString valueText;
        bool available{false};
    };

    static QRectF valueRect(int logicalWidth)
    {
        return QRectF(logicalWidth - kHorizontalPadding - kValueColumnWidth + 1, 0, kValueColumnWidth, kRowHeight);
    }

    void drawValue(QPainter& painter, int width, const QString& text, bool available) const
    {
        painter.setFont(m_rowFont);
        painter.setPen(available ? m_valueColor : m_offlineColor);
        painter.drawText(valueRect(width), Qt::AlignRight | Qt::AlignVCenter, text);
    }

    void refreshCachedValue(CachedRow& row, const CpuSensorModel::Row& current) const
    {
        const auto& text = current.valueText;
        const bool available = current.available;
        if (row.valueText == text && row.available == available)
            return;

        // 只清空数值列，额外覆盖分数缩放下文字边缘的像素，保留名称区域。
        QPainter painter(&row.pixmap);
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        painter.fillRect(valueRect(row.logicalWidth).adjusted(-1, 0, 1, 0), Qt::transparent);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        drawValue(painter, row.logicalWidth, text, available);
        row.valueText = text;
        row.available = available;
    }

    [[nodiscard]] CachedRow createRowPixmap(const CpuSensorModel::Row& row, int logicalWidth, qreal devicePixelRatio) const
    {
        const qreal validDevicePixelRatio = devicePixelRatio > 0.0 ? devicePixelRatio : 1.0;
        const int pixmapWidth = std::max(1, static_cast<int>(std::ceil(static_cast<qreal>(logicalWidth) * validDevicePixelRatio)));
        const int pixmapHeight = std::max(1, static_cast<int>(std::ceil(static_cast<qreal>(kRowHeight) * validDevicePixelRatio)));

        QPixmap pixmap(pixmapWidth, pixmapHeight);
        pixmap.setDevicePixelRatio(validDevicePixelRatio);
        pixmap.fill(Qt::transparent);

        const bool isGroup = row.sensorIndex < 0;
        const QFont& rowFont = isGroup ? m_groupFont : m_rowFont;
        const QColor& nameColor = isGroup ? m_groupColor : m_nameColor;

        const QRectF rowRect(0.0, 0.0, static_cast<qreal>(logicalWidth), static_cast<qreal>(kRowHeight));
        const QRectF contentRect = rowRect.adjusted(kHorizontalPadding, 0, -kHorizontalPadding, 0);
        QRectF nameRect = contentRect;
        if (!isGroup)
            nameRect.adjust(kSensorIndent, 0, -kValueColumnWidth, 0);

        QPainter painter(&pixmap);
        painter.setFont(rowFont);
        painter.setPen(nameColor);
        const QString displayName = QFontMetrics(rowFont).elidedText(row.name.simplified(), Qt::ElideMiddle, static_cast<int>(nameRect.width()) - 4);
        painter.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter, displayName);

        if (!isGroup)
            drawValue(painter, logicalWidth, row.valueText, row.available);
        painter.end();
        return CachedRow{std::move(pixmap), logicalWidth, validDevicePixelRatio, isGroup, row.name, row.valueText, row.available};
    }

    const CpuSensorModel& m_model;
    QFont m_rowFont;
    QFont m_groupFont;
    QColor m_nameColor;
    QColor m_valueColor;
    QColor m_offlineColor;
    QColor m_groupColor;
    mutable QCache<QString, CachedRow> m_rows{kCachedRows};
};

CpuSensorTree::CpuSensorTree(QWidget* parent)
    : QListView(parent)
{
    setObjectName(QStringLiteral("sensorTree"));

    QFont rowFont = font();
    rowFont.setPixelSize(12);
    setFont(rowFont);

    QPalette viewPalette = palette();
    viewPalette.setColor(QPalette::Base, Qt::transparent);
    viewPalette.setColor(QPalette::Window, Qt::transparent);
    setPalette(viewPalette);
    viewport()->setPalette(viewPalette);
    viewport()->setAttribute(Qt::WA_TranslucentBackground, true);
    viewport()->setAutoFillBackground(false);

    m_model = new CpuSensorModel(this);
    setModel(m_model);
    m_delegate = new SensorRowDelegate(*m_model, font(), this);
    setItemDelegate(m_delegate);

    connect(m_model, &QAbstractItemModel::modelReset, this, [this]()
    {
        m_delegate->setRowCount(m_model->rowCount());
    });

    setViewMode(QListView::ListMode);
    setFlow(QListView::TopToBottom);
    setWrapping(false);
    setMovement(QListView::Static);
    setResizeMode(QListView::Adjust);
    setLayoutMode(QListView::SinglePass);
    setSpacing(0);
    setUniformItemSizes(true);
    setWordWrap(false);
    setTextElideMode(Qt::ElideNone);
    setAlternatingRowColors(false);
    setFocusPolicy(Qt::NoFocus);
    setSelectionMode(QAbstractItemView::NoSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setDragEnabled(false);
    setAcceptDrops(false);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollMode(QAbstractItemView::ScrollPerItem);

    viewport()->setAttribute(Qt::WA_AcceptTouchEvents);
    viewport()->installEventFilter(this);
    auto* bar = verticalScrollBar();
    bar->installEventFilter(this);
    connect(bar, &QScrollBar::sliderPressed, this, &CpuSensorTree::updateScrolling);
    connect(bar, &QScrollBar::sliderReleased, this, &CpuSensorTree::updateScrolling);
}

void CpuSensorTree::beginDrag(qreal y)
{
    m_pressed = true;
    m_lastY = y;
    m_pendingDragPixels = 0.0;
}

void CpuSensorTree::moveDrag(qreal y)
{
    m_pendingDragPixels += y - m_lastY;
    m_lastY = y;
    // 分数缩放下整行位移可能略小于整数，只有浮点误差范围内才吸附到整行。
    const qreal distance = m_pendingDragPixels / kRowHeight;
    const qreal nearest = std::round(distance);
    const int rows = static_cast<int>(qFuzzyCompare(distance, nearest) ? nearest : distance);
    if (rows == 0)
        return;

    m_pendingDragPixels -= rows * kRowHeight;
    QScrollBar* bar = verticalScrollBar();
    const int position = std::clamp(bar->value() - rows, bar->minimum(), bar->maximum());
    if (position == bar->value())
        return;

    if (!m_dragMoved)
    {
        m_dragMoved = true;
        updateScrolling();
    }
    bar->setValue(position);
}

void CpuSensorTree::finishDrag()
{
    m_pressed = false;
    m_touchPointId = -1;
    m_dragMoved = false;
    updateScrolling();
}

void CpuSensorTree::updateScrolling()
{
    const bool scrolling = m_dragMoved || verticalScrollBar()->isSliderDown();
    if (scrolling == m_scrolling)
        return;

    m_scrolling = scrolling;
    emit scrollingChanged(scrolling);
}

void CpuSensorTree::cancelScrolling()
{
    verticalScrollBar()->setSliderDown(false);
    finishDrag();
}

bool CpuSensorTree::eventFilter(QObject* watched, QEvent* event)
{
    if ((event->type() == QEvent::WindowDeactivate && (watched == viewport() || watched == verticalScrollBar()))
        || (event->type() == QEvent::UngrabMouse && watched == verticalScrollBar()))
        cancelScrolling();

    if (watched != viewport())
        return QListView::eventFilter(watched, event);

    switch (event->type())
    {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    {
        const auto* touch = static_cast<QTouchEvent*>(event);
        if (touch->points().size() != 1)
        {
            finishDrag();
        }
        else
        {
            const auto& point = touch->points().constFirst();
            if (event->type() == QEvent::TouchBegin)
            {
                m_touchPointId = point.id();
                beginDrag(viewport()->mapFromGlobal(point.globalPosition()).y());
            }
            else if (m_pressed && point.id() == m_touchPointId)
            {
                moveDrag(viewport()->mapFromGlobal(point.globalPosition()).y());
            }
            if (event->type() == QEvent::TouchEnd)
                finishDrag();
        }
        event->accept();
        return true;
    }
    case QEvent::TouchCancel:
        finishDrag();
        event->accept();
        return true;
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
    {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if (m_touchPointId != -1)
            return true;
        if (event->type() == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton)
            beginDrag(mouse->position().y());
        else if (m_pressed && event->type() == QEvent::MouseMove)
            moveDrag(mouse->position().y());
        else if (m_pressed && mouse->button() == Qt::LeftButton)
            finishDrag();
        else
            break;

        return true;
    }
    case QEvent::UngrabMouse:
        if (m_touchPointId == -1)
            finishDrag();
        break;
    default:
        break;
    }

    return QListView::eventFilter(watched, event);
}

void CpuSensorTree::dataChanged(const QModelIndex& topLeft, const QModelIndex& bottomRight, const QList<int>& roles)
{
    // 数值在实际绘制时比对，屏外更新不会影响行缓存的淘汰顺序。保留 Qt 的无障碍通知。
    if (roles.contains(CpuSensorModel::ValueRole))
    {
        QAbstractItemView::dataChanged(topLeft, bottomRight, roles);
        return;
    }

    if (m_delegate != nullptr && topLeft.isValid() && bottomRight.isValid())
        m_delegate->clearCache();
    QListView::dataChanged(topLeft, bottomRight, roles);
}

void CpuSensorTree::paintEvent(QPaintEvent* event)
{
    QListView::paintEvent(event);
    if (m_model->rowCount() == 0)
    {
        QPainter painter(viewport());
        painter.setPen(QColor(theme::kTextSecondary));
        painter.drawText(viewport()->rect(), Qt::AlignCenter, QStringLiteral("暂无传感器读数"));
    }
}

void CpuSensorTree::changeEvent(QEvent* event)
{
    QListView::changeEvent(event);

    if (event == nullptr || m_delegate == nullptr)
        return;
    if (event->type() == QEvent::FontChange || event->type() == QEvent::ApplicationFontChange || event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        m_delegate->clearCache();
}

void CpuSensorTree::hideEvent(QHideEvent* event)
{
    cancelScrolling();
    QListView::hideEvent(event);
}

void CpuSensorTree::setGroups(const QVector<SensorGroup>& groups)
{
    const auto position = m_model->setGroups(groups, verticalScrollBar()->value());
    if (!position)
        return;

    // 等滚动范围完整后立即恢复，避免延迟回调覆盖用户下一次拖动。
    if (*position != 0)
        doItemsLayout();
    verticalScrollBar()->setValue(*position);
}

} // namespace monitor

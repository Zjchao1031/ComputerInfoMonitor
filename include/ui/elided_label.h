#pragma once

#include <QEvent>
#include <QLabel>

namespace monitor
{

// 型号过长时省略末尾，避免把相邻的数值或连接状态挤出屏幕。
class ElidedLabel final : public QLabel
{
public:
    explicit ElidedLabel(QWidget* parent)
        : QLabel(parent)
    {
        setTextFormat(Qt::PlainText);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    }

    void setFullText(const QString& text)
    {
        if (m_fullText == text)
            return;

        m_fullText = text;
        setAccessibleName(text);
        fitText();
    }

protected:
    void resizeEvent(QResizeEvent* event) override
    {
        QLabel::resizeEvent(event);
        fitText();
    }

    void changeEvent(QEvent* event) override
    {
        QLabel::changeEvent(event);
        if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
            fitText();
    }

private:
    void fitText()
    {
        const QString fitted = fontMetrics().elidedText(m_fullText.simplified(), Qt::ElideRight, contentsRect().width());
        setText(fitted);
        setToolTip(fitted == m_fullText ? QString{} : m_fullText.toHtmlEscaped());
    }

    QString m_fullText;
};

} // namespace monitor

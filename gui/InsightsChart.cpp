/*******************************************************************************
 * gui/InsightsChart.cpp                                                       *
 *                                                                             *
 * Copyright (C) 2026 RetroShare Team <retroshare.project@gmail.com>           *
 *                                                                             *
 * This program is free software: you can redistribute it and/or modify        *
 * it under the terms of the GNU Affero General Public License as              *
 * published by the Free Software Foundation, either version 3 of the          *
 * License, or (at your option) any later version.                             *
 *                                                                             *
 * This program is distributed in the hope that it will be useful,             *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of              *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the                *
 * GNU Affero General Public License for more details.                         *
 *                                                                             *
 * You should have received a copy of the GNU Affero General Public License    *
 * along with this program. If not, see <https://www.gnu.org/licenses/>.       *
 *                                                                             *
 *******************************************************************************/


#include "InsightsChart.h"

#include <QDateTime>
#include <QFontMetrics>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace {
// Shades between text and background are readable in light and dark styles.
QColor mixColors(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

// 950, 1k, 2.5k, 3M
QString shortNumber(qint64 value)
{
    const qint64 a = qAbs(value);
    if (a >= 1000000) return QLocale().toString(value / 1e6, 'g', 3) + "M";
    if (a >= 1000) return QLocale().toString(value / 1e3, 'g', 3) + "k";
    return QLocale().toString(value);
}

// Smallest of 1, 2, 5, 10, 20, 50, ... that is at least 'value'.
qint64 niceStep(double value)
{
    qint64 power = 1;
    while (power * 10 <= value) power *= 10;
    for (const int factor : {1, 2, 5})
        if (power * factor >= value) return power * factor;
    return power * 10;
}

qint64 maximumOf(const QVector<qint64> &values)
{
    return values.isEmpty() ? 0 : *std::max_element(values.constBegin(), values.constEnd());
}

QDate utcDate(qint64 secs)
{
    return QDateTime::fromSecsSinceEpoch(secs, Qt::UTC).date();
}
}

InsightsChart::InsightsChart(QWidget *parent)
    : QWidget(parent)
    , mUpColor(48, 161, 78)
    , mDownColor(218, 54, 51)
{
    setMouseTracking(true);
}

qint64 InsightsChart::weekStart(qint64 secs)
{
    // 1970-01-04 was a Sunday. Round down, also before 1970.
    const qint64 offset = 3 * 24 * 3600;
    qint64 rest = (secs - offset) % SECS_PER_WEEK;
    if (rest < 0) rest += SECS_PER_WEEK;
    return secs - rest;
}

void InsightsChart::setData(qint64 firstWeekStart, const QVector<qint64> &up, const QVector<qint64> &down)
{
    mFirstWeek = firstWeekStart;
    mUp = up;
    mDown = down;
    mHovered = -1;
    update();
}

void InsightsChart::setColors(const QColor &up, const QColor &down)
{
    mUpColor = up;
    if (down.isValid()) mDownColor = down;
    update();
}

void InsightsChart::setSeriesNames(const QString &up, const QString &down)
{
    mUpName = up;
    mDownName = down;
}

void InsightsChart::setSharedMaximum(qint64 maximum)
{
    mSharedMaximum = maximum;
    update();
}

InsightsChart::Scale InsightsChart::scale(int plotHeight) const
{
    const qint64 up = qMax<qint64>(1, qMax(mSharedMaximum, maximumOf(mUp)));
    const qint64 down = maximumOf(mDown);
    // One grid line per ~2.5 text lines
    const double lines = qBound(2.0, plotHeight / (fontMetrics().height() * 2.5), 8.0);
    const qint64 step = niceStep((up + down) / lines);
    return {step, (up + step - 1) / step * step, -((down + step - 1) / step * step)};
}

InsightsChart::Scale InsightsChart::currentScale() const
{
    return scale(height() - fontMetrics().height() * 2);
}

QRectF InsightsChart::plotRect(const Scale &s) const
{
    const QFontMetrics fm = fontMetrics();
    const int left = qMax(fm.horizontalAdvance(shortNumber(s.top)),
                          fm.horizontalAdvance(shortNumber(s.bottom))) + fm.height() / 2 + 2;
    return QRectF(rect()).adjusted(left, fm.height() / 2.0 + 1, -4, -fm.height() * 1.5);
}

void InsightsChart::drawTimeAxis(QPainter &p, const QRectF &plot, const QColor &grid, const QColor &text) const
{
    const int weeks = mUp.size();
    const QFontMetrics fm = fontMetrics();
    const qint64 end = mFirstWeek + weeks * SECS_PER_WEEK;
    const auto xOf = [&](qint64 secs) {
        return plot.left() + plot.width() * double(secs - mFirstWeek) / double(end - mFirstWeek);
    };

    qreal lastRight = -1e9;
    const auto label = [&](qreal x, const QString &str) {
        const qreal w = fm.horizontalAdvance(str);
        const qreal left = qBound(plot.left(), x - w / 2, qMax(plot.left(), plot.right() - w));
        if (left < lastRight + fm.height()) return; // no room
        lastRight = left + w;
        p.setPen(QPen(grid, 1, Qt::DashLine));
        p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
        p.setPen(text);
        p.drawText(QRectF(left, plot.bottom() + fm.height() * 0.3, w + 2, fm.height()), Qt::AlignLeft, str);
    };

    if (weeks <= 16) { // each week
        for (int i = 0; i < weeks; ++i)
            label(plot.left() + plot.width() * (i + 0.5) / weeks,
                  QLocale().toString(utcDate(mFirstWeek + i * SECS_PER_WEEK), "MMM d"));
        return;
    }
    // Start of months, or of years for a long history
    const int months = weeks > 3 * 53 ? 12 : 1;
    const QDate first = utcDate(mFirstWeek);
    QDate date(first.year(), months == 12 ? 1 : first.month(), 1);
    for (;; date = date.addMonths(months)) {
        const qint64 secs = QDateTime(date, QTime(0, 0), Qt::UTC).toSecsSinceEpoch();
        if (secs >= end) break;
        if (secs < mFirstWeek) continue;
        QString format = "MMM";
        if (months == 12) format = "yyyy";
        else if (weeks > 53 || date.month() == 1) format = "MMM yyyy";
        label(xOf(secs), QLocale().toString(date, format));
    }
}

void InsightsChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QColor textColor = palette().color(QPalette::WindowText);
    const QColor background = palette().color(QPalette::Window);
    const QColor muted = mixColors(textColor, background, 0.35);
    const QColor grid = mixColors(textColor, background, 0.82);

    if (mUp.isEmpty()) return;

    const QFontMetrics fm = fontMetrics();
    const Scale s = currentScale();
    const QRectF plot = plotRect(s);
    if (plot.width() < 10 || plot.height() < 10) return;
    const auto yOf = [&](qint64 value) {
        return plot.top() + plot.height() * double(s.top - value) / double(s.top - s.bottom);
    };

    // Values and horizontal grid
    for (qint64 value = s.bottom; value <= s.top; value += s.step) {
        const qreal y = std::round(yOf(value)) + 0.5;
        p.setPen(value == 0 ? QPen(muted, 1) : QPen(grid, 1, Qt::DashLine));
        p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        p.setPen(muted);
        p.drawText(QRectF(0, y - fm.height() / 2.0, plot.left() - fm.height() / 2.0, fm.height()),
                   Qt::AlignRight | Qt::AlignVCenter, shortNumber(value));
    }
    drawTimeAxis(p, plot, grid, muted);

    // Bars
    const qreal slot = plot.width() / mUp.size();
    const qreal gap = slot >= 4 ? qMin<qreal>(3, slot * 0.15) : 0;
    const qreal zero = std::round(yOf(0)) + 0.5;
    p.setPen(Qt::NoPen);
    for (int i = 0; i < mUp.size(); ++i) {
        const qreal x = plot.left() + i * slot + gap / 2;
        const qreal w = qMax<qreal>(1, slot - gap);
        const auto bar = [&](qint64 value, const QColor &color, bool up) {
            if (value <= 0) return;
            // Small values next to a large one stay visible.
            const qreal h = qMax<qreal>(1, qAbs(yOf(value) - yOf(0)));
            p.setBrush(i == mHovered ? mixColors(color, textColor, 0.3) : color);
            p.drawRect(up ? QRectF(x, zero - h, w, h) : QRectF(x, zero, w, h));
        };
        bar(mUp.at(i), mUpColor, true);
        if (i < mDown.size()) bar(mDown.at(i), mDownColor, false);
    }
}

void InsightsChart::mouseMoveEvent(QMouseEvent *event)
{
    int index = -1;
    if (!mUp.isEmpty()) {
        const QRectF plot = plotRect(currentScale());
        if (plot.width() > 0 && plot.contains(event->localPos()))
            index = qBound(0, int((event->localPos().x() - plot.left()) * mUp.size() / plot.width()), mUp.size() - 1);
    }
    if (index == mHovered) return;
    mHovered = index;
    update();
    if (index < 0) {
        QToolTip::hideText();
        return;
    }
    const QDate week = utcDate(mFirstWeek + index * SECS_PER_WEEK);
    QString text = tr("Week of %1").arg(QLocale().toString(week, "MMM d, yyyy"));
    text += QString("\n%1: %2").arg(mUpName, QLocale().toString(mUp.at(index)));
    if (index < mDown.size())
        text += QString("\n%1: %2").arg(mDownName, QLocale().toString(mDown.at(index)));
    QToolTip::showText(event->globalPos(), text, this);
}

void InsightsChart::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    mHovered = -1;
    update();
}

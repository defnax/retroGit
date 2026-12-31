/*******************************************************************************
 * gui/InsightsChart.h                                                         *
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


#ifndef INSIGHTSCHART_H
#define INSIGHTSCHART_H

#include <QColor>
#include <QRectF>
#include <QString>
#include <QVector>
#include <QWidget>

/** Bar chart with one bar per week, drawn with QPainter. Optional second series
 *  below the zero line (deletions). Colors of text and grid follow the palette. */
class InsightsChart : public QWidget
{
    Q_OBJECT

public:
    explicit InsightsChart(QWidget *parent = nullptr);

    /** One value per week, the first week starting at firstWeekStart (seconds since
     *  epoch, UTC). 'down' is drawn below zero and may be empty. */
    void setData(qint64 firstWeekStart, const QVector<qint64> &up, const QVector<qint64> &down = QVector<qint64>());
    void setColors(const QColor &up, const QColor &down = QColor());
    /** Names of the values in the tooltip, e.g. "Commits". */
    void setSeriesNames(const QString &up, const QString &down = QString());
    /** Same scale for several charts (0: fit the values). */
    void setSharedMaximum(qint64 maximum);

    /** Start (Sunday 0:00 UTC) of the week containing a time, like GitHub. */
    static qint64 weekStart(qint64 secsSinceEpoch);
    static const qint64 SECS_PER_WEEK = 7 * 24 * 3600;

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    struct Scale { qint64 step; qint64 top; qint64 bottom; }; // bottom <= 0
    Scale scale(int plotHeight) const;
    QRectF plotRect(const Scale &s) const;
    Scale currentScale() const;
    void drawTimeAxis(QPainter &p, const QRectF &plot, const QColor &grid, const QColor &text) const;

    qint64 mFirstWeek = 0;
    QVector<qint64> mUp;
    QVector<qint64> mDown;
    QColor mUpColor;
    QColor mDownColor;
    QString mUpName;
    QString mDownName;
    qint64 mSharedMaximum = 0;
    int mHovered = -1;
};

#endif // INSIGHTSCHART_H

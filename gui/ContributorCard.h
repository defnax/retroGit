/*******************************************************************************
 * gui/ContributorCard.h                                                       *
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


#ifndef CONTRIBUTORCARD_H
#define CONTRIBUTORCARD_H

#include <QFrame>
#include <QVector>

namespace Ui {
class ContributorCard;
}

class QColor;

/** One author on the Contributors page of the Insights tab. */
class ContributorCard : public QFrame
{
    Q_OBJECT

public:
    explicit ContributorCard(QWidget *parent = nullptr);
    ~ContributorCard();

    void setAuthor(const QString &name, const QString &email, int rank);
    /** Totals of the period. Lines are left out while they are still being counted. */
    void setTotals(qint64 commits, qint64 additions, qint64 deletions, bool linesReady);
    void setChart(qint64 firstWeek, const QVector<qint64> &values, qint64 maximum,
                  const QColor &color, const QString &seriesName);

private:
    Ui::ContributorCard *ui;
};

#endif // CONTRIBUTORCARD_H

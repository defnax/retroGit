/*******************************************************************************
 * gui/ContributorCard.cpp                                                     *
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


#include "ContributorCard.h"
#include "ui_ContributorCard.h"
#include "PulseCharts.h"

#include <QLocale>

ContributorCard::ContributorCard(QWidget *parent)
    : QFrame(parent)
    , ui(new Ui::ContributorCard)
{
    ui->setupUi(this);
    // Names come from remote commits: never interpret them as rich text.
    ui->mNameLabel->setTextFormat(Qt::PlainText);
}

ContributorCard::~ContributorCard()
{
    delete ui;
}

void ContributorCard::setAuthor(const QString &name, const QString &email, int rank)
{
    const QString shown = name.isEmpty() ? tr("Unknown") : name;
    ui->mNameLabel->setText(fontMetrics().elidedText(shown, Qt::ElideRight, 200));
    ui->mNameLabel->setToolTip(QString("%1<br/>%2").arg(shown.toHtmlEscaped(), email.toHtmlEscaped()));
    ui->mRankLabel->setText(QString("#%1").arg(rank));
    ui->mAvatarLabel->setPixmap(authorPixmap(shown, ui->mAvatarLabel->width(), devicePixelRatioF()));
}

void ContributorCard::setTotals(qint64 commits, qint64 additions, qint64 deletions, bool linesReady)
{
    const QLocale locale;
    ui->mCommitsLabel->setText(commits == 1 ? tr("1 commit") : tr("%1 commits").arg(locale.toString(commits)));
    ui->mAdditionsLabel->setText(linesReady ? locale.toString(additions) + " ++" : QString());
    ui->mDeletionsLabel->setText(linesReady ? locale.toString(deletions) + " --" : QString());
}

void ContributorCard::setChart(qint64 firstWeek, const QVector<qint64> &values, qint64 maximum,
                               const QColor &color, const QString &seriesName)
{
    ui->mChart->setColors(color);
    ui->mChart->setSeriesNames(seriesName);
    ui->mChart->setSharedMaximum(maximum);
    ui->mChart->setData(firstWeek, values);
}

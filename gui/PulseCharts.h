/*******************************************************************************
 * gui/PulseCharts.h                                                           *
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


#ifndef PULSECHARTS_H
#define PULSECHARTS_H

#include <QColor>
#include <QPair>
#include <QPixmap>
#include <QVector>
#include <QWidget>
#include <vector>
#include "services/GitManager.h"

/** Initial in a colored circle. Commit authors are not RetroShare identities, so
 *  there is no real avatar for them. */
QPixmap authorPixmap(const QString &name, int size, qreal ratio);

/** Thin bar divided in proportion to its values, like the overview of GitHub's Pulse page. */
class PulseBar : public QWidget
{
    Q_OBJECT
public:
    explicit PulseBar(QWidget *parent = nullptr) : QWidget(parent) {}
    void setParts(const QVector<QPair<int, QColor>> &parts);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVector<QPair<int, QColor>> mParts;
};

/** One bar per author with the author's initial below. */
class CommittersChart : public QWidget
{
    Q_OBJECT
public:
    explicit CommittersChart(QWidget *parent = nullptr);
    void setAuthors(const std::vector<GitActivity::Author> &authors);

protected:
    void paintEvent(QPaintEvent *event) override;
    bool event(QEvent *event) override; // tooltips

private:
    int leftMargin() const;
    int visibleAuthors() const;

    std::vector<GitActivity::Author> mAuthors;
};

#endif // PULSECHARTS_H

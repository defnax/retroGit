/*******************************************************************************
 * gui/CommitGraph.cpp                                                         *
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
 ********************************************************************************/

#include "CommitGraph.h"
#include "services/GitManager.h"
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <algorithm>
#include <string>

namespace {
const QColor &laneColor(int index)
{
    static const QColor colors[] = {
        QColor("#15a0bf"), QColor("#0669f7"), QColor("#8e00c2"), QColor("#c517b6"), QColor("#d90171"),
        QColor("#cd0101"), QColor("#f25d2e"), QColor("#f2ca33"), QColor("#7bd938"), QColor("#2ece9d")};
    const int count = int(sizeof(colors) / sizeof(colors[0]));
    return colors[((index % count) + count) % count];
}
}

QVector<CommitGraphRow> CommitGraph::layout(const std::vector<GitCommitInfo> &commits, int &laneCount)
{
    QVector<CommitGraphRow> rows;
    rows.reserve(int(commits.size()));
    std::vector<std::string> lanes;   // the commit each lane leads to ("" = free)
    std::vector<int> colors;
    int nextColor = 0;
    laneCount = 0;

    auto freeLane = [&]() {
        for (size_t i = 0; i < lanes.size(); ++i)
            if (lanes[i].empty()) return int(i);
        lanes.emplace_back();
        colors.push_back(0);
        return int(lanes.size()) - 1;
    };

    for (const GitCommitInfo &commit : commits) {
        CommitGraphRow row;
        std::vector<int> children; // lanes ending in this commit
        for (size_t i = 0; i < lanes.size(); ++i)
            if (lanes[i] == commit.full_hash) children.push_back(int(i));

        int lane;
        if (children.empty()) {    // a branch tip: starts a lane of its own
            lane = freeLane();
            colors[lane] = nextColor++;
        } else {
            lane = children.front(); // leftmost: other children merge into it
        }
        row.lane = lane;
        row.color = colors[lane];

        for (size_t i = 0; i < lanes.size(); ++i)
            if (!lanes[i].empty() && lanes[i] != commit.full_hash)
                row.passing.push_back({int(i), int(i), colors[i]});
        for (int child : children) {
            row.incoming.push_back({child, lane, colors[child]});
            lanes[child].clear();
        }

        for (size_t p = 0; p < commit.parents.size(); ++p) {
            const std::string &parent = commit.parents[p];
            int target = -1;
            for (size_t i = 0; i < lanes.size(); ++i)
                if (lanes[i] == parent) { target = int(i); break; } // another branch waits for it
            if (target < 0) {
                if (p == 0 && lanes[lane].empty()) {
                    target = lane;               // the branch goes straight on
                    colors[target] = row.color;
                } else {
                    target = freeLane();         // a merged branch gets its own lane
                    colors[target] = nextColor++;
                }
                lanes[target] = parent;
            }
            row.outgoing.push_back({lane, target, colors[target]});
        }

        laneCount = std::max(laneCount, int(lanes.size()));
        while (!lanes.empty() && lanes.back().empty()) { // no empty lanes on the right
            lanes.pop_back();
            colors.pop_back();
        }
        rows.push_back(row);
    }
    return rows;
}

CommitGraphDelegate::CommitGraphDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void CommitGraphDelegate::setRows(const QVector<CommitGraphRow> &rows, int firstRow, int laneCount, int wipRow)
{
    mRows = rows;
    mFirstRow = firstRow;
    mLaneCount = laneCount;
    mWipRow = rows.isEmpty() ? -1 : wipRow;
}

int CommitGraphDelegate::preferredWidth() const
{
    return 8 + std::max(1, std::min(mLaneCount, int(MaxInitialLanes))) * LaneWidth;
}

void CommitGraphDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    // Background and selection like the other cells, without text.
    QStyleOptionViewItem opt(option);
    initStyleOption(&opt, index);
    opt.text.clear();
    opt.icon = QIcon();
    QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    const int row = index.row();
    const bool commitRow = row >= mFirstRow && row - mFirstRow < mRows.size();
    const bool wipLine = mWipRow >= 0 && row >= mWipRow && row < mFirstRow; // above the first commit
    if (!commitRow && !wipLine) return;

    const QRect r = option.rect;
    const qreal top = r.top();
    const qreal bottom = r.bottom() + 1;
    const qreal mid = r.top() + r.height() / 2.0;
    auto x = [&](int lane) { return r.left() + 4 + LaneWidth / 2.0 + lane * LaneWidth; };

    painter->save();
    painter->setClipRect(r);
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(Qt::NoBrush);
    auto pen = [](const QColor &color, Qt::PenStyle penStyle = Qt::SolidLine) {
        QPen p(color, 2.0, penStyle, Qt::RoundCap, Qt::RoundJoin);
        return p;
    };

    // Uncommitted changes: a hollow node, joined by a dashed line to the first commit.
    const int wipLane = mRows.isEmpty() ? 0 : mRows.front().lane;
    const QColor wipColor = mRows.isEmpty() ? laneColor(0) : laneColor(mRows.front().color);
    if (wipLine) {
        painter->setPen(pen(wipColor, Qt::DashLine));
        painter->drawLine(QPointF(x(wipLane), row == mWipRow ? mid : top), QPointF(x(wipLane), bottom));
        if (row == mWipRow) {
            painter->setPen(pen(wipColor, Qt::DashLine));
            painter->setBrush(opt.palette.base());
            painter->drawEllipse(QPointF(x(wipLane), mid), 5.0, 5.0);
        }
        painter->restore();
        return;
    }

    const CommitGraphRow &g = mRows[row - mFirstRow];
    for (const auto &line : g.passing) {
        painter->setPen(pen(laneColor(line.color)));
        painter->drawLine(QPointF(x(line.from), top), QPointF(x(line.from), bottom));
    }
    if (mWipRow >= 0 && row == mFirstRow) {
        painter->setPen(pen(wipColor, Qt::DashLine));
        painter->drawLine(QPointF(x(g.lane), top), QPointF(x(g.lane), mid));
    }
    // Branch-off and merge lines bend in a curve towards their lane.
    for (const auto &line : g.incoming) {
        QPainterPath path(QPointF(x(line.from), top));
        if (line.from == line.to) path.lineTo(x(line.to), mid);
        else path.cubicTo(x(line.from), mid, x(line.from), mid, x(line.to), mid);
        painter->setPen(pen(laneColor(line.color)));
        painter->drawPath(path);
    }
    for (const auto &line : g.outgoing) {
        QPainterPath path(QPointF(x(line.from), mid));
        if (line.from == line.to) path.lineTo(x(line.to), bottom);
        else path.cubicTo(x(line.to), mid, x(line.to), mid, x(line.to), bottom);
        painter->setPen(pen(laneColor(line.color)));
        painter->drawPath(path);
    }

    // The commit itself; merges are drawn smaller.
    const bool merge = g.outgoing.size() > 1;
    const qreal radius = merge ? 4.0 : 5.5;
    painter->setPen(QPen(opt.palette.base().color(), 1.5));
    painter->setBrush(laneColor(g.color));
    painter->drawEllipse(QPointF(x(g.lane), mid), radius, radius);
    painter->restore();
}

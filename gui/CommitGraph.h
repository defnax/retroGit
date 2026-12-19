/*******************************************************************************
 * gui/CommitGraph.h                                                           *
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

#ifndef RETROGIT_COMMIT_GRAPH_H
#define RETROGIT_COMMIT_GRAPH_H

#include <QStyledItemDelegate>
#include <QVector>
#include <vector>

struct GitCommitInfo;

/** What one table row of the commit graph draws (GitKraken-like lanes). */
struct CommitGraphRow
{
    struct Line {
        int from = 0;   // lane at the top edge, or of the node
        int to = 0;     // lane of the node, or at the bottom edge
        int color = 0;
    };
    int lane = 0;              // lane of the commit's node
    int color = 0;
    QVector<Line> passing;     // other branches going straight through the row
    QVector<Line> incoming;    // children above, ending in this commit
    QVector<Line> outgoing;    // to the parents below
};

namespace CommitGraph {
/** Lanes for commits listed newest first, every commit before its parents
 *  ("straight branches": a branch keeps its lane, free lanes are reused).
 *  laneCount receives the number of lanes used. */
QVector<CommitGraphRow> layout(const std::vector<GitCommitInfo> &commits, int &laneCount);
}

/** Paints the graph column of the commit table. */
class CommitGraphDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    static const int LaneWidth = 16;
    static const int MaxInitialLanes = 8;

    explicit CommitGraphDelegate(QObject *parent = nullptr);

    /** rows[i] is drawn in table row firstRow + i. wipRow (or -1) is the row of
     *  uncommitted changes, drawn as a hollow node joined to the first commit. */
    void setRows(const QVector<CommitGraphRow> &rows, int firstRow, int laneCount, int wipRow);
    /** Width showing all lanes, at most MaxInitialLanes (drag the column for more). */
    int preferredWidth() const;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
    QVector<CommitGraphRow> mRows;
    int mFirstRow = 0;
    int mLaneCount = 0;
    int mWipRow = -1;
};

#endif

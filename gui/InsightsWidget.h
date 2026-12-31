/*******************************************************************************
 * gui/InsightsWidget.h                                                        *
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


#ifndef INSIGHTSWIDGET_H
#define INSIGHTSWIDGET_H

#include <QString>
#include <QVector>
#include <QWidget>
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include "services/GitManager.h"

namespace Ui {
class InsightsWidget;
}

class MainWidget;
class ContributorCard;

/** GitHub-like statistics of a branch: pulse, contributors, commits and code frequency. */
class InsightsWidget : public QWidget
{
    Q_OBJECT

public:
    InsightsWidget(MainWidget *mainWidget, const QString &groupId, const QString &branchOrTag, QWidget *parent = nullptr);
    ~InsightsWidget();

    QString groupId() const { return mGroupId; }
    /** Show another branch/tag (used when the tab is opened again). */
    void setBranchOrTag(const QString &branchOrTag);

public slots:
    void reload();

protected:
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void onBranchChanged(int index);
    void updateContributors();

private:
    std::string repoPath(const QString &branchOrTag) const;
    void loadBranches(const QString &select);
    void loadStats();
    void showStats();
    void updateCommits();
    void updateCodeFrequency();
    void layoutCards();

    Ui::InsightsWidget *ui;
    MainWidget *mMainWidget;
    QString mGroupId;
    QString mBranchOrTag;
    std::vector<GitCommitStat> mStats;
    bool mLinesReady = false;              // added/deleted lines are counted
    QVector<ContributorCard *> mCards;
    int mCardColumns = 0;
    quint64 mRequestId = 0;                // newer requests win
    std::shared_ptr<std::atomic<bool>> mCancel; // stops an outdated history walk
};

#endif // INSIGHTSWIDGET_H

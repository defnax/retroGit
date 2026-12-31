/*******************************************************************************
 * gui/CodeWidget.h                                                            *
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

#ifndef CODEWIDGET_H
#define CODEWIDGET_H

#include <QWidget>
#include <QString>
#include <atomic>
#include <memory>
#include <string>
#include <vector>
#include "interface/rsGit.h"
#include "gui/gxs/GxsIdDetails.h"

namespace Ui {
class CodeWidget;
}

class MainWidget;
class QLabel;

class CodeWidget : public QWidget
{
    Q_OBJECT

public:
    explicit CodeWidget(MainWidget *mainWidget, QWidget *parent = nullptr);
    ~CodeWidget();

    void setGroupId(const QString &groupId);
    void handleGitEvent(const RsGitEvent *e);
    void clear();
    void refresh();
    QString getSelectedBranchOrTag() const { return mSelectedBranchOrTag; }

private slots:
    void onOpenFolderClicked();
    void openSelectedFile();
    void onRepoBrowserContextMenu(const QPoint &pos);
    void onBranchComboChanged(const QString &text);
    void onCreateBranchClicked();
    void onPullRequestsClicked();
    void onCommitHistoryClicked();
    void onInsightsClicked();

private:
    void populateRepoBrowser(const QString &branchOrTag = "");
    void selectBranchOrTag(const QString &text);
    void clearRepoSummary();
    /** Open a commit like GitHub's commit page: details and diff. */
    void openCommit(const QString &fullHash);
    /** Fill the last-commit columns of the file list in the background. */
    void loadLastCommits(const std::string &repoPath, const QString &branchOrTag, const std::vector<std::string> &files);
    static void ownerIdFillCallback(GxsIdDetailsType type, const RsIdentityDetails &details, QObject *object, const QVariant &data);

    Ui::CodeWidget *ui;
    MainWidget *mMainWidget;
    QString mGroupId;
    QString mSelectedBranchOrTag;
    QLabel *mRepoAvatarLabel = nullptr;
    QLabel *mRepoAuthorLabel = nullptr;
    QLabel *mRepoMessageLabel = nullptr;
    QLabel *mRepoHashLabel = nullptr;
    QLabel *mRepoDateLabel = nullptr;
    RsGxsId mRepoOwnerId;
    quint64 mCountRequestId = 0;
    quint64 mLastCommitsRequestId = 0;                    // newer file lists win
    std::shared_ptr<std::atomic<bool>> mLastCommitsCancel; // stops an outdated history walk
};

#endif // CODEWIDGET_H

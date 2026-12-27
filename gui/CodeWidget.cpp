/*******************************************************************************
 * gui/CodeWidget.cpp                                                          *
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

#include "CodeWidget.h"
#include "ui_CodeWidget.h"
#include "MainWidget.h"
#include "GitBranchDialog.h"
#include "services/GitManager.h"
#include "gui/gxs/GxsIdDetails.h"
#include <QDir>
#include <QPushButton>
#include <QMenu>
#include <QDesktopServices>
#include <QUrl>
#include <QMessageBox>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QApplication>
#include <QStyle>
#include <QLabel>
#include <QCompleter>
#include <QLineEdit>
#include <QAbstractItemView>
#include <retroshare/rsinit.h>
#include <QPointer>
#include <QLocale>
#include <QToolButton>
#include <algorithm>
#include <set>
#include <QDateTime>
#include <QHeaderView>
#include <QTreeWidgetItemIterator>
#include "util/qtthreadsutils.h"
#include <util/rsthreads.h>

extern RsGit *rsGit;

class RepoBrowserItem : public QTreeWidgetItem
{
public:
    RepoBrowserItem(QTreeWidget *parent) : QTreeWidgetItem(parent) {}
    RepoBrowserItem(QTreeWidgetItem *parent) : QTreeWidgetItem(parent) {}

    bool operator<(const QTreeWidgetItem &other) const override
    {
        bool thisIsFolder = this->data(0, Qt::UserRole).toString().isEmpty();
        bool otherIsFolder = other.data(0, Qt::UserRole).toString().isEmpty();

        if (thisIsFolder != otherIsFolder) {
            return thisIsFolder; // Folders on top
        }

        return this->text(0).localeAwareCompare(other.text(0)) < 0;
    }
};

CodeWidget::CodeWidget(MainWidget *mainWidget, QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::CodeWidget)
    , mMainWidget(mainWidget)
{
    ui->setupUi(this);

    mRepoAvatarLabel = ui->mRepoAvatarLabel;
    mRepoAuthorLabel = ui->mRepoAuthorLabel;
    mRepoMessageLabel = ui->mRepoMessageLabel;
    mRepoHashLabel = ui->mRepoHashLabel;
    // Like GitHub: the hash of the latest commit opens that commit.
    connect(mRepoHashLabel, &QLabel::linkActivated, this, [this](const QString &fullHash) {
        openCommit(fullHash);
    });
    mRepoDateLabel = ui->mRepoDateLabel;

    ui->mRepoBrowserList->setContextMenuPolicy(Qt::CustomContextMenu);
    QHeaderView *browserHeader = ui->mRepoBrowserList->header();
    browserHeader->setSectionResizeMode(0, QHeaderView::Interactive);
    browserHeader->setSectionResizeMode(1, QHeaderView::Stretch);
    browserHeader->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    browserHeader->resizeSection(0, 260);
    connect(ui->mRepoBrowserList, &QTreeWidget::customContextMenuRequested, this, &CodeWidget::onRepoBrowserContextMenu);
    connect(ui->mBtnCommitHistory, &QToolButton::clicked, this, &CodeWidget::onCommitHistoryClicked);
    ui->mBtnCommitHistory->hide();
    // Like GitHub: the last commit message of a file or folder opens that commit.
    connect(ui->mRepoBrowserList, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int column) {
        if (item && column == 1) openCommit(item->data(1, Qt::UserRole).toString());
    });
    connect(ui->mRepoBrowserList, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int column) {
        if (item && column == 1 && !item->data(1, Qt::UserRole).toString().isEmpty()) return; // opened its commit
        openSelectedFile();
    });
    connect(ui->mBtnOpenFolder, &QPushButton::clicked, this, &CodeWidget::onOpenFolderClicked);
    connect(ui->mBtnCreateBranch, &QPushButton::clicked, this, &CodeWidget::onCreateBranchClicked);
    connect(ui->mBtnPullRequests, &QPushButton::clicked, this, &CodeWidget::onPullRequestsClicked);
    connect(ui->mBtnInsights, &QPushButton::clicked, this, &CodeWidget::onInsightsClicked);

    // Large repositories have dozens of branches and tags: show a limited,
    // scrollable list and let the user type to filter it.
    ui->mBranchCombo->setMaxVisibleItems(15);
    ui->mBranchCombo->setStyleSheet("QComboBox { combobox-popup: 0; }"); // honour maxVisibleItems on every style
    ui->mBranchCombo->setEditable(true);
    ui->mBranchCombo->setInsertPolicy(QComboBox::NoInsert);
    ui->mBranchCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    ui->mBranchCombo->setMinimumContentsLength(18);
    ui->mBranchCombo->lineEdit()->setPlaceholderText(tr("Filter branches and tags..."));
    ui->mBranchCombo->setToolTip(tr("Type to filter branches and tags"));
    QCompleter *completer = new QCompleter(ui->mBranchCombo->model(), ui->mBranchCombo);
    completer->setCaseSensitivity(Qt::CaseInsensitive);
    completer->setFilterMode(Qt::MatchContains);
    completer->setCompletionMode(QCompleter::PopupCompletion);
    completer->setMaxVisibleItems(15);
    ui->mBranchCombo->setCompleter(completer);

    // Typing must not switch branches: only a chosen entry does.
    connect(ui->mBranchCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int index) {
        selectBranchOrTag(ui->mBranchCombo->itemText(index));
    });
    connect(completer, QOverload<const QString &>::of(&QCompleter::activated), this, [this](const QString &text) {
        selectBranchOrTag(text);
    });
    connect(ui->mBranchCombo->lineEdit(), &QLineEdit::editingFinished, this, [this]() {
        const QString text = ui->mBranchCombo->currentText();
        if (ui->mBranchCombo->findText(text) >= 0) selectBranchOrTag(text);
        else ui->mBranchCombo->setEditText(mSelectedBranchOrTag); // unknown text: show the selection again
    });

    int iconSize = qMax(fontMetrics().height(), 24);
    ui->mBranchCombo->setIconSize(QSize(iconSize, iconSize));

    QIcon prIcon(":/images/git-pull-request.png");
    ui->mBtnPullRequests->setIcon(prIcon);
    ui->mBtnPullRequests->setIconSize(QSize(iconSize, iconSize));
    ui->mBtnInsights->setIconSize(QSize(iconSize, iconSize));

    clear();
}

CodeWidget::~CodeWidget()
{
    if (mLastCommitsCancel) *mLastCommitsCancel = true;
    delete ui;
}

void CodeWidget::clear()
{
    ui->mRepoBrowserList->clear();
    ui->mBtnOpenFolder->setEnabled(false);
    ui->mBtnCreateBranch->setEnabled(false);
    ui->mBtnCreateBranch->setVisible(false);
    ui->mBtnPullRequests->setText(tr("Pull requests (0)"));
    ui->mBtnPullRequests->setEnabled(false);
    ui->mBtnInsights->setEnabled(false);

    ui->mBranchCombo->blockSignals(true);
    ui->mBranchCombo->clear();
    ui->mBranchCombo->blockSignals(false);


    ui->mBranchCountLabel->setText("0 Branches");
    ui->mTagCountLabel->setText("0 Tags");
    mGroupId.clear();
    mSelectedBranchOrTag.clear();
    clearRepoSummary();
}

void CodeWidget::setGroupId(const QString &groupId)
{
    mGroupId = groupId;
    if (mGroupId.isEmpty()) {
        clear();
        return;
    }

    refresh();
}

void CodeWidget::refresh()
{
    if (mGroupId.isEmpty()) return;

    // Reset repository summary before loading the newly selected repository.
    // Otherwise values from the previous repository remain visible when the
    // new repository has no commits or is still being populated.
    clearRepoSummary();

    // Check if user is Admin of the repository
    bool isAdmin = false;
    std::list<RsGxsGroupId> groupIds({RsGxsGroupId(mGroupId.toStdString())});
    std::vector<RsGitGroup> groups;
    if (rsGit && rsGit->getGroups(groupIds, groups) && !groups.empty()) {
        uint32_t flags = groups[0].mMeta.mSubscribeFlags;
        isAdmin = IS_GROUP_ADMIN(flags);
        mRepoOwnerId = groups[0].mMeta.mAuthorId;
        if (mRepoAvatarLabel) {
            mRepoAvatarLabel->setPixmap(GxsIdDetails::makeDefaultIcon(mRepoOwnerId, GxsIdDetails::SMALL));
            if (mRepoOwnerId.isNull())
                mRepoAvatarLabel->setToolTip(tr("Repository owner: anonymous"));
            else
                GxsIdDetails::process(mRepoOwnerId, &CodeWidget::ownerIdFillCallback, this);
        }
    }

    QString rawPath = mMainWidget->getLocalPath();
    ui->mBtnOpenFolder->setEnabled(!rawPath.isEmpty() && QDir(rawPath).exists());
    ui->mBtnCreateBranch->setEnabled(isAdmin);
    ui->mBtnCreateBranch->setVisible(isAdmin);
    ui->mBtnPullRequests->setEnabled(true);
    ui->mBtnInsights->setEnabled(true);

    // Fetch count of open pull requests
    int openPRCount = 0;
    std::vector<RsGitPullRequest> pullRequests;
    if (rsGit && rsGit->getPullRequests(RsGxsGroupId(mGroupId.toStdString()), pullRequests)) {
        std::string bareRepoPath = GitManager::getBareRepoPath(mGroupId.toStdString());
        for (const auto &pr : pullRequests) {
            bool isOpen = (pr.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_UNPROCESSED) && (pr.mStatus == 0);
            if (isOpen) {
                if (GitManager::isBranchMerged(bareRepoPath, pr.sourceRef(), pr.mTargetBranch)) {
                    isOpen = false;
                    // Automatically mark as processed locally
                    uint32_t token;
                    rsGit->setMessageProcessedStatus(token, RsGxsGrpMsgIdPair(RsGxsGroupId(mGroupId.toStdString()), pr.mMeta.mMsgId), true);
                }
            } else if (pr.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_UNPROCESSED) {
                // Automatically mark as processed locally if status is Closed or Merged
                uint32_t token;
                rsGit->setMessageProcessedStatus(token, RsGxsGrpMsgIdPair(RsGxsGroupId(mGroupId.toStdString()), pr.mMeta.mMsgId), true);
            }
            if (isOpen) {
                openPRCount++;
            }
        }
    }
    int unreadPRCount = 0;
    for (const auto &pr : pullRequests)
        if (pr.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD) ++unreadPRCount;
    ui->mBtnPullRequests->setText(tr("Pull requests (%1)").arg(unreadPRCount));




    // 1. Branches and tags of the working folder, plus those published in RetroGit's
    //    copy: a branch published after the clone is not in the working folder.
    const std::string publishedPath = GitManager::getBareRepoPath(mGroupId.toStdString());
    const QString workingPath = mMainWidget->getLocalPath();
    const std::string localPath = workingPath.toStdString();
    const bool hasWorkingFolder = !localPath.empty() && GitManager::isValidRepository(localPath);
    std::string bareRepoPath = hasWorkingFolder ? localPath : publishedPath;
    std::vector<std::string> branches;
    std::string currentBranch;
    std::vector<std::string> tags;
    std::set<std::string> publishedOnly; // branches only in RetroGit's copy

    // Load icons
    int iconSize = qMax(fontMetrics().height(), 24);
    QPixmap branchPixmap(":/images/git-branch-2.png");
    QPixmap tagPixmap(":/images/tag.png");
    ui->mBranchCountIcon->setPixmap(branchPixmap.scaled(iconSize, iconSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    ui->mTagCountIcon->setPixmap(tagPixmap.scaled(iconSize, iconSize, Qt::KeepAspectRatio, Qt::SmoothTransformation));

    // Disable signals during combo repopulation to prevent multiple refreshes
    ui->mBranchCombo->blockSignals(true);
    // The edit text may hold a partial filter: keep the actual selection.
    QString previousSelected = mSelectedBranchOrTag;
    ui->mBranchCombo->clear();

    const bool branchesOk = GitManager::getBranches(bareRepoPath, branches, currentBranch);
    if (hasWorkingFolder) {
        std::vector<std::string> published;
        std::string publishedCurrent;
        if (GitManager::getBranches(publishedPath, published, publishedCurrent))
            for (const std::string& branch : published)
                if (std::find(branches.begin(), branches.end(), branch) == branches.end()) {
                    branches.push_back(branch);
                    publishedOnly.insert(branch);
                }
    }
    if (branchesOk || !branches.empty()) {
        ui->mBranchCountLabel->setText(tr("%1 Branches").arg(branches.size()));

        // Add branches to combo
        for (const std::string& branch : branches) {
            ui->mBranchCombo->addItem(QIcon(":/images/git-branch-2.png"), QString::fromStdString(branch));
            if (publishedOnly.count(branch))
                ui->mBranchCombo->setItemData(ui->mBranchCombo->count() - 1,
                    tr("Published branch, not in your working folder yet. Shown from RetroGit's copy."), Qt::ToolTipRole);
        }
    } else {
        ui->mBranchCountLabel->setText(tr("0 Branches"));
    }

    const bool tagsOk = GitManager::getTags(bareRepoPath, tags);
    if (hasWorkingFolder) {
        std::vector<std::string> publishedTags;
        if (GitManager::getTags(publishedPath, publishedTags))
            for (const std::string& tag : publishedTags)
                if (std::find(tags.begin(), tags.end(), tag) == tags.end()) tags.push_back(tag);
    }
    if (tagsOk || !tags.empty()) {
        ui->mTagCountLabel->setText(tr("%1 Tags").arg(tags.size()));

        // Add tags to combo
        for (const std::string& tag : tags) {
            ui->mBranchCombo->addItem(QIcon(":/images/tag.png"), QString::fromStdString(tag));
        }
    } else {
        ui->mTagCountLabel->setText(tr("0 Tags"));
    }


    // Restore selection or select default active branch
    int selectIdx = -1;
    if (!previousSelected.isEmpty()) {
        selectIdx = ui->mBranchCombo->findText(previousSelected);
    }
    if (selectIdx == -1 && !currentBranch.empty()) {
        selectIdx = ui->mBranchCombo->findText(QString::fromStdString(currentBranch));
    }
    if (selectIdx == -1 && ui->mBranchCombo->count() > 0) {
        selectIdx = 0;
    }

    if (selectIdx != -1) {
        ui->mBranchCombo->setCurrentIndex(selectIdx);
        mSelectedBranchOrTag = ui->mBranchCombo->currentText();
    } else {
        mSelectedBranchOrTag.clear();
    }
    ui->mBranchCombo->blockSignals(false);

    // A branch or tag only published so far is read from RetroGit's copy.
    bareRepoPath = GitManager::repoForBranch(localPath, publishedPath, mSelectedBranchOrTag.toStdString());

    // 2. Populate file list for selected branch/tag
    std::vector<GitCommitInfo> summaryCommits;
    if (GitManager::getCommitLog(bareRepoPath, summaryCommits, mSelectedBranchOrTag.toStdString()) && !summaryCommits.empty()) {
        const auto &latest = summaryCommits.front();
        const QString message = QString::fromStdString(latest.message).toHtmlEscaped();
        const QString author = QString::fromStdString(latest.author).toHtmlEscaped();
        const QString hash = QString::fromStdString(latest.hash).toHtmlEscaped();
        const QString date = QString::fromStdString(latest.date).toHtmlEscaped();
        mRepoAuthorLabel->setText(author);
        mRepoMessageLabel->setText(message);
        const QString fullHash = QString::fromStdString(latest.full_hash.empty() ? latest.hash : latest.full_hash);
        mRepoHashLabel->setText(QString("<a href=\"%1\">%2</a>").arg(fullHash.toHtmlEscaped(), hash));
        mRepoHashLabel->setToolTip(tr("View commit %1").arg(fullHash.toHtmlEscaped()));
        mRepoDateLabel->setText(date);
        // The full count needs a walk over the whole history: compute it in the background.
        ui->mBtnCommitHistory->setText(tr("Commits"));
        ui->mBtnCommitHistory->show();
        const quint64 requestId = ++mCountRequestId;
        const std::string countPath = bareRepoPath;
        const std::string countRef = mSelectedBranchOrTag.toStdString();
        QPointer<CodeWidget> self(this);
        RsThread::async([self, requestId, countPath, countRef]() {
            std::vector<GitCommitInfo> none;
            size_t total = 0;
            const bool ok = GitManager::getCommitHistory(countPath, none, countRef, 0, 0, "", &total);
            RsQThreadUtils::postToObject([self, requestId, ok, total]() {
                if (!self || requestId != self->mCountRequestId || !ok) return;
                self->ui->mBtnCommitHistory->setText(total == 1 ? tr("1 Commit")
                    : tr("%1 Commits").arg(QLocale().toString(qulonglong(total))));
            }, qApp);
        });
    } else {
        mRepoMessageLabel->setText(tr("No commits available"));
    }
    populateRepoBrowser(mSelectedBranchOrTag);

    if (mMainWidget) {
        mMainWidget->refreshGitWidget();
    }
}

void CodeWidget::clearRepoSummary()
{
    mRepoOwnerId.clear();
    ++mCountRequestId; // drop a commit count still being computed
    ui->mBtnCommitHistory->setText(QString());
    ui->mBtnCommitHistory->hide();
    for (QLabel *label : {mRepoAvatarLabel, mRepoAuthorLabel, mRepoMessageLabel,
                          mRepoHashLabel, mRepoDateLabel}) {
        if (!label) continue;
        label->clear();
        label->setToolTip(QString());
    }
}

void CodeWidget::ownerIdFillCallback(GxsIdDetailsType type, const RsIdentityDetails &details, QObject *object, const QVariant &)
{
    CodeWidget *self = qobject_cast<CodeWidget*>(object);
    if (!self || !self->mRepoAvatarLabel) return;
    if (details.mId != self->mRepoOwnerId) return; // another repository was selected meanwhile

    if (type == GXS_ID_DETAILS_TYPE_DONE) {
        QPixmap pix;
        if (details.mAvatar.mSize > 0 &&
            GxsIdDetails::loadPixmapFromData(details.mAvatar.mData, details.mAvatar.mSize, pix, GxsIdDetails::SMALL))
            self->mRepoAvatarLabel->setPixmap(pix);
    }

    const QString tip = GxsIdTableItem::makeToolTip(details, self->fontMetrics().height());
    self->mRepoAvatarLabel->setToolTip(tr("Repository owner") + "<br/>" + tip);
}

void CodeWidget::onCommitHistoryClicked()
{
    if (mMainWidget && !mGroupId.isEmpty())
        mMainWidget->showCommitHistory(mGroupId, mSelectedBranchOrTag);
}

void CodeWidget::onInsightsClicked()
{
    if (mMainWidget && !mGroupId.isEmpty())
        mMainWidget->showInsights(mGroupId, mSelectedBranchOrTag);
}

void CodeWidget::handleGitEvent(const RsGitEvent *e)
{
    if (mGroupId.isEmpty() || e->mGitGroupId != RsGxsGroupId(mGroupId.toStdString()))
        return;

    if (e->mGitEventCode == RsGitEventCode::NEW_POST || e->mGitEventCode == RsGitEventCode::READ_STATUS_CHANGED || e->mGitEventCode == RsGitEventCode::POST_UPDATED) {
        refresh();
    }
}

void CodeWidget::onOpenFolderClicked()
{
    QString localPath = mMainWidget->getLocalPath();
    if (!localPath.isEmpty() && QDir(localPath).exists()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(localPath));
    } else {
        QMessageBox::warning(this, tr("Warning"), tr("Local working directory does not exist or is not set."));
    }
}

void CodeWidget::onRepoBrowserContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = ui->mRepoBrowserList->itemAt(pos);
    if (!item) return;

    // Only show context menu for files
    QString filePath = item->data(0, Qt::UserRole).toString();
    if (filePath.isEmpty()) return;

    QMenu contextMnu(this);
    contextMnu.addAction(QIcon(":/images/open.png"), tr("Open File"), this, &CodeWidget::openSelectedFile);
    contextMnu.exec(ui->mRepoBrowserList->mapToGlobal(pos));
}

namespace {
// Opening these with the system handler runs code: ask first.
bool isExecutableFile(const QString &path)
{
    static const QStringList risky = {
        "exe", "com", "bat", "cmd", "ps1", "psm1", "vbs", "vbe", "js", "jse", "wsf", "wsh", "msi", "msp",
        "scr", "pif", "lnk", "hta", "cpl", "jar", "reg", "sh", "bash", "command", "app", "dll", "appx",
        "msix", "url", "desktop", "scf", "inf", "py", "pyw", "pl", "rb", "apk", "deb", "rpm", "run", "bin"
    };
    return risky.contains(QFileInfo(path).suffix().toLower());
}
}

void CodeWidget::openSelectedFile()
{
    QTreeWidgetItem *item = ui->mRepoBrowserList->currentItem();
    if (!item) return;

    QString selectedFile = item->data(0, Qt::UserRole).toString();
    if (selectedFile.isEmpty()) return; // Skip folders

    // File names come from the repository, i.e. from a remote peer.
    if (!GitManager::isSafeRelativePath(selectedFile.toStdString())) {
        QMessageBox::critical(this, tr("Error"), tr("The file name is not a safe relative path."));
        return;
    }
    if (isExecutableFile(selectedFile) &&
        QMessageBox::warning(this, tr("Open File"),
            tr("'%1' may be a program or script. Opening it can run code from the repository on your computer.\n\nOpen it anyway?")
                .arg(selectedFile), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;

    QString rawPath = mMainWidget->getLocalPath();
    QString filePath;
    bool opened = false;

    // 1. Try to open from working directory if it exists
    if (!rawPath.isEmpty()) {
        QString localPath = QDir::cleanPath(rawPath);
        if (QDir(localPath).exists()) {
            filePath = QDir::cleanPath(QDir(localPath).filePath(selectedFile));
            if (filePath.startsWith(localPath + "/") && QFile::exists(filePath)) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
                opened = true;
            }
        }
    }

    // 2. If not opened, extract from bare repository to temp folder and open
    if (!opened) {
        std::string barePath = GitManager::getBareRepoPath(mGroupId.toStdString());
        QString tempDir = QDir::cleanPath(QString::fromStdString(RsAccounts::AccountDirectory()) + "/retrogit_temp/previews/" + mGroupId);
        filePath = QDir::cleanPath(tempDir + "/" + selectedFile);
        if (!filePath.startsWith(tempDir + "/")) {
            QMessageBox::critical(this, tr("Error"), tr("The file name is not a safe relative path."));
            return;
        }
        QDir().mkpath(QFileInfo(filePath).absolutePath());

        if (GitManager::extractFile(barePath, selectedFile.toStdString(), filePath.toStdString(), mSelectedBranchOrTag.toStdString())) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
        } else {
            QMessageBox::critical(this, tr("Error"), tr("Failed to extract and open file from repository."));
        }
    }
}

void CodeWidget::populateRepoBrowser(const QString &branchOrTag)
{
    ++mLastCommitsRequestId; // results for the previous list are dropped
    if (mLastCommitsCancel) *mLastCommitsCancel = true;
    ui->mRepoBrowserList->clear();
    if (mGroupId.isEmpty()) return;

    // The working folder, or RetroGit's copy for a branch only published so far.
    const std::string bareRepoPath = GitManager::repoForBranch(mMainWidget->getLocalPath().toStdString(),
        GitManager::getBareRepoPath(mGroupId.toStdString()), branchOrTag.toStdString());
    std::vector<std::string> files;

    if (GitManager::getRepoFiles(bareRepoPath, files, branchOrTag.toStdString())) {
        QIcon folderIcon(":/images/file-directory-fill-24_.png");
        QIcon fileIcon(":/images/file-16_.png");

        QMap<QString, RepoBrowserItem*> folderItems;

        for (const std::string& file : files) {
            QString filePath = QString::fromStdString(file);
            QStringList parts = filePath.split('/');

            RepoBrowserItem *parentItem = nullptr;
            QString currentPath = "";

            // Loop through parent directories
            for (int i = 0; i < parts.size() - 1; ++i) {
                if (parts[i].isEmpty()) continue;
                if (i > 0) currentPath += "/";
                currentPath += parts[i];

                if (folderItems.contains(currentPath)) {
                    parentItem = folderItems[currentPath];
                } else {
                    RepoBrowserItem *newFolderItem;
                    if (parentItem) {
                        newFolderItem = new RepoBrowserItem(parentItem);
                    } else {
                        newFolderItem = new RepoBrowserItem(ui->mRepoBrowserList);
                    }
                    newFolderItem->setText(0, parts[i]);
                    newFolderItem->setIcon(0, folderIcon);
                    newFolderItem->setData(0, Qt::UserRole, ""); // Empty marks it as a folder
                    newFolderItem->setData(0, Qt::UserRole + 1, currentPath);
                    folderItems[currentPath] = newFolderItem;
                    parentItem = newFolderItem;
                }
            }

            // Add the file leaf item
            if (!parts.isEmpty() && !parts.last().isEmpty()) {
                RepoBrowserItem *fileItem;
                if (parentItem) {
                    fileItem = new RepoBrowserItem(parentItem);
                } else {
                    fileItem = new RepoBrowserItem(ui->mRepoBrowserList);
                }
                fileItem->setText(0, parts.last());
                fileItem->setIcon(0, fileIcon);
                fileItem->setData(0, Qt::UserRole, filePath);
            }
        }

        // Sort items: folders on top, then alphabetical order
        ui->mRepoBrowserList->sortItems(0, Qt::AscendingOrder);
        loadLastCommits(bareRepoPath, branchOrTag, files);
    }
}

void CodeWidget::selectBranchOrTag(const QString &text)
{
    const int index = ui->mBranchCombo->findText(text);
    if (text.isEmpty() || index < 0) return;
    if (ui->mBranchCombo->currentIndex() != index) {
        ui->mBranchCombo->blockSignals(true);
        ui->mBranchCombo->setCurrentIndex(index);
        ui->mBranchCombo->blockSignals(false);
    }
    if (text == mSelectedBranchOrTag) return; // already shown
    onBranchComboChanged(text);
}

void CodeWidget::onBranchComboChanged(const QString &text)
{
    if (text.isEmpty()) return;
    mSelectedBranchOrTag = text;
    populateRepoBrowser(mSelectedBranchOrTag);

    if (mMainWidget) {
        mMainWidget->refreshGitWidget();
    }
}

void CodeWidget::onCreateBranchClicked()
{
    if (mGroupId.isEmpty()) return;

    // 1. Fetch current branches and active branch
    std::string bareRepoPath = GitManager::getBareRepoPath(mGroupId.toStdString());
    const QString workingPath = mMainWidget->getLocalPath();
    if (!workingPath.isEmpty() && GitManager::isValidRepository(workingPath.toStdString()))
        bareRepoPath = workingPath.toStdString();
    if (workingPath.isEmpty() || !GitManager::isValidRepository(workingPath.toStdString())) {
        QMessageBox::warning(this, tr("Create Branch"), tr("Initialize or clone a local working repository before creating a branch."));
        return;
    }
    std::vector<std::string> branches;
    std::string currentBranch;

    if (!GitManager::getBranches(bareRepoPath, branches, currentBranch)) {
        QMessageBox::critical(this, tr("Error"), tr("Failed to read repository branches."));
        return;
    }

    QStringList qBranches;
    for (const std::string& b : branches) {
        qBranches.append(QString::fromStdString(b));
    }

    // 2. Open GitBranchDialog
    GitBranchDialog dlg(qBranches, QString::fromStdString(currentBranch), this);
    if (dlg.exec() == QDialog::Accepted) {
        QString newBranchName = dlg.getBranchName();
        QString sourceBranchName = dlg.getSourceBranch();

        if (newBranchName.isEmpty()) {
            QMessageBox::warning(this, tr("Warning"), tr("Branch name cannot be empty."));
            return;
        }

        // 3. Create the new branch and switch HEAD to it
        if (GitManager::createBranch(bareRepoPath, newBranchName.toStdString(), sourceBranchName.toStdString())) {
            mMainWidget->showNotice(tr("Branch Created"), tr("Branch '%1' created in your working folder. Commit and publish to share it.").arg(newBranchName), MainWidget::NoticeSuccess);
            refresh();
            mMainWidget->refreshGitWidget();
        } else {
            QMessageBox::critical(this, tr("Error"), tr("Failed to create branch. Check that the source exists and your working files can be checked out safely."));
        }
    }
}

void CodeWidget::onPullRequestsClicked()
{
    if (mGroupId.isEmpty()) return;
    mMainWidget->showPullRequests(mGroupId);
}

namespace {
// "5 months ago", like GitHub.
QString relativeDate(qint64 when)
{
    if (when <= 0) return QString();
    const qint64 age = qMax<qint64>(0, QDateTime::currentSecsSinceEpoch() - when);
    const auto ago = [](qint64 n, const QString &one, const QString &many) {
        return n == 1 ? one : many.arg(n);
    };
    if (age < 60) return CodeWidget::tr("just now");
    if (age < 3600) return ago(age / 60, CodeWidget::tr("1 minute ago"), CodeWidget::tr("%1 minutes ago"));
    if (age < 86400) return ago(age / 3600, CodeWidget::tr("1 hour ago"), CodeWidget::tr("%1 hours ago"));
    if (age < 2 * 86400) return CodeWidget::tr("yesterday");
    if (age < 30 * 86400) return CodeWidget::tr("%1 days ago").arg(age / 86400);
    if (age < 60 * 86400) return CodeWidget::tr("last month");
    if (age < 365 * 86400) return CodeWidget::tr("%1 months ago").arg(age / (30 * 86400));
    if (age < 2 * 365 * 86400) return CodeWidget::tr("last year");
    return CodeWidget::tr("%1 years ago").arg(age / (365 * 86400));
}
}

void CodeWidget::openCommit(const QString &fullHash)
{
    if (!mMainWidget || mGroupId.isEmpty() || fullHash.isEmpty()) return;
    mMainWidget->showCommitDetails(fullHash, QString::fromStdString(GitManager::getBareRepoPath(mGroupId.toStdString())));
    mMainWidget->showDiffForCommit(fullHash);
}

void CodeWidget::loadLastCommits(const std::string &repoPath, const QString &branchOrTag, const std::vector<std::string> &files)
{
    const quint64 requestId = mLastCommitsRequestId;
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    mLastCommitsCancel = cancel;
    const std::string ref = branchOrTag.toStdString();
    QPointer<CodeWidget> self(this);

    // A long history walk: never on the GUI thread.
    RsThread::async([self, requestId, cancel, repoPath, ref, files]() {
        std::map<std::string, GitCommitInfo> lastCommits;
        if (!GitManager::getLastCommits(repoPath, ref, files, lastCommits, [cancel]() { return cancel->load(); }) ||
            cancel->load())
            return;
        RsQThreadUtils::postToObject([self, requestId, lastCommits]() {
            if (!self || requestId != self->mLastCommitsRequestId) return;
            for (QTreeWidgetItemIterator it(self->ui->mRepoBrowserList); *it; ++it) {
                QTreeWidgetItem *item = *it;
                QString path = item->data(0, Qt::UserRole).toString();
                if (path.isEmpty()) path = item->data(0, Qt::UserRole + 1).toString(); // folder
                const auto found = lastCommits.find(path.toStdString());
                if (found == lastCommits.end()) continue;
                const GitCommitInfo &commit = found->second;
                const QString message = QString::fromStdString(commit.message);
                const QString date = QString::fromStdString(commit.date);
                item->setText(1, message);
                item->setData(1, Qt::UserRole, QString::fromStdString(commit.full_hash));
                item->setToolTip(1, CodeWidget::tr("%1\n%2, %3, %4\nClick to view this commit.")
                                        .arg(message, QString::fromStdString(commit.author), date,
                                             QString::fromStdString(commit.hash)));
                item->setText(2, relativeDate(commit.time));
                item->setToolTip(2, date);
            }
        }, qApp);
    });
}

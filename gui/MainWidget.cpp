/*******************************************************************************
 * gui/MainWidget.cpp                                                          *
 *                                                                             *
 * Copyright (C) 2020 RetroShare Team <retroshare.project@gmail.com>           *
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

#include "MainWidget.h"
#include <QUuid>
#include "PullRequestsWidget.h"
#include "MilestonesWidget.h"
#include "CommitHistoryWidget.h"
#include "InsightsWidget.h"
#include "PullRequestDetailsWidget.h"
#include "RetroGitLink.h"
#include "GitCommitDialog.h"
#include "GitGroupDialog.h"
#include "ui_MainWidget.h"
#include "gui/MainWindow.h"
#include "gui/RetroShareLink.h"
#include <QApplication>
#include <QClipboard>
#include <QUrlQuery>

#include "gui/common/RSTreeWidget.h"
#include "gui/gxs/GxsIdDetails.h"
#include "util/HandleRichText.h"
#include "gui/gxs/GxsIdTreeWidgetItem.h"
#include "gui/GitUserNotify.h"
#include "gui/settings/rsharesettings.h"
#include "interface/rsGit.h"
#include "retroshare/rsgxsflags.h"
#include "retroshare/rsservicecontrol.h"
#include "retroshare/rsgxsifacehelper.h"
#include "retroshare/rsreputations.h"
#include <retroshare/rsinit.h>
#include "services/p3Git.h"
#include "services/rsGitItems.h"
#include "services/GitManager.h"
#include "GitCommitDialog.h"

#include <QMenu>
#include <QTimer>
#include <QTime>
#include <iostream>
#include <string>

#include "gui/common/RSTreeWidget.h"
#include "util/DateTime.h"
#include "util/qtthreadsutils.h"
#include "util/misc.h"
#include <util/rsthreads.h>
#include <QLabel>
#include <QScrollBar>
#include <QScrollArea>
#include <QSplitter>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QListWidget>
#include <QDesktopServices>
#include <QUrl>
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QLocale>
#include <QThread>
#include <QProgressDialog>
#include <QCoreApplication>
#include <QStyle>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QClipboard>
#include <QTextBrowser>
#include <QTabBar>
#include <QFileInfo>
#include <QShortcut>
#include <QCheckBox>
#include <QEvent>
#include <QApplication>
#include <QEventLoop>
#include <QDirIterator>
#include <QPointer>
#include <retroshare/rsfiles.h>
#include <retroshare/rsidentity.h>

#define IMAGE_GIT ":/images/git-white.png"

namespace {
// Diffs longer than this are truncated: QTextBrowser becomes unusable with
// hundreds of thousands of rich-text blocks.
const size_t MAX_DIFF_LINES = 20000;

void appendDiffLines(QString &html, const std::vector<GitDiffLine> &diffLines)
{
    bool inHunk = false;
    size_t shown = 0;
    for (const GitDiffLine& line : diffLines) {
        if (++shown > MAX_DIFF_LINES) {
            if (inHunk) html += "</div>";
            inHunk = false;
            html += "<div class='header-banner'>" +
                QObject::tr("Diff truncated after %1 lines.").arg(MAX_DIFF_LINES) + "</div>";
            break;
        }
        QString lineText = QString::fromStdString(line.text);
        while (lineText.endsWith('\n') || lineText.endsWith('\r')) {
            lineText.chop(1);
        }
        QString escapedText = lineText.toHtmlEscaped();

        if (line.origin == 'F') {
            if (inHunk) {
                html += "</div>"; // Close previous hunk card
                inHunk = false;
            }
            if (lineText.startsWith("diff --git")) {
                html += "<div class='file-header'>" + escapedText + "</div>";
            } else {
                html += "<div class='file-header-detail'>" + escapedText + "</div>";
            }
        } else if (line.origin == 'H') {
            if (inHunk) {
                html += "</div>"; // Close previous hunk card
            }
            html += "<div class='hunk-header'>" + escapedText + "</div>";
            html += "<div class='hunk-card'>";
            inHunk = true;
        } else {
            if (!inHunk) {
                html += "<div class='hunk-card'>";
                inHunk = true;
            }

            if (line.origin == '+') {
                html += "<div class='line line-add'>+ " + escapedText + "</div>";
            } else if (line.origin == '-') {
                html += "<div class='line line-del'>- " + escapedText + "</div>";
            } else if (line.origin == ' ') {
                html += "<div class='line line-ctx'>  " + escapedText + "</div>";
            } else {
                html += "<div class='line line-ctx'>" + escapedText + "</div>";
            }
        }
    }
    if (inHunk) {
        html += "</div>"; // Close final hunk card
    }
}

// Remove RetroGit temporary files that are no longer needed. Published packs
// are shared for 30 days; previews are only needed while they are open.
void cleanupTemporaryFiles()
{
    const QString root = QDir::cleanPath(QString::fromStdString(RsAccounts::AccountDirectory()) + "/retrogit_temp");
    const QDateTime now = QDateTime::currentDateTime();
    QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo info = it.fileInfo();
        const bool preview = path.contains("/retrogit_temp/previews/");
        const qint64 maxAgeDays = preview ? 1 : 31;
        if (info.lastModified().daysTo(now) > maxAgeDays) QFile::remove(path);
    }
}
}

MainWidget::MainWidget(QWidget *parent, RetroGitNotify *notify):
    MainPage(parent),
    // mNotify(notify),
    ui(new Ui::MainWidget)
{
    (void)notify;
    ui->setupUi(this);

    setProperty("retroLight", palette().base().color().lightness() >= 128);

    /* Set initial size the splitter */
    ui->splitter->setStretchFactor(0, 0);
    ui->splitter->setStretchFactor(1, 1);

    /* Setup Combo Box strings */
    ui->comboBox->addItem(tr("All Repositories"), 0);
    ui->comboBox->addItem(tr("My Repositories"), 1);
    ui->comboBox->addItem(tr("Subscribed Repositories"), 2);
    ui->comboBox->addItem(tr("Popular Repositories"), 3);
    ui->comboBox->addItem(tr("Other Repositories"), 4);
    connect(ui->comboBox, SIGNAL(currentIndexChanged(int)), this,
          SLOT(selectGroupSet(int)));
    connect(ui->treeWidget, SIGNAL(treeCustomContextMenuRequested(QPoint)), this,
          SLOT(groupListCustomPopupMenu(QPoint)));

    /* Setup Group Tree */
    mActiveGroupsItem = ui->treeWidget->treeWidget()->invisibleRootItem();

    /* Add the New Group button */
    QToolButton *newGroupButton = new QToolButton(this);
    newGroupButton->setIcon(QIcon(":/icons/png/add.png"));
    newGroupButton->setToolTip(tr("Create Group"));
    ui->treeWidget->addToolButton(newGroupButton);

    // RetroGit has no distant (network-wide) group search: hide that line edit.
    ui->treeWidget->setDistSearchVisible(false);
    
    // Clear Right Pane and add modular sub-widgets
    ui->rightPaneTabWidget->clear();
    
    mNoticeTimer = new QTimer(this);
    mNoticeTimer->setSingleShot(true);
    connect(mNoticeTimer, &QTimer::timeout, this, &MainWidget::hideNotice);
    connect(ui->noticeCloseButton, &QToolButton::clicked, this, &MainWidget::hideNotice);
    connect(ui->noticeActionButton, &QPushButton::clicked, this, &MainWidget::onNoticeActionClicked);
    ui->noticeFrame->hide();

    mGitWidget = new GitWidget(this, ui->rightPaneTabWidget);
    mCodeWidget = new CodeWidget(this, ui->rightPaneTabWidget);
    mPushesWidget = new PushesWidget(this, ui->rightPaneTabWidget);

    applyRetroGitLightStyles();
    
    ui->rightPaneTabWidget->addTab(mGitWidget, QIcon(":/images/git.png"), tr("Working Directory"));
    ui->rightPaneTabWidget->addTab(mCodeWidget, QIcon(":/images/code-16_.png"), tr("Code"));
    ui->rightPaneTabWidget->addTab(mPushesWidget, QIcon(":/images/database_.png"), tr("Pushes / Packs"));
    
    ui->rightPaneTabWidget->setTabsClosable(true);
    connect(ui->rightPaneTabWidget, SIGNAL(tabCloseRequested(int)), this, SLOT(onTabCloseRequested(int)));

    processSettings(true);

    // Verbose PR diagnostics are opt-in: message enumeration can be frequent.
    auto *debugCheck = new QCheckBox(tr("RetroGit debug logging"), ui->titleBarFrame);
    debugCheck->setToolTip(tr("Enable verbose RetroGit diagnostics in the debug log"));
    ui->titleBarFrame->layout()->addWidget(debugCheck);
    Settings->beginGroup("RetroGit");
    debugCheck->setChecked(Settings->value("DebugLogging", false).toBool());
    Settings->endGroup();
    setRetroGitDebugEnabled(debugCheck->isChecked());
    connect(debugCheck, &QCheckBox::toggled, this, [](bool enabled) {
        setRetroGitDebugEnabled(enabled);
        Settings->beginGroup("RetroGit");
        Settings->setValue("DebugLogging", enabled);
        Settings->endGroup();
    });

    connect(newGroupButton, SIGNAL(clicked()), this, SLOT(createGroup()));
    connect(ui->treeWidget->treeWidget(), SIGNAL(itemSelectionChanged()), this, SLOT(onTreeSelectionChanged()));

#ifdef RSLINK_HAS_PLUGIN_HOSTS
    // retroshare://git?... links in chats, mails and forums open here.
    QPointer<MainWidget> linkTarget(this);
    RetroShareLink::registerPluginHost(RETROGIT_LINK_HOST, tr("RetroGit repository"),
        [linkTarget](const QUrl &url) { return linkTarget && linkTarget->openLink(url); });
#endif

    // Create F5 shortcut for silent repository refresh
    QShortcut *refreshShortcut = new QShortcut(QKeySequence(Qt::Key_F5), this);
    // refreshCurrentRepo() is a normal method, not a slot: SLOT() would silently not connect.
    connect(refreshShortcut, &QShortcut::activated, this, &MainWidget::refreshCurrentRepo);

    // Commit Details panel (left pane, below the repository list): defined in MainWidget.ui
    mCommitDetailsWidget = ui->commitDetailsWidget;
    mDetailsHashLabel = ui->detailsHashLabel;
    mDetailsTitleLabel = ui->detailsTitleLabel;
    mDetailsBodyText = ui->detailsBodyText;
    mDetailsAuthorFrame = ui->detailsAuthorFrame;
    mDetailsAuthorNameLabel = ui->detailsAuthorNameLabel;
    mDetailsAuthorEmailLabel = ui->detailsAuthorEmailLabel;
    mDetailsDateLabel = ui->detailsDateLabel;
    mChangedFilesTree = ui->changedFilesTree;

    // A transparent scroll area so long commit messages scroll instead of growing the pane.
    ui->detailsScrollArea->viewport()->setAutoFillBackground(false);
    ui->detailsScrollContents->setAutoFillBackground(false);

    connect(mChangedFilesTree, SIGNAL(customContextMenuRequested(QPoint)), this, SLOT(onChangedFilesContextMenu(QPoint)));
    connect(mChangedFilesTree, SIGNAL(itemDoubleClicked(QTreeWidgetItem*,int)), this, SLOT(onChangedFilesDoubleClicked(QTreeWidgetItem*,int)));

    // Commit metadata comes from remote peers: never interpret it as rich text.
    for (QLabel *label : {mDetailsHashLabel, mDetailsTitleLabel, mDetailsBodyText,
                          mDetailsAuthorNameLabel, mDetailsAuthorEmailLabel, mDetailsDateLabel})
        label->setTextFormat(Qt::PlainText);

    // Issues of BugShare that the commit mentions (only with the BugShare plugin)
    ui->detailsIssuesLabel->hide();
    connect(ui->detailsIssuesLabel, &QLabel::linkActivated, this, [this](const QString &key) {
        RetroGitLink::openIssue(getSelectedGroupId(), key);
    });
    mLink = new RetroGitLink(this);

    mCommitDetailsWidget->hide(); // Hide initially until a commit is selected!

    loadGroupMeta();

    // Bursts of backend events are coalesced into one refresh.
    mEventTimer = new QTimer(this);
    mEventTimer->setSingleShot(true);
    mEventTimer->setInterval(300);
    connect(mEventTimer, &QTimer::timeout, this, &MainWidget::processPendingEvents);

    RsThread::async([]() { cleanupTemporaryFiles(); });

    /* Register for Git events using the dynamic GIT event type */
    if (rsEvents) {
    RsEventType gitEventType = (RsEventType)rsEvents->getDynamicEventType("GIT");
    QPointer<MainWidget> self(this);
    rsEvents->registerEventsHandler(
        [self](std::shared_ptr<const RsEvent> event) {
          // Validity is checked on the GUI thread, where the widget is deleted.
          RsQThreadUtils::postToObject(
              [self, event]() { if (self) self->handleEvent_main_thread(event); }, qApp);
        },
        mEventHandlerId, gitEventType);
    }
    
    mFontSizeHandler.registerFontSize(ui->treeWidget->treeWidget(), 1.2f);
}

void MainWidget::changeEvent(QEvent *event)
{
    MainPage::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        applyRetroGitLightStyles();
}

void MainWidget::applyRetroGitLightStyles()
{
    const bool light = palette().base().color().lightness() >= 128;
    setProperty("retroLight", light);
    QWidget *summaryFrame = mCodeWidget ? mCodeWidget->findChild<QWidget*>("mRepoSummaryFrame") : nullptr;
    if (!summaryFrame) return;
    if (!light) {
        summaryFrame->setStyleSheet(QString());
        return;
    }
    QFile styleFile(":/retrogit.qss");
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text))
        summaryFrame->setStyleSheet(QString::fromUtf8(styleFile.readAll()));
}

MainWidget::~MainWidget()
{
#ifdef RSLINK_HAS_PLUGIN_HOSTS
    RetroShareLink::unregisterPluginHost(RETROGIT_LINK_HOST);
#endif
    delete mLink.data();

    if (rsEvents)
        rsEvents->unregisterEventsHandler(mEventHandlerId);

    // save settings
    processSettings(false);

    delete ui;
}

UserNotify *MainWidget::createUserNotify(QObject *parent)
{
    return new GitUserNotify(this, parent);
}

void MainWidget::showEvent(QShowEvent *event)
{
    MainPage::showEvent(event);

    // Load data once when the dialog is first shown
    if (!mInitialLoadDone)
    {
        mInitialLoadDone = true;
        updateDisplay();
    }
}

void MainWidget::processSettings(bool load)
{
  Settings->beginGroup("RetrGit");

  ui->treeWidget->processSettings(load);
  if (mGitWidget) mGitWidget->processSettings(load);

  if (load) {
    // load settings

    // state of splitter
    ui->splitter->restoreState(Settings->value("SplitterList").toByteArray());
    // Repository list | commit details: 50/50 unless the user resized it before
    if (!ui->leftSplitter->restoreState(Settings->value("LeftSplitter").toByteArray()))
        ui->leftSplitter->setSizes({1000, 1000});
    // Commit message | changed files
    if (!ui->detailsSplitter->restoreState(Settings->value("DetailsSplitter").toByteArray()))
        ui->detailsSplitter->setSizes({1000, 1000});

  } else {
    // save settings

    // state of splitter
    Settings->setValue("SplitterList", ui->splitter->saveState());
    Settings->setValue("LeftSplitter", ui->leftSplitter->saveState());
    Settings->setValue("DetailsSplitter", ui->detailsSplitter->saveState());
  }

  Settings->endGroup();
}

void MainWidget::createGroup()
{
    GitGroupDialog gitCreate(this);
    gitCreate.exec();
}

void MainWidget::loadGroupMeta()
{
    if (mGroupMetaLoadPending) {
        // A load is running and may have read data that just changed: reload once it ends.
        mGroupMetaReloadRequested = true;
        return;
    }
    mGroupMetaLoadPending = true;
    mGroupMetaReloadRequested = false;

  QPointer<MainWidget> self(this);
  RsThread::async([self]() {
    // Fetch group metadata from backend
    std::list<RsGxsGroupId> groupIds; // empty list = get all groups
    std::vector<RsGitGroup> groups;

    if (!rsGit || !rsGit->getGroups(groupIds, groups)) {
      std::cerr << "MainWidget::loadGroupMeta() Error getting groups from GXS"
                << std::endl;
      RsQThreadUtils::postToObject([self]() {
          if (!self) return;
          self->mGroupMetaLoadPending = false;
          self->mPendingOpenGroup.clear();
      }, qApp);
      // (no automatic retry on failure: the next backend event reloads)
      return;
    }

    // Convert to RsGroupMetaData for display
    std::list<RsGroupMetaData> groupMeta;
    std::map<QString, int> groupUnreadCounts;
    for (auto &group : groups) {
      groupMeta.push_back(group.mMeta);
      
      int unreadCount = 0;
      std::vector<RsGitUpdate> updates;
      if (rsGit && rsGit->getUpdates(group.mMeta.mGroupId, updates)) {
          for (const auto &update : updates) {
              if (update.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD) {
                  unreadCount++;
              }
          }
      }
      std::vector<RsGitPullRequest> pullRequests;
      if (rsGit && rsGit->getPullRequests(group.mMeta.mGroupId, pullRequests)) {
          for (const auto &pr : pullRequests)
              if (pr.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD) ++unreadCount;
      }
      groupUnreadCounts[QString::fromStdString(group.mMeta.mGroupId.toStdString())] = unreadCount;
    }

    // Update UI in main thread. The widget may have been destroyed meanwhile.
    RsQThreadUtils::postToObject(
        [self, groupMeta, groupUnreadCounts]() {
          if (!self) return;
          MainWidget *w = self.data();
          w->mGroupMetaLoadPending = false;
          if (w->mGroupMetaReloadRequested) QTimer::singleShot(0, w, [w]() { w->loadGroupMeta(); });
          if (groupMeta.size() > 0) {
            w->insertGroupsData(groupMeta);
            
            // Set unread count for each group item (this automatically sets it bold if unread > 0)
            for (const auto &meta : groupMeta) {
                QString groupIdStr = QString::fromStdString(meta.mGroupId.toStdString());
                QTreeWidgetItem *item = nullptr;
                QTreeWidgetItemIterator it(w->ui->treeWidget->treeWidget());
                while (*it) {
                    if (w->ui->treeWidget->itemId(*it) == groupIdStr) {
                        item = *it;
                        break;
                    }
                    ++it;
                }
                if (item) {
                    int unread = 0;
                    auto itUnread = groupUnreadCounts.find(groupIdStr);
                    if (itUnread != groupUnreadCounts.end()) {
                        unread = itUnread->second;
                    }
                    w->ui->treeWidget->setUnreadCount(item, unread);
                }
            }
          }
          w->openPendingRepository();
          if (!w->mGroupMetaReloadRequested) w->mPendingOpenGroup.clear(); // not in the complete list
        },
        qApp);
  });
}

void MainWidget::insertGroupsData(const std::list<RsGroupMetaData> &gitList)
{
    std::cerr << "MainWidget::insertGroupsData()";
    std::cerr << std::endl;
    
  std::list<RsGroupMetaData>::const_iterator it;

  QList<GroupItemInfo> activeList;
  std::multimap<uint32_t, GroupItemInfo> popMap;

  for (it = gitList.begin(); it != gitList.end(); ++it) {
    uint32_t flags = it->mSubscribeFlags;

    GroupItemInfo groupItemInfo;
    GroupMetaDataToGroupItemInfo(*it, groupItemInfo);

    bool add = false;
    if (mGroupSet == 0)
      add = true; // All

    if (IS_GROUP_ADMIN(flags)) {
      if (mGroupSet == 1 || mGroupSet == 0)
        add = true;
    } else if (IS_GROUP_SUBSCRIBED(flags)) {
      if (mGroupSet == 2 || mGroupSet == 0)
        add = true;
    } else {
      popMap.insert(std::make_pair(it->mPop, groupItemInfo));
    }

    if (add && (IS_GROUP_ADMIN(flags) || IS_GROUP_SUBSCRIBED(flags))) {
      activeList.push_back(groupItemInfo);
    }
  }

  // Determine how many top-popularity groups count as "popular".
  // At least 5, or 10% of the pool — whichever is larger.
  uint32_t popCount = 5;
  if (popMap.size() / 10 > popCount)
    popCount = popMap.size() / 10;

  uint32_t i = 0;
  uint32_t popLimit = 0;
  bool allPopular = true; // true when popMap fits entirely in popCount
  std::multimap<uint32_t, GroupItemInfo>::reverse_iterator rit;
  for (rit = popMap.rbegin(); rit != popMap.rend() && i < popCount; ++rit, ++i)
    ;
  if (rit != popMap.rend()) {
    // There are more items beyond the popular window.
    popLimit = rit->first;
    allPopular = false;
  }

  for (rit = popMap.rbegin(); rit != popMap.rend(); ++rit) {
    // An item is "popular" if it is within the top-popCount window,
    // i.e. its popularity is >= popLimit (or every item is popular).
    bool isPopular = allPopular || (rit->second.popularity >= (int)popLimit);
    if (!isPopular) {
      if (mGroupSet == 4 || mGroupSet == 0) // Other Repositories
        activeList.append(rit->second);
    } else {
      if (mGroupSet == 3 || mGroupSet == 0) // Popular Repositories
        activeList.append(rit->second);
    }
  }

  ui->treeWidget->fillGroupItems(mActiveGroupsItem, activeList);

  // A link waits for its repository to be listed.
  if (!mPendingLink.isEmpty())
    QTimer::singleShot(0, this, [this]() { applyPendingLink(); });
}

void MainWidget::selectGroupSet(int index)
{
  mGroupSet = index;
  updateDisplay();
}

void MainWidget::GroupMetaDataToGroupItemInfo(const RsGroupMetaData &groupInfo,GroupItemInfo &groupItemInfo)
{
  groupItemInfo.id = QString::fromStdString(groupInfo.mGroupId.toStdString());
  groupItemInfo.name = QString::fromUtf8(groupInfo.mGroupName.c_str());
  //groupItemInfo.description = QString(); // description not in RsGroupMetaData
  groupItemInfo.popularity = groupInfo.mPop;
  groupItemInfo.lastpost = DateTime::DateTimeFromTime_t(groupInfo.mLastPost);
  groupItemInfo.subscribeFlags = groupInfo.mSubscribeFlags;

  groupItemInfo.icon = GxsIdDetails::makeDefaultGroupIcon(groupInfo.mGroupId, IMAGE_GIT, GxsIdDetails::ORIGINAL);
}

void MainWidget::updateDisplay()
{
    // Load all group metadata
    loadGroupMeta();
}

void MainWidget::handleEvent_main_thread(std::shared_ptr<const RsEvent> event)
{
    const RsGitEvent *e = dynamic_cast<const RsGitEvent *>(event.get());

    if (!e)
    return;

    if (e->mGitEventCode == RsGitEventCode::CLONE_STATUS_CHANGED) {
        if (e->mCloneSuccess) {
            mPendingLinkChange = true;
            scheduleEventProcessing();
        }
        // Progress must be shown immediately.
        if (mGitWidget) mGitWidget->handleGitEvent(e);
        if (mPushesWidget) mPushesWidget->handleGitEvent(e);
        return;
    }

    const bool selected = !e->mGitGroupId.isNull() &&
        e->mGitGroupId == RsGxsGroupId(getSelectedGroupId().toStdString());

    // Other plugins don't need to know which messages were read
    if (e->mGitEventCode != RsGitEventCode::READ_STATUS_CHANGED) mPendingLinkChange = true;

    switch (e->mGitEventCode) {
        case RsGitEventCode::NEW_GIT:
        case RsGitEventCode::GIT_UPDATED:
            mPendingGroupReload = true;
            if (selected) mPendingRepoRefresh = true;
            break;
        case RsGitEventCode::SUBSCRIBE_STATUS_CHANGED:
            mPendingGroupReload = true;
            mPendingSelectionRefresh = true;
            break;
        case RsGitEventCode::NEW_POST:
            mPendingGroupReload = true;
            mPendingPullRequestRefresh = true;
            if (!e->mGitGroupId.isNull()) mPendingNewPostGroups.insert(e->mGitGroupId);
            if (selected) mPendingRepoRefresh = true;
            break;
        case RsGitEventCode::READ_STATUS_CHANGED:
        case RsGitEventCode::POST_UPDATED:
            mPendingGroupReload = true;
            mPendingPullRequestRefresh = true;
            if (selected) mPendingRepoRefresh = true;
            break;
        default:
            break;
    }
    scheduleEventProcessing();
}

void MainWidget::scheduleEventProcessing()
{
    if (mEventTimer && !mEventTimer->isActive()) mEventTimer->start();
}

void MainWidget::processPendingEvents()
{
    // Never rebuild widgets while a modal operation (hashing, dialogs started
    // from a row button, ...) is running further up the stack.
    if (mModalDepth > 0 || QApplication::activeModalWidget() || QApplication::activePopupWidget()) {
        scheduleEventProcessing();
        return;
    }
    const bool reloadGroups = mPendingGroupReload;
    const bool refreshRepo = mPendingRepoRefresh;
    const bool refreshSelection = mPendingSelectionRefresh;
    const bool refreshPullRequests = mPendingPullRequestRefresh;
    const std::set<RsGxsGroupId> newPosts = mPendingNewPostGroups;
    mPendingGroupReload = mPendingRepoRefresh = mPendingSelectionRefresh = mPendingPullRequestRefresh = false;
    mPendingNewPostGroups.clear();
    if (mPendingLinkChange && mLink) emit mLink->changed();
    mPendingLinkChange = false;

    if (reloadGroups) loadGroupMeta();
    if (refreshSelection) onTreeSelectionChanged();
    else if (refreshRepo) refreshCurrentRepo();

    if (refreshPullRequests) {
        for (int i = 3; i < ui->rightPaneTabWidget->count(); ++i) {
            if (PullRequestsWidget *prWidget = qobject_cast<PullRequestsWidget*>(ui->rightPaneTabWidget->widget(i)))
                prWidget->refresh();
            if (PullRequestDetailsWidget *prdWidget = qobject_cast<PullRequestDetailsWidget*>(ui->rightPaneTabWidget->widget(i)))
                prdWidget->refresh();
        }
    }

    for (const auto &groupId : newPosts) checkNewPostNotices(groupId);
}

void MainWidget::showNotice(const QString &title, const QString &text, NoticeKind kind, const QString &pullGroupId)
{
    // A bar above the tabs instead of a popup: never interrupts, newer notices replace older ones.
    static const char *styles[] = {
        "QFrame#noticeFrame { background: #eaf2fb; border: 1px solid #a9c8ec; border-radius: 4px; }",
        "QFrame#noticeFrame { background: #e9f7ef; border: 1px solid #a3d9b8; border-radius: 4px; }",
        "QFrame#noticeFrame { background: #fdecea; border: 1px solid #f1b0a9; border-radius: 4px; }"
    };
    ui->noticeFrame->setStyleSheet(styles[kind]);
    mNoticeKind = kind;
    ui->noticeTextLabel->setText(QString("<b>%1</b>&nbsp;&nbsp;%2")
                                     .arg(title.toHtmlEscaped(), text.toHtmlEscaped().replace("\n", "<br/>")));
    mNoticePullGroupId = pullGroupId;
    ui->noticeActionButton->setVisible(!pullGroupId.isEmpty());
    ui->noticeFrame->show();

    // Errors stay until dismissed; everything else goes away by itself.
    if (kind == NoticeError) mNoticeTimer->stop();
    else mNoticeTimer->start(20000);
}

void MainWidget::hideNotice()
{
    mNoticeTimer->stop();
    mNoticePullGroupId.clear();
    ui->noticeFrame->hide();
}

void MainWidget::clearErrorNotice()
{
    if (mNoticeKind == NoticeError && ui->noticeFrame->isVisible())
        hideNotice();
}


void MainWidget::onNoticeActionClicked()
{
    const QString groupId = mNoticePullGroupId;
    hideNotice();
    if (groupId.isEmpty() || !mGitWidget) return;
    if (mGitWidget->groupId() != groupId)
        selectRepository(groupId); // show that repository first
    // Let the selection reach the Working Directory tab, then pull there.
    QPointer<GitWidget> git(mGitWidget);
    QTimer::singleShot(0, this, [git, groupId]() {
        if (git && git->groupId() == groupId) git->pull();
    });
}

void MainWidget::checkNewPostNotices(const RsGxsGroupId &groupId)
{
    if (!rsGit || groupId.isNull()) return;

    // Check if we are a subscriber and notify about new changes to sync
    bool isAdmin = false;
    std::vector<RsGitGroup> groups;
    if (rsGit->getGroups({groupId}, groups) && !groups.empty())
        isAdmin = IS_GROUP_ADMIN(groups[0].mMeta.mSubscribeFlags);

    // Check if any open/unprocessed pull request has been merged or closed
    QStringList prNotices;
    std::vector<RsGitPullRequest> pullRequests;
    if (rsGit->getPullRequests(groupId, pullRequests)) {
        const std::string bareRepoPath = GitManager::getBareRepoPath(groupId.toStdString());
        for (auto &pr : pullRequests) {
            if (!(pr.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_UNPROCESSED)) continue;
            const QString prTitle = QString::fromStdString(pr.mTitle);
            if (pr.mStatus == 2 || (pr.mStatus == 0 && GitManager::isBranchMerged(bareRepoPath, pr.sourceRef(), pr.mTargetBranch))) {
                uint32_t token;
                rsGit->setMessageProcessedStatus(token, RsGxsGrpMsgIdPair(groupId, pr.mMeta.mMsgId), true);
                prNotices << tr("Pull request '%1' has been merged into branch '%2'!").arg(prTitle).arg(QString::fromStdString(pr.mTargetBranch));
            } else if (pr.mStatus == 1) {
                uint32_t token;
                rsGit->setMessageProcessedStatus(token, RsGxsGrpMsgIdPair(groupId, pr.mMeta.mMsgId), true);
                prNotices << tr("Pull request '%1' has been closed!").arg(prTitle);
            }
        }
    }
    if (!prNotices.isEmpty()) {
        showNotice(tr("Pull Requests Updated"), prNotices.join("\n"), NoticeSuccess);
        return;
    }
    if (isAdmin || groups.empty()) return;

    // Only for repositories cloned into a working folder: there is nothing to pull otherwise.
    bool hasUndownloaded = false;
    const QString localPath = QDir::cleanPath(loadRepoLocalPath(QString::fromStdString(groupId.toStdString())).trimmed());
    if (!localPath.isEmpty() && QDir(localPath).exists() && GitManager::isValidRepository(localPath.toStdString())) {
        std::vector<RsGitUpdate> updates;
        if (rsGit->getUpdates(groupId, updates)) {
            std::set<std::string> published;
            for (const auto &update : updates)
                for (const auto &pair : update.mRefUpdates) published.insert(pair.second);
            // Look the published commits up directly instead of walking the whole history.
            hasUndownloaded = GitManager::filterExistingCommits(localPath.toStdString(), published).size() != published.size();
        }
    }

    if (hasUndownloaded) {
        const QString repoName = QString::fromUtf8(groups[0].mGroupName.c_str());
        showNotice(tr("New Updates Available"),
            tr("'%1' has new commits published by the owner.").arg(repoName),
            NoticeInfo, QString::fromStdString(groupId.toStdString()));
    }
}

void MainWidget::groupListCustomPopupMenu(QPoint /*point*/)
{
    if (!ui->treeWidget || !ui->treeWidget->treeWidget())
        return;
    QTreeWidgetItem *item = ui->treeWidget->treeWidget()->currentItem();
    if (!item)
        return;

    QString groupId = ui->treeWidget->itemId(item);
    if (groupId.isEmpty())
        return;

    int subscribeFlags = item->data(GTW_COLUMN_DATA, Qt::UserRole + 3).toInt();

    QMenu contextMnu(this);
    QAction *action;

    if (!IS_GROUP_ADMIN(subscribeFlags)) {
        if (IS_GROUP_SUBSCRIBED(subscribeFlags)) {
            action = contextMnu.addAction(QIcon(), tr("Unsubscribe"), this, SLOT(unsubscribeFromGroup()));
            action->setEnabled(!groupId.isEmpty());
        } else {
            action = contextMnu.addAction(QIcon(), tr("Subscribe"), this, SLOT(subscribeToGroup()));
            action->setEnabled(!groupId.isEmpty());
        }
    }

    contextMnu.addSeparator();

    action = contextMnu.addAction(QIcon(":/images/info.png"), tr("Show Group Details"), this, SLOT(showGroupDetails()));
    action->setEnabled(!groupId.isEmpty());

    action = contextMnu.addAction(QIcon(":/images/edit.png"), tr("Edit Group Details"), this, SLOT(editGroupDetails()));
    action->setEnabled(!groupId.isEmpty() && IS_GROUP_ADMIN(subscribeFlags));

    if (IS_GROUP_SUBSCRIBED(subscribeFlags)) {
        int unreadCount = 0;
        std::vector<RsGitUpdate> updates;
        if (rsGit && rsGit->getUpdates(RsGxsGroupId(groupId.toStdString()), updates)) {
            for (const auto &update : updates) {
                if (update.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD) {
                    unreadCount++;
                }
            }
        }
        std::vector<RsGitPullRequest> prs;
        if (rsGit && rsGit->getPullRequests(RsGxsGroupId(groupId.toStdString()), prs)) {
            for (const auto &pr : prs)
                if (pr.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD) ++unreadCount;
        }
        if (unreadCount > 0) {
            contextMnu.addSeparator();
            // markRepositoryAsRead() is a normal method, not a slot: SLOT() would silently not connect.
            action = contextMnu.addAction(tr("Mark Repository as Read"), this, &MainWidget::markRepositoryAsRead);
            action->setEnabled(true);
        }
    }

    contextMnu.addSeparator();
    action = contextMnu.addAction(QIcon(), tr("Copy RetroShare Link"));
    connect(action, &QAction::triggered, this, [this, groupId]() { copyRetroGitLink(groupId, QString()); });

    contextMnu.exec(QCursor::pos());
}

void MainWidget::markRepositoryAsRead()
{
    if (!ui->treeWidget || !ui->treeWidget->treeWidget())
        return;
    QTreeWidgetItem *item = ui->treeWidget->treeWidget()->currentItem();
    if (!item)
        return;

    QString groupId = ui->treeWidget->itemId(item);
    if (groupId.isEmpty() || !rsGit)
        return;

    // Non-blocking requests; the backend reports the result once per group,
    // which refreshes the views.
    const RsGxsGroupId gid(groupId.toStdString());
    std::vector<RsGitUpdate> updates;
    if (rsGit->getUpdates(gid, updates)) {
        for (const auto &update : updates) {
            if (update.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD) {
                uint32_t token;
                rsGit->setMessageReadStatus(token, RsGxsGrpMsgIdPair(gid, update.mMeta.mMsgId), true);
            }
        }
    }

    std::vector<RsGitPullRequest> pullRequests;
    if (rsGit->getPullRequests(gid, pullRequests)) {
        for (const auto &pr : pullRequests) {
            if (pr.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_GUI_UNREAD) {
                uint32_t token;
                rsGit->setMessageReadStatus(token, RsGxsGrpMsgIdPair(gid, pr.mMeta.mMsgId), true);
            }
        }
    }
}

// onCommitReadStatusToggled is handled locally by GitWidget.

void MainWidget::showGroupDetails()
{
    if (!ui->treeWidget || !ui->treeWidget->treeWidget())
        return;
    QTreeWidgetItem *item = ui->treeWidget->treeWidget()->currentItem();
    if (!item)
        return;

    QString groupId = ui->treeWidget->itemId(item);
    if (groupId.isEmpty())
        return;

    GitGroupDialog dialog(GxsGroupDialog::MODE_SHOW,RsGxsGroupId(groupId.toStdString()), this);
    dialog.exec();
}

void MainWidget::editGroupDetails()
{
    if (!ui->treeWidget || !ui->treeWidget->treeWidget())
        return;
    QTreeWidgetItem *item = ui->treeWidget->treeWidget()->currentItem();
    if (!item)
    return;

    QString groupId = ui->treeWidget->itemId(item);
    if (groupId.isEmpty())
    return;

    GitGroupDialog dialog(GxsGroupDialog::MODE_EDIT,RsGxsGroupId(groupId.toStdString()), this);
    dialog.exec();
}

void MainWidget::subscribeToGroup()
{
    if (!ui->treeWidget || !ui->treeWidget->treeWidget())
        return;
    QTreeWidgetItem *item = ui->treeWidget->treeWidget()->currentItem();
    if (!item)
        return;

    QString groupId = ui->treeWidget->itemId(item);
    if (groupId.isEmpty())
        return;

    if (rsGit) {
        if (rsGit->subscribe(RsGxsGroupId(groupId.toStdString()), true)) {
            updateDisplay();
            onTreeSelectionChanged();
        }
    }
}

void MainWidget::unsubscribeFromGroup()
{
    if (!ui->treeWidget || !ui->treeWidget->treeWidget())
        return;
    QTreeWidgetItem *item = ui->treeWidget->treeWidget()->currentItem();
    if (!item)
        return;

    QString groupId = ui->treeWidget->itemId(item);
    if (groupId.isEmpty())
        return;

    if (rsGit) {
        if (rsGit->subscribe(RsGxsGroupId(groupId.toStdString()), false)) {
            updateDisplay();
            onTreeSelectionChanged();
        }
    }
}

void MainWidget::saveRepoLocalPath(const QString &groupId, const QString &path)
{
    Settings->beginGroup("RetroGit_WorkingDirs");
    Settings->setValue(groupId, path);
    Settings->endGroup();
}

QString MainWidget::loadRepoLocalPath(const QString &groupId)
{
    Settings->beginGroup("RetroGit_WorkingDirs");
    QString path = Settings->value(groupId).toString();
    Settings->endGroup();
    return path;
}

void MainWidget::onTreeSelectionChanged()
{
    if (mCommitDetailsWidget) {
        mCommitDetailsWidget->hide();
    }

    while (ui->rightPaneTabWidget->count() > 3) {
        QWidget *tab = ui->rightPaneTabWidget->widget(3);
        ui->rightPaneTabWidget->removeTab(3);
        tab->deleteLater(); // a slot of this tab may still be running
    }

    QString groupId = getSelectedGroupId();
    // CodeWidget::refresh() also refreshes the GitWidget: refresh it only once.
    if (mGitWidget) mGitWidget->setGroupId(groupId, !mCodeWidget);
    if (mCodeWidget) mCodeWidget->setGroupId(groupId);
    if (mPushesWidget) mPushesWidget->setGroupId(groupId);
}

void MainWidget::triggerTreeSelectionChanged()
{
    onTreeSelectionChanged();
}

QString MainWidget::getSelectedGroupId() const
{
    if (!ui->treeWidget || !ui->treeWidget->treeWidget()) return QString();
    QTreeWidgetItem *item = ui->treeWidget->treeWidget()->currentItem();
    if (!item) return QString();
    return ui->treeWidget->itemId(item);
}

QString MainWidget::getLocalPath() const
{
    if (mGitWidget) {
        return mGitWidget->getLocalPath();
    }
    return QString();
}

void MainWidget::refreshGitWidget()
{
    if (mGitWidget) mGitWidget->refresh();
}

void MainWidget::refreshCodeWidget()
{
    if (mCodeWidget) mCodeWidget->refresh();
}

void MainWidget::hideCommitDetails()
{
    if (mCommitDetailsWidget) {
        mCommitDetailsWidget->hide();
    }
}

void MainWidget::logCloneAttempt(const QString &groupId, const QString &repoName, const QString &ownerId, const QString &localPath)
{
    PushesWidget::CloneRecord rec;
    rec.repoId = groupId;
    rec.repoName = repoName;
    rec.ownerId = ownerId;
    rec.status = tr("Clone requested. Collecting the published packs...");
    rec.time = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss");

    // Everything published is already in RetroGit's local copy (e.g. from a
    // downloaded pack): clone from it directly instead of waiting for packs.
    const std::string cached = GitManager::getBareRepoPath(groupId.toStdString());
    std::set<std::string> published;
    std::vector<RsGitUpdate> updates;
    if (rsGit && rsGit->getUpdates(RsGxsGroupId(groupId.toStdString()), updates))
        for (const auto &update : updates)
            for (const auto &ref : update.mRefUpdates) published.insert(ref.second);
    std::map<std::string, std::string> cachedRefs;
    if (!published.empty() && GitManager::getPublishableRefs(cached, cachedRefs) && !cachedRefs.empty() &&
        GitManager::filterExistingCommits(cached, published).size() == published.size()) {
        rec.status = tr("Cloning from the local copy...");
        if (mPushesWidget) {
            mPushesWidget->addCloneRecord(rec);
            ui->rightPaneTabWidget->setCurrentWidget(mPushesWidget);
        }
        QPointer<MainWidget> self(this);
        const std::string target = localPath.toStdString();
        runWithProgress(tr("Cloning repository..."),
            [cached, target](RetroGitProgress &, QString &failure) {
                if (!GitManager::cloneRepository(cached, target)) {
                    failure = QObject::tr("Could not write the working folder. Choose an empty folder and retry.");
                    return false;
                }
                return true;
            },
            [self, groupId](bool ok, const QString &failure) {
                if (!self) return;
                if (self->mPushesWidget) {
                    for (auto &record : self->mPushesWidget->getCloneHistory())
                        if (record.repoId == groupId && !record.complete) {
                            record.status = ok ? tr("Clone completed successfully!") : (failure.isEmpty() ? tr("Clone canceled.") : failure);
                            record.complete = ok;
                            break;
                        }
                    self->mPushesWidget->updateClonesTable();
                }
                if (ok) {
                    self->updateDisplay();
                    self->triggerTreeSelectionChanged();
                } else if (!failure.isEmpty()) {
                    QMessageBox::critical(self, tr("Clone Failed"), failure);
                }
            });
        return;
    }

    if (mPushesWidget) {
        mPushesWidget->addCloneRecord(rec);
        ui->rightPaneTabWidget->setCurrentWidget(mPushesWidget);
    }

    // Repository data only comes from the owner's signed GXS updates and the
    // packs they reference; there is no direct connection to the owner.
    const bool success = rsGit->requestOfflineClone(RsGxsGroupId(groupId.toStdString()), localPath.toStdString());

    if (!success) {
        if (mPushesWidget && !mPushesWidget->getCloneHistory().empty()) {
            mPushesWidget->getCloneHistory()[0].status = tr("Failed to start the clone.");
            mPushesWidget->updateClonesTable();
        }
        QMessageBox::critical(this, tr("Clone Failed"), tr("Could not start the clone. A clone of this repository may already be running."));
    }
}

void MainWidget::logPullAttempt(const QString &groupId, const QString &repoName, const QString &ownerId, const QString &localPath)
{
    if (!rsGit) return;
    const std::string cached = GitManager::getBareRepoPath(groupId.toStdString());
    std::vector<RsGitGroup> groups;
    bool owner = rsGit->getGroups({RsGxsGroupId(groupId.toStdString())}, groups) && !groups.empty() &&
        IS_GROUP_ADMIN(groups.front().mMeta.mSubscribeFlags);
    bool available = false;
    std::vector<RsGitUpdate> updates;
    if (rsGit->getUpdates(RsGxsGroupId(groupId.toStdString()), updates) && !updates.empty()) {
        std::set<std::string> published;
        for (const auto &update : updates) for (const auto &ref : update.mRefUpdates) published.insert(ref.second);
        available = GitManager::filterExistingCommits(cached, published).size() == published.size();
    }
    if (owner || available) {
        std::string error;
        if (GitManager::pullRepository(localPath.toStdString(), cached, &error)) {
            refreshCurrentRepo();
            showNotice(tr("Working Folder Updated"), tr("The current branch is up to date with the locally stored repository."), NoticeSuccess);
        } else QMessageBox::warning(this, tr("Working Folder Not Updated"), QString::fromStdString(error));
        return;
    }
    PushesWidget::CloneRecord rec;
    rec.repoId = groupId;
    rec.repoName = repoName;
    rec.ownerId = ownerId;
    rec.status = tr("Pull requested. Collecting the published packs...");
    rec.time = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss");

    if (mPushesWidget) {
        mPushesWidget->addCloneRecord(rec);
        ui->rightPaneTabWidget->setCurrentWidget(mPushesWidget);
    }

    const bool success = rsGit->requestOfflinePull(RsGxsGroupId(groupId.toStdString()), localPath.toStdString());

    if (!success) {
        if (mPushesWidget && !mPushesWidget->getCloneHistory().empty()) {
            mPushesWidget->getCloneHistory()[0].status = tr("Failed to start the pull.");
            mPushesWidget->updateClonesTable();
        }
        QMessageBox::critical(this, tr("Pull Failed"), tr("Could not start the pull. A pull of this repository may already be running."));
    }
}

QString MainWidget::newTempPackPath(const QString &groupId)
{
    const QString tempDir = QDir::cleanPath(QString::fromStdString(RsAccounts::AccountDirectory()) + "/retrogit_temp/" + groupId);
    QDir().mkpath(tempDir);
    return tempDir + "/pack_" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".pack";
}

bool MainWidget::preparePackAttachment(const QString &groupId, const std::string &packfileData, RsGxsFile &attachment)
{
    const QString tempFilePath = newTempPackPath(groupId);
    QFile file(tempFilePath);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::critical(this, tr("Push Failed"), tr("Failed to write temporary packfile to disk."));
        return false;
    }
    if (file.write(packfileData.data(), packfileData.size()) != static_cast<qint64>(packfileData.size())) {
        file.close();
        QFile::remove(tempFilePath);
        QMessageBox::critical(this, tr("Transfer Failed"), tr("Could not write the complete packfile."));
        return false;
    }
    file.close();
    return hashPackFile(tempFilePath, attachment);
}

bool MainWidget::hashPackFile(const QString &tempFilePath, RsGxsFile &attachment)
{
    if (!rsFiles) {
        QFile::remove(tempFilePath);
        QMessageBox::critical(this, tr("Push Failed"), tr("RetroShare file transfer service is not available."));
        return false;
    }
    TransferRequestFlags flags = RS_FILE_REQ_ANONYMOUS_ROUTING;
    rsFiles->ExtraFileHash(tempFilePath.toStdString(), RETROGIT_PACK_SHARE_PERIOD, flags);

    FileInfo fi;
    // 60 s plus one second per MiB: large repositories take a while to hash,
    // especially while the file-transfer service is busy.
    const qint64 sizeMiB = QFileInfo(tempFilePath).size() / (1024 * 1024);
    const int retries = 1200 + static_cast<int>(qMin<qint64>(sizeMiB, 20000)) * 20;
    bool hashOk = false;

    QProgressDialog progress(tr("Hashing packfile..."), tr("Cancel"), 0, retries, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.show();

    // Wait without blocking the GUI thread. Backend events received
    // meanwhile are deferred until this operation is over.
    ++mModalDepth;
    QEventLoop wait;
    for (int i = 0; i < retries; ++i) {
        progress.setValue(i);
        if (progress.wasCanceled()) {
            break;
        }
        if (rsFiles->ExtraFileStatus(tempFilePath.toStdString(), fi)) {
            hashOk = true;
            break;
        }
        QTimer::singleShot(50, &wait, &QEventLoop::quit);
        wait.exec(QEventLoop::ExcludeUserInputEvents);
    }
    --mModalDepth;
    progress.setValue(retries);

    if (!hashOk) {
        QFile::remove(tempFilePath);
        QMessageBox::critical(this, tr("Packfile Hashing Failed"), tr("Hashing the packfile timed out or was canceled. The operation was not published. Please try again."));
        return false;
    }

    attachment.mName = fi.fname;
    attachment.mSize = fi.size;
    attachment.mHash = fi.hash;
    return true;
}

void MainWidget::publishPackFile(const QString &groupId, const QString &packPath, uint64_t size, RsGitUpdate &update)
{
    if (size <= RETROGIT_MAX_INLINE_PACK) {
        // Small packs travel inside the GXS message itself.
        QFile file(packPath);
        if (size > 0) {
            if (!file.open(QIODevice::ReadOnly)) {
                QMessageBox::critical(this, tr("Push Failed"), tr("Could not read the temporary packfile."));
                return;
            }
            const QByteArray data = file.readAll();
            file.close();
            update.mPackfileData.assign(data.constData(), static_cast<size_t>(data.size()));
        }
        QFile::remove(packPath);
        uint32_t token;
        if (rsGit && rsGit->publishGitUpdate(token, update))
            showNotice(tr("Push Successful"), tr("Local commits published to GXS network!"), NoticeSuccess);
        else
            QMessageBox::critical(this, tr("Push Failed"), tr("The repository update could not be queued for publication."));
        return;
    }
    RsGxsFile attachment;
    if (!hashPackFile(packPath, attachment)) return;
    update.mFiles.push_back(attachment);
    uint32_t token;
    if (rsGit && rsGit->publishGitUpdate(token, update))
        showNotice(tr("Push Queued"), tr("Repository update queued for publication."), NoticeInfo);
    (void)groupId;
}

void MainWidget::runWithProgress(const QString &title,
                                 std::function<bool(RetroGitProgress &progress, QString &error)> work,
                                 std::function<void(bool ok, const QString &error)> done)
{
    auto progress = std::make_shared<RetroGitProgress>();
    QPointer<QProgressDialog> dialog = new QProgressDialog(title, tr("Cancel"), 0, 0, this);
    dialog->setWindowTitle(tr("RetroGit"));
    dialog->setWindowModality(Qt::WindowModal);
    dialog->setMinimumDuration(0);
    dialog->setAutoClose(false);
    dialog->setAutoReset(false);
    dialog->setMinimumWidth(420);
    connect(dialog.data(), &QProgressDialog::canceled, this, [progress]() { progress->canceled = true; });

    // The dialog polls the shared progress: the worker never touches widgets.
    QTimer *timer = new QTimer(dialog);
    connect(timer, &QTimer::timeout, dialog.data(), [progress, dialog, title]() {
        if (!dialog) return;
        std::string stage;
        {
            std::lock_guard<std::mutex> lock(progress->mutex);
            stage = progress->stage;
        }
        const uint64_t total = progress->total;
        const uint64_t current = progress->current;
        QString text = title;
        if (!stage.empty()) text += "\n" + QCoreApplication::translate("RetroGit", stage.c_str());
        if (total > 0) {
            text += QString(" (%1 / %2)").arg(current).arg(total);
            dialog->setRange(0, 100);
            dialog->setValue(static_cast<int>(qMin<uint64_t>(current, total) * 100 / total));
        } else {
            dialog->setRange(0, 0); // busy indicator
        }
        dialog->setLabelText(text);
    });
    timer->start(200);
    dialog->show();

    RsThread::async([progress, work, done, dialog]() {
        QString error;
        bool ok = false;
        try {
            ok = work(*progress, error);
        } catch (const std::exception &e) {
            error = QString::fromStdString(e.what());
        } catch (...) {
            error = QObject::tr("Unexpected error.");
        }
        if (progress->canceled) {
            ok = false;
            error.clear();
        }
        RsQThreadUtils::postToObject([done, dialog, ok, error]() {
            if (dialog) {
                dialog->close();
                dialog->deleteLater();
            }
            done(ok, error);
        }, qApp);
    });
}

void MainWidget::hashAndPublishPackfile(const QString &groupId, const std::string &packfileData, RsGitUpdate &update)
{
    RsGxsFile attachment;
    if (!preparePackAttachment(groupId, packfileData, attachment)) return;
    update.mFiles.push_back(attachment);
    uint32_t token;
    if (rsGit && rsGit->publishGitUpdate(token, update))
        showNotice(tr("Push Queued"), tr("Repository update queued for publication."), NoticeInfo);
}

bool MainWidget::publishPullRequestWithPack(RsGitPullRequest &pr, const std::string &pack)
{
    if (retroGitDebugEnabled()) std::cerr << "RetroGit PR DEBUG: pack size=" << pack.size() << std::endl;
    if (pr.mDescription.size() > RETROGIT_MAX_DESCRIPTION) {
        QMessageBox::warning(this, tr("Create Pull Request"),
            tr("The description is too long (maximum %1 characters).").arg(RETROGIT_MAX_DESCRIPTION));
        return false;
    }
    if (pack.size() + pr.mDescription.size() + pr.mTitle.size() <= RETROGIT_MAX_INLINE_PACK) pr.mPackfileData = pack;
    else {
        RsGxsFile attachment;
        if (!preparePackAttachment(QString::fromStdString(pr.mMeta.mGroupId.toStdString()), pack, attachment)) { if (retroGitDebugEnabled()) std::cerr << "RetroGit PR DEBUG: attachment preparation failed" << std::endl; return false; }
        pr.mFiles.push_back(attachment);
    }
    uint32_t token;
    const bool ok = rsGit && rsGit->publishPullRequest(token, pr);
    if (retroGitDebugEnabled()) std::cerr << "RetroGit PR DEBUG: publishPullRequest=" << (ok ? "true" : "false") << std::endl;
    return ok;
}

void MainWidget::refreshCurrentRepo()
{
    // CodeWidget::refresh() also refreshes the GitWidget (it owns the branch selection).
    if (mCodeWidget) mCodeWidget->refresh();
    else if (mGitWidget) mGitWidget->refresh();
    if (mPushesWidget) mPushesWidget->refresh();
}

namespace {
// Beyond this many files the list is truncated: QTreeWidget becomes slow and
// nobody reads it anyway.
const int MAX_CHANGED_FILES_SHOWN = 2000;
}

void MainWidget::fillChangedFilesTree(const std::vector<ChangedFileEntry> &entries, bool prefixStatus)
{
    mChangedFilesTree->setUpdatesEnabled(false);
    mChangedFilesTree->clear();
    // Folder items by full path: O(1) lookup instead of scanning siblings.
    QHash<QString, QTreeWidgetItem*> folders;
    const QIcon dirIcon = style()->standardIcon(QStyle::SP_DirIcon);
    const QIcon fileIcon = style()->standardIcon(QStyle::SP_FileIcon);
    const QIcon addedIcon(":/images/file-added-16_.png");
    const QIcon modifiedIcon(":/images/file-diff-2.png");
    int shown = 0;
    for (const ChangedFileEntry &entry : entries) {
        if (shown++ >= MAX_CHANGED_FILES_SHOWN) break;
        QString normalizedPath = entry.path;
        normalizedPath.replace('\\', '/');
        // An untracked folder is reported once, as "folder/".
        const bool isFolderEntry = normalizedPath.endsWith('/');
        while (normalizedPath.endsWith('/')) normalizedPath.chop(1);
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        const QStringList parts = normalizedPath.split('/', Qt::SkipEmptyParts);
#else
        const QStringList parts = normalizedPath.split('/', QString::SkipEmptyParts);
#endif
        if (parts.isEmpty()) continue;

        QTreeWidgetItem *parentItem = nullptr;
        QString folderPath;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            folderPath += parts[i] + '/';
            QTreeWidgetItem *&folder = folders[folderPath];
            if (!folder) {
                folder = new QTreeWidgetItem();
                folder->setText(0, parts[i]);
                folder->setData(0, Qt::UserRole + 1, parts[i]);
                folder->setIcon(0, dirIcon);
                if (parentItem) parentItem->addChild(folder);
                else mChangedFilesTree->addTopLevelItem(folder);
            }
            parentItem = folder;
        }

        QTreeWidgetItem *item = new QTreeWidgetItem();
        const QString name = parts.last() + (isFolderEntry ? "/" : "");
        item->setText(0, prefixStatus ? QString("%1 %2").arg(entry.status).arg(name) : name);
        item->setData(0, Qt::UserRole + 1, parts.last());
        if (!entry.color.isEmpty()) item->setForeground(0, QBrush(QColor(entry.color)));
        if (isFolderEntry) {
            item->setIcon(0, dirIcon);
            item->setToolTip(0, tr("Untracked folder: its files are not listed. Add it to .gitignore if it holds build output."));
        } else {
            if (entry.status == '+' || entry.status == '?') item->setIcon(0, addedIcon);
            else if (entry.status == '~') item->setIcon(0, modifiedIcon);
            else item->setIcon(0, fileIcon);
            item->setData(0, Qt::UserRole, entry.path);
        }
        if (parentItem) parentItem->addChild(item);
        else mChangedFilesTree->addTopLevelItem(item);
    }
    if (static_cast<int>(entries.size()) > MAX_CHANGED_FILES_SHOWN) {
        QTreeWidgetItem *more = new QTreeWidgetItem();
        more->setText(0, tr("... and %1 more files").arg(static_cast<int>(entries.size()) - MAX_CHANGED_FILES_SHOWN));
        more->setFlags(Qt::ItemIsEnabled);
        mChangedFilesTree->addTopLevelItem(more);
    }
    // Expanding thousands of folders is slow: only expand small lists.
    if (entries.size() <= 300) mChangedFilesTree->expandAll();
    mChangedFilesTree->setUpdatesEnabled(true);
}

void MainWidget::openRepository(const QString &groupId, const QString &commitHash)
{
    mPendingOpenGroup = groupId;
    mPendingOpenCommit = commitHash;
    if (openPendingRepository()) return;
    // The list is not loaded yet, or its filter leaves the repository out.
    // loadGroupMeta() tries again when the list is complete.
    if (ui->comboBox->currentIndex() != 0) ui->comboBox->setCurrentIndex(0);
    else updateDisplay();
}

// GroupTreeWidget::activateId() only finds items below a category, and RetroGit has none.
bool MainWidget::selectRepository(const QString &groupId)
{
    QTreeWidgetItemIterator it(ui->treeWidget->treeWidget());
    while (*it) {
        if (ui->treeWidget->itemId(*it) == groupId) {
            ui->treeWidget->treeWidget()->setCurrentItem(*it);
            return true;
        }
        ++it;
    }
    return false;
}

bool MainWidget::openPendingRepository()
{
    if (mPendingOpenGroup.isEmpty()) return false;
    if (getSelectedGroupId() != mPendingOpenGroup && !selectRepository(mPendingOpenGroup))
        return false;
    const QString groupId = mPendingOpenGroup;
    const QString commitHash = mPendingOpenCommit;
    mPendingOpenGroup.clear();
    mPendingOpenCommit.clear();
    if (commitHash.isEmpty()) return true;

    const std::string hash = commitHash.toStdString();
    if (!GitManager::hasCommit(getLocalPath().toStdString(), hash) &&
        !GitManager::hasCommit(GitManager::getBareRepoPath(groupId.toStdString()), hash)) {
        showNotice(tr("Commit not found"), tr("The repository does not contain commit %1.").arg(commitHash.left(8)));
        return true;
    }
    showCommitDetails(commitHash, getLocalPath());
    showDiffForCommit(commitHash);
    return true;
}

// Links to the issues that the commit message mentions. Empty without BugShare.
void MainWidget::showIssuesOfCommit(const QString &message)
{
    QStringList links;
    // The usual blue can't be read in dark styles
    const QString color = palette().color(QPalette::WindowText).name();
    for (const QVariant &value : RetroGitLink::issuesIn(getSelectedGroupId(), message)) {
        const QVariantMap issue = value.toMap();
        const QString key = issue.value("key").toString().toHtmlEscaped();
        // Summaries come from remote peers: escape them.
        links << QString("<a href=\"%1\" style=\"color: %2\"><b>%1</b></a> %3 (%4)")
                     .arg(key, color, issue.value("summary").toString().toHtmlEscaped(),
                          issue.value("status").toString().toHtmlEscaped());
    }
    ui->detailsIssuesLabel->setText(links.join("<br/>"));
    ui->detailsIssuesLabel->setVisible(!links.isEmpty());
}

void MainWidget::showCommitDetailsPane()
{
    mCommitDetailsWidget->show();

    // A pane that was hidden when the layout was saved can come back with 0 height:
    // give the repository list and the commit details half of the space each.
    QList<int> sizes = ui->leftSplitter->sizes();
    if (sizes.size() == 2 && sizes.at(1) <= 0) {
        const int half = qMax(1, (sizes.at(0) + sizes.at(1)) / 2);
        ui->leftSplitter->setSizes({half, half});
    }
}

void MainWidget::showCommitDetails(const QString &fullHash, const QString &qRepoPath)
{
    mCurrentCommitHash = fullHash;
    const quint64 requestId = ++mDetailsRequestId; // newer selections win
    ui->detailsScrollArea->verticalScrollBar()->setValue(0);
    std::string repoPath = qRepoPath.toStdString();
    if (fullHash != "LOCAL_CHANGES" && !GitManager::hasCommit(repoPath, fullHash.toStdString()))
        repoPath = GitManager::getBareRepoPath(getSelectedGroupId().toStdString());
    if (fullHash == "LOCAL_CHANGES") {
        showIssuesOfCommit(QString());
        mDetailsAuthorNameLabel->setText("");
        mDetailsAuthorEmailLabel->hide();
        mDetailsHashLabel->setText(tr("Local"));
        mDetailsHashLabel->setToolTip(tr("Local changes"));
        mDetailsHashLabel->setAlignment(Qt::AlignCenter);
        mDetailsTitleLabel->setText(tr("Local changes (Uncommitted)"));
        mDetailsTitleLabel->setAlignment(Qt::AlignCenter);
        
        mDetailsBodyText->setText(tr("Uncommitted changes in the working directory."));
        mDetailsBodyText->setStyleSheet("color: #34495e; font-style: normal; font-size: 13px;");
        mDetailsBodyText->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        
        QDateTime now = QDateTime::currentDateTime();
        mDetailsDateLabel->setText(now.toString("yyyy-MM-dd hh:mm"));
        
        // Show the status the Working Directory tab already has, then refresh it.
        std::vector<GitLocalChange> cached;
        if (mGitWidget && mGitWidget->cachedLocalChanges(repoPath, cached)) {
            std::vector<ChangedFileEntry> entries;
            entries.reserve(cached.size());
            for (const GitLocalChange &change : cached)
                entries.push_back({QString::fromStdString(change.path), change.status, QString::fromStdString(change.color_hex)});
            fillChangedFilesTree(entries, true);
        } else {
            mChangedFilesTree->clear();
            QTreeWidgetItem *loading = new QTreeWidgetItem();
            loading->setText(0, tr("Checking local changes..."));
            loading->setFlags(Qt::ItemIsEnabled);
            mChangedFilesTree->addTopLevelItem(loading);
        }
        showCommitDetailsPane();

        // The status of a large working folder is slow: compute it in the background.
        QPointer<MainWidget> self(this);
        RsThread::async([self, repoPath, requestId]() {
            std::vector<GitLocalChange> changes;
            const bool ok = GitManager::getLocalChanges(repoPath, changes);
            std::vector<ChangedFileEntry> entries;
            entries.reserve(changes.size());
            for (const GitLocalChange &change : changes)
                entries.push_back({QString::fromStdString(change.path), change.status, QString::fromStdString(change.color_hex)});
            RsQThreadUtils::postToObject([self, requestId, ok, entries]() {
                if (!self || requestId != self->mDetailsRequestId) return; // another commit was selected
                if (!ok) {
                    self->mCommitDetailsWidget->hide();
                    return;
                }
                self->fillChangedFilesTree(entries, true);
            }, qApp);
        });
    } else {
        std::string authorName, authorEmail, summary, body, date;
        std::vector<GitCommitFileChange> changedFiles;
        
        if (GitManager::getCommitDetails(repoPath, fullHash.toStdString(),
                                         authorName, authorEmail,
                                         summary, body,
                                         date, changedFiles)) {
            
            mDetailsAuthorNameLabel->setText(QString::fromStdString(authorName));
            if (authorEmail.empty()) {
                mDetailsAuthorEmailLabel->hide();
            } else {
                mDetailsAuthorEmailLabel->setText(QString::fromStdString(authorEmail));
                mDetailsAuthorEmailLabel->show();
            }
            mDetailsHashLabel->setText(fullHash.left(8));
            mDetailsHashLabel->setToolTip(fullHash);
            mDetailsHashLabel->setAlignment(Qt::AlignCenter);
            mDetailsTitleLabel->setText(QString::fromStdString(summary));
            mDetailsTitleLabel->setAlignment(Qt::AlignCenter);
            showIssuesOfCommit(QString::fromStdString(summary + "\n" + body));
            
            if (body.empty()) {
                mDetailsBodyText->setText(tr("<No description provided>"));
                mDetailsBodyText->setStyleSheet("color: #777777; font-style: italic; font-size: 13px;");
                mDetailsBodyText->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
            } else {
                mDetailsBodyText->setText(QString::fromStdString(body));
                mDetailsBodyText->setStyleSheet("color: #34495e; font-style: normal; font-size: 13px;");
                mDetailsBodyText->setAlignment(Qt::AlignLeft | Qt::AlignTop);
            }
            
            mDetailsDateLabel->setText(QString::fromStdString(date));
            
            std::vector<ChangedFileEntry> entries;
            entries.reserve(changedFiles.size());
            for (const GitCommitFileChange &change : changedFiles)
                entries.push_back({QString::fromStdString(change.path), change.status, QString()});
            fillChangedFilesTree(entries, false);
            showCommitDetailsPane();
        } else {
            mCommitDetailsWidget->hide();
        }
    }
}

void MainWidget::onChangedFilesContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *item = mChangedFilesTree->itemAt(pos);
    if (!item) return;

    QString filePath = item->data(0, Qt::UserRole).toString();
    if (filePath.isEmpty()) return; // It's a folder or invalid

    QMenu menu(this);
    
    QAction *historyAction = menu.addAction(tr("History"));
    historyAction->setEnabled(false);
    
    QAction *blameAction = menu.addAction(tr("Blame"));
    blameAction->setEnabled(false);
    
    QAction *diffAction = menu.addAction(tr("Diff"));
    
    QAction *openFolderAction = menu.addAction(tr("Open containing folder"));
    openFolderAction->setEnabled(false);
    
    QAction *copyPathAction = menu.addAction(tr("Copy path"));

    QAction *selected = menu.exec(mChangedFilesTree->mapToGlobal(pos));
    if (selected == diffAction) {
        showDiffForFile(filePath);
    } else if (selected == copyPathAction) {
        QApplication::clipboard()->setText(filePath);
    }
}

void MainWidget::onChangedFilesDoubleClicked(QTreeWidgetItem *item, int column)
{
    (void)column;
    if (!item) return;
    QString filePath = item->data(0, Qt::UserRole).toString();
    if (!filePath.isEmpty()) {
        showDiffForFile(filePath);
    }
}

void MainWidget::onTabCloseRequested(int index)
{
    if (index < 3) return; // Prevent closing the core tabs ("Working Directory", "Repository Browser", "Pushes / Packs")
    
    QWidget *tab = ui->rightPaneTabWidget->widget(index);
    ui->rightPaneTabWidget->removeTab(index);
    tab->deleteLater();
}

void MainWidget::showDiffForFile(const QString &filePath)
{
    QTreeWidgetItem *repoItem = ui->treeWidget->treeWidget()->currentItem();
    if (!repoItem) return;
    
    QString groupId = ui->treeWidget->itemId(repoItem);
    if (groupId.isEmpty()) return;

    QString fullHash = mCurrentCommitHash;
    if (fullHash.isEmpty()) return;

    std::string repoPath = GitManager::getBareRepoPath(groupId.toStdString());
    QString rawPath = getLocalPath();
    if (!rawPath.isEmpty()) {
        QString localPath = QDir::cleanPath(rawPath);
        if (QDir(localPath).exists()) {
            repoPath = localPath.toStdString();
        }
    }

    if (fullHash != "LOCAL_CHANGES" && !GitManager::hasCommit(repoPath, fullHash.toStdString()))
        repoPath = GitManager::getBareRepoPath(groupId.toStdString());

    std::vector<GitDiffLine> diffLines;
    if (!GitManager::getFileDiff(repoPath, fullHash.toStdString(), filePath.toStdString(), diffLines)) {
        QMessageBox::warning(this, tr("Diff Error"), tr("Failed to retrieve diff for the selected file."));
        return;
    }

    // Now construct the HTML for the diff view
    QString html = "<html><head><style>";
    html += "body { background-color: #ffffff; font-family: 'DejaVu Sans Mono', 'Consolas', 'Courier New', monospace; font-size: 12px; margin: 10px; }";
    html += ".header-banner { background-color: #e0a941; font-weight: bold; font-size: 13px; color: #222222; padding: 6px 10px; text-align: center; margin-bottom: 10px; border-radius: 3px; border: 1px solid #c79230; }";
    html += ".file-header { font-weight: bold; background-color: #2c3e50; color: #ffffff; padding: 6px 10px; margin-top: 15px; margin-bottom: 0px; border-radius: 3px 3px 0 0; font-size: 12px; }";
    html += ".file-header-detail { background-color: #34495e; color: #cccccc; padding: 3px 10px; font-size: 11px; margin-bottom: 5px; }";
    html += ".hunk-header { font-weight: bold; color: #222222; font-size: 12px; margin-top: 10px; padding: 6px 10px; background-color: #bebebe; border: 1px solid #a8a8a8; border-bottom: none; border-radius: 3px 3px 0 0; }";
    html += ".hunk-card { background-color: #ffffff; border: 1px solid #a8a8a8; border-radius: 0 0 3px 3px; padding: 5px; margin-bottom: 15px; }";
    html += ".line { white-space: pre-wrap; padding: 1px 4px; margin: 0; line-height: 1.35; font-size: 12px; font-family: 'DejaVu Sans Mono', 'Consolas', 'Courier New', monospace; }";
    html += ".line-add { background-color: #c6efce; color: #006100; }";
    html += ".line-del { background-color: #ffc7ce; color: #9c0006; }";
    html += ".line-ctx { color: #111111; }";
    html += "</style></head><body>";

    // Path Banner
    html += "<div class='header-banner'>" + filePath.toHtmlEscaped() + "</div>";

    appendDiffLines(html, diffLines);

    html += "</body></html>";

    // Open/find tab
    // Check if a tab for this file is already open
    QString tabTitle = QFileInfo(filePath).fileName();
    int tabIndex = -1;
    for (int i = 3; i < ui->rightPaneTabWidget->count(); ++i) {
        if (ui->rightPaneTabWidget->tabText(i) == tabTitle) {
            tabIndex = i;
            break;
        }
    }

    if (tabIndex != -1) {
        // Tab exists, update content and select it
        QWidget *existingTab = ui->rightPaneTabWidget->widget(tabIndex);
        QTextBrowser *browser = existingTab->findChild<QTextBrowser*>();
        if (browser) {
            browser->setStyleSheet("QTextBrowser { border: none; background-color: #ffffff; }");
            browser->setHtml(html);
        }
        ui->rightPaneTabWidget->setCurrentIndex(tabIndex);
    } else {
        // Create new tab
        QWidget *diffTab = new QWidget();
        QVBoxLayout *layout = new QVBoxLayout(diffTab);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        QTextBrowser *diffBrowser = new QTextBrowser(diffTab);
        diffBrowser->setReadOnly(true);
        diffBrowser->setLineWrapMode(QTextEdit::NoWrap);
        diffBrowser->setStyleSheet("QTextBrowser { border: none; background-color: #ffffff; }");
        diffBrowser->setHtml(html);
        layout->addWidget(diffBrowser);

        int newIndex = ui->rightPaneTabWidget->addTab(diffTab, QIcon(":/images/git.png"), tabTitle);
        ui->rightPaneTabWidget->setCurrentIndex(newIndex);
    }

    // Hide close buttons for the first three tabs (indices 0, 1, and 2)
    QTabBar *bar = ui->rightPaneTabWidget->findChild<QTabBar*>();
    if (bar) {
        bar->setTabButton(0, QTabBar::RightSide, nullptr);
        bar->setTabButton(1, QTabBar::RightSide, nullptr);
        bar->setTabButton(2, QTabBar::RightSide, nullptr);
    }
}

// onCommitTableContextMenu is handled by GitWidget.

void MainWidget::showDiffForCommit(const QString &commitHash)
{
    QTreeWidgetItem *repoItem = ui->treeWidget->treeWidget()->currentItem();
    if (!repoItem) return;
    
    QString groupId = ui->treeWidget->itemId(repoItem);
    if (groupId.isEmpty()) return;

    std::string repoPath = GitManager::getBareRepoPath(groupId.toStdString());
    QString rawPath = getLocalPath();
    if (!rawPath.isEmpty()) {
        QString localPath = QDir::cleanPath(rawPath);
        if (QDir(localPath).exists()) {
            repoPath = localPath.toStdString();
        }
    }

    if (commitHash != "LOCAL_CHANGES" && !GitManager::hasCommit(repoPath, commitHash.toStdString()))
        repoPath = GitManager::getBareRepoPath(groupId.toStdString());

    std::vector<GitDiffLine> diffLines;
    if (!GitManager::getFileDiff(repoPath, commitHash.toStdString(), "", diffLines)) {
        QMessageBox::warning(this, tr("Diff Error"), tr("Failed to retrieve diff for the selected commit."));
        return;
    }

    // Construct the HTML for the diff view
    QString html = "<html><head><style>";
    html += "body { background-color: #ffffff; font-family: 'DejaVu Sans Mono', 'Consolas', 'Courier New', monospace; font-size: 12px; margin: 10px; }";
    html += ".header-banner { background-color: #e0a941; font-weight: bold; font-size: 13px; color: #222222; padding: 6px 10px; text-align: center; margin-bottom: 10px; border-radius: 3px; border: 1px solid #c79230; }";
    html += ".file-header { font-weight: bold; background-color: #2c3e50; color: #ffffff; padding: 6px 10px; margin-top: 15px; margin-bottom: 0px; border-radius: 3px 3px 0 0; font-size: 12px; }";
    html += ".file-header-detail { background-color: #34495e; color: #cccccc; padding: 3px 10px; font-size: 11px; margin-bottom: 5px; }";
    html += ".hunk-header { font-weight: bold; color: #222222; font-size: 12px; margin-top: 10px; padding: 6px 10px; background-color: #bebebe; border: 1px solid #a8a8a8; border-bottom: none; border-radius: 3px 3px 0 0; }";
    html += ".hunk-card { background-color: #ffffff; border: 1px solid #a8a8a8; border-radius: 0 0 3px 3px; padding: 5px; margin-bottom: 15px; }";
    html += ".line { white-space: pre-wrap; padding: 1px 4px; margin: 0; line-height: 1.35; font-size: 12px; font-family: 'DejaVu Sans Mono', 'Consolas', 'Courier New', monospace; }";
    html += ".line-add { background-color: #c6efce; color: #006100; }";
    html += ".line-del { background-color: #ffc7ce; color: #9c0006; }";
    html += ".line-ctx { color: #111111; }";
    html += "</style></head><body>";

    // Path Banner
    QString bannerText;
    if (commitHash == "LOCAL_CHANGES") {
        bannerText = tr("Local Changes Diff");
    } else {
        bannerText = tr("Commit Diff: ") + commitHash.left(8);
    }
    html += "<div class='header-banner'>" + bannerText + "</div>";

    appendDiffLines(html, diffLines);

    html += "</body></html>";

    QString tabTitle;
    if (commitHash == "LOCAL_CHANGES") {
        tabTitle = tr("Diff: Local Changes");
    } else {
        tabTitle = tr("Diff: ") + commitHash.left(8);
    }

    int tabIndex = -1;
    for (int i = 3; i < ui->rightPaneTabWidget->count(); ++i) {
        if (ui->rightPaneTabWidget->tabText(i) == tabTitle) {
            tabIndex = i;
            break;
        }
    }

    if (tabIndex != -1) {
        QWidget *existingTab = ui->rightPaneTabWidget->widget(tabIndex);
        QTextBrowser *browser = existingTab->findChild<QTextBrowser*>();
        if (browser) {
            browser->setStyleSheet("QTextBrowser { border: none; background-color: #ffffff; }");
            browser->setHtml(html);
        }
        ui->rightPaneTabWidget->setCurrentIndex(tabIndex);
    } else {
        QWidget *diffTab = new QWidget();
        QVBoxLayout *layout = new QVBoxLayout(diffTab);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        QTextBrowser *diffBrowser = new QTextBrowser(diffTab);
        diffBrowser->setReadOnly(true);
        diffBrowser->setLineWrapMode(QTextEdit::NoWrap);
        diffBrowser->setStyleSheet("QTextBrowser { border: none; background-color: #ffffff; }");
        diffBrowser->setHtml(html);
        layout->addWidget(diffBrowser);

        int newIndex = ui->rightPaneTabWidget->addTab(diffTab, QIcon(":/images/git.png"), tabTitle);
        ui->rightPaneTabWidget->setCurrentIndex(newIndex);
    }

    QTabBar *bar = ui->rightPaneTabWidget->findChild<QTabBar*>();
    if (bar) {
        bar->setTabButton(0, QTabBar::RightSide, nullptr);
        bar->setTabButton(1, QTabBar::RightSide, nullptr);
        bar->setTabButton(2, QTabBar::RightSide, nullptr);
    }
}




GxsIdTableItem::GxsIdTableItem(QWidget *parent)
    : QWidget(parent)
{
    QHBoxLayout *layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->setSpacing(4);
    
    mIconLabel = new QLabel(this);
    mTextLabel = new QLabel(this);
    
    layout->addWidget(mIconLabel);
    layout->addWidget(mTextLabel);
    layout->addStretch();
}

void GxsIdTableItem::setId(const RsGxsId &id)
{
    mId = id;
    if (id.isNull()) {
        mTextLabel->setText(tr("Anonymous"));
        mIconLabel->setPixmap(QPixmap());
    } else {
        GxsIdDetails::process(mId, fillCallback, this);
    }
}

bool GxsIdTableItem::getId(RsGxsId &id) const
{
    id = mId;
    return true;
}

void GxsIdTableItem::fillCallback(GxsIdDetailsType type, const RsIdentityDetails &details, QObject *object, const QVariant &)
{
    GxsIdTableItem *item = dynamic_cast<GxsIdTableItem*>(object);
    if (!item) return;
    
    item->mTextLabel->setText(GxsIdDetails::getNameForType(type, details));
    
    QList<QIcon> icons;
    if (type == GXS_ID_DETAILS_TYPE_DONE) {
        GxsIdDetails::getIcons(details, icons, GxsIdDetails::ICON_TYPE_AVATAR);
    }
    
    QPixmap combinedPixmap;
    if (!icons.empty()) {
        int iconSize = static_cast<int>(item->fontMetrics().height() * 1.7);
        GxsIdDetails::GenerateCombinedPixmap(combinedPixmap, icons, iconSize);
    }
    item->mIconLabel->setPixmap(combinedPixmap);
    
    item->setToolTip(makeToolTip(details, item->fontMetrics().height()));
}

QString GxsIdTableItem::makeToolTip(const RsIdentityDetails &details, int fontHeight)
{
    QString t = GxsIdDetails::getComment(details);
    
    if (rsReputations) {
        RsReputationInfo repInfo;
        if (rsReputations->getReputationInfo(details.mId, details.mPgpId, repInfo)) {
            int idx = t.indexOf("<br/>Votes:");
            if (idx != -1) {
                t = t.left(idx);
            }
            t += QString("<br/>%1: <b>+%2</b> <b>-%3</b>")
                 .arg(tr("Votes"))
                 .arg(repInfo.mFriendsPositiveVotes)
                 .arg(repInfo.mFriendsNegativeVotes);
        }
    }
    
    QPixmap pix;
    if (details.mAvatar.mSize == 0 || !GxsIdDetails::loadPixmapFromData(details.mAvatar.mData, details.mAvatar.mSize, pix, GxsIdDetails::LARGE)) {
        pix = GxsIdDetails::makeDefaultIcon(details.mId, GxsIdDetails::LARGE);
    }
    
    const int S = fontHeight;
    QString embeddedImage;
    if (RsHtml::makeEmbeddedImage(pix.scaled(QSize(5*S, 5*S), Qt::KeepAspectRatio, Qt::SmoothTransformation).toImage(), embeddedImage, -1)) {
        embeddedImage.insert(embeddedImage.indexOf("src="), "style=\"float:left\" ");
        t = "<table><tr><td>" + embeddedImage + "</td><td>" + t + "</td></tr></table>";
    }
    return t;
}

void MainWidget::showPullRequests(const QString &groupId)
{
    QString tabTitle = tr("Pull Requests");
    int tabIndex = -1;
    for (int i = 3; i < ui->rightPaneTabWidget->count(); ++i) {
        PullRequestsWidget *prWidget = qobject_cast<PullRequestsWidget*>(ui->rightPaneTabWidget->widget(i));
        if (prWidget) {
            tabIndex = i;
            break;
        }
    }

    if (tabIndex != -1) {
        ui->rightPaneTabWidget->setCurrentIndex(tabIndex);
    } else {
        PullRequestsWidget *prWidget = new PullRequestsWidget(groupId, this, ui->rightPaneTabWidget);
        int newIndex = ui->rightPaneTabWidget->addTab(prWidget, QIcon(":/images/git-pull-request.png"), tabTitle);
        ui->rightPaneTabWidget->setCurrentIndex(newIndex);
    }

    // Hide close buttons for the first three tabs
    QTabBar *bar = ui->rightPaneTabWidget->findChild<QTabBar*>();
    if (bar) {
        bar->setTabButton(0, QTabBar::RightSide, nullptr);
        bar->setTabButton(1, QTabBar::RightSide, nullptr);
        bar->setTabButton(2, QTabBar::RightSide, nullptr);
    }
}

void MainWidget::showCommitHistory(const QString &groupId, const QString &branchOrTag)
{
    for (int i = 3; i < ui->rightPaneTabWidget->count(); ++i) {
        auto history = qobject_cast<CommitHistoryWidget *>(ui->rightPaneTabWidget->widget(i));
        if (history && history->groupId() == groupId) {
            history->setBranchOrTag(branchOrTag);
            ui->rightPaneTabWidget->setCurrentIndex(i);
            return;
        }
    }

    auto history = new CommitHistoryWidget(this, groupId, branchOrTag, ui->rightPaneTabWidget);
    const int index = ui->rightPaneTabWidget->addTab(history, QIcon(":/images/commit-24_.png"), tr("Commits"));
    ui->rightPaneTabWidget->setCurrentIndex(index);

    // Keep the three core tabs without close button
    if (QTabBar *bar = ui->rightPaneTabWidget->findChild<QTabBar*>()) {
        for (int i = 0; i < 3 && i < bar->count(); ++i)
            bar->setTabButton(i, QTabBar::RightSide, nullptr);
    }
}

void MainWidget::showInsights(const QString &groupId, const QString &branchOrTag)
{
    for (int i = 3; i < ui->rightPaneTabWidget->count(); ++i) {
        auto insights = qobject_cast<InsightsWidget *>(ui->rightPaneTabWidget->widget(i));
        if (insights && insights->groupId() == groupId) {
            insights->setBranchOrTag(branchOrTag);
            ui->rightPaneTabWidget->setCurrentIndex(i);
            return;
        }
    }

    auto insights = new InsightsWidget(this, groupId, branchOrTag, ui->rightPaneTabWidget);
    const int index = ui->rightPaneTabWidget->addTab(insights, QIcon(":/images/graph.png"), tr("Insights"));
    ui->rightPaneTabWidget->setCurrentIndex(index);

    // Keep the three core tabs without close button
    if (QTabBar *bar = ui->rightPaneTabWidget->findChild<QTabBar*>()) {
        for (int i = 0; i < 3 && i < bar->count(); ++i)
            bar->setTabButton(i, QTabBar::RightSide, nullptr);
    }
}

void MainWidget::showMilestones(const QString &groupId)
{
    for (int i = 3; i < ui->rightPaneTabWidget->count(); ++i) {
        auto milestones = qobject_cast<MilestonesWidget *>(ui->rightPaneTabWidget->widget(i));
        if (milestones && milestones->groupId() == groupId) {
            ui->rightPaneTabWidget->setCurrentIndex(i);
            return;
        }
    }
    auto milestones = new MilestonesWidget(groupId, this, ui->rightPaneTabWidget);
    const int index = ui->rightPaneTabWidget->addTab(milestones, QIcon(":/images/milestone.png"), tr("Milestones"));
    ui->rightPaneTabWidget->setCurrentIndex(index);
}

void MainWidget::showPullRequestDetails(const QString &groupId, const RsGxsMessageId &msgId)
{
    QString tabTitle = tr("PR: %1").arg(QString::fromStdString(msgId.toStdString().substr(0, 8)));
    int tabIndex = -1;
    for (int i = 3; i < ui->rightPaneTabWidget->count(); ++i) {
        PullRequestDetailsWidget *prdWidget = qobject_cast<PullRequestDetailsWidget*>(ui->rightPaneTabWidget->widget(i));
        if (prdWidget && prdWidget->getMsgId() == msgId) {
            tabIndex = i;
            break;
        }
    }

    if (tabIndex != -1) {
        ui->rightPaneTabWidget->setCurrentIndex(tabIndex);
    } else {
        PullRequestDetailsWidget *prdWidget = new PullRequestDetailsWidget(groupId, msgId, this, ui->rightPaneTabWidget);
        int newIndex = ui->rightPaneTabWidget->addTab(prdWidget, QIcon(":/images/git-pull-request.png"), tabTitle);
        ui->rightPaneTabWidget->setCurrentIndex(newIndex);
    }

    // Hide close buttons for the first three tabs
    QTabBar *bar = ui->rightPaneTabWidget->findChild<QTabBar*>();
    if (bar) {
        bar->setTabButton(0, QTabBar::RightSide, nullptr);
        bar->setTabButton(1, QTabBar::RightSide, nullptr);
        bar->setTabButton(2, QTabBar::RightSide, nullptr);
    }
}

/* ------------------------------------------------------------------------ */
/* RetroShare links                                                          */
/* ------------------------------------------------------------------------ */

namespace {
// Repository links carry the signed repository group only while the link stays
// a reasonable size for chats and mails (milestones can make the group large).
const int MAX_LINK_WITH_DATA = 16 * 1024;
}

QString MainWidget::retroGitLink(const QString &groupId, const QString &name, const QString &commit, const QString &prMsgId) const
{
    const RsGxsGroupId gid(groupId.toStdString());
    if (gid.isNull() || !rsGit) return QString();

    if (commit.isEmpty() && prMsgId.isEmpty()) {
        std::string link, error;
        if (rsGit->exportGitLink(link, gid, true, error) && link.size() <= size_t(MAX_LINK_WITH_DATA))
            return QString::fromStdString(link);
        if (rsGit->exportGitLink(link, gid, false, error))
            return QString::fromStdString(link);
        return QString();
    }

    QUrl url;
    url.setScheme("retroshare");
    url.setHost(RETROGIT_LINK_HOST);
    QUrlQuery query;
    query.addQueryItem(RETROGIT_LINK_NAME, QString::fromLatin1(QUrl::toPercentEncoding(name)));
    query.addQueryItem(RETROGIT_LINK_ID, groupId);
    if (!commit.isEmpty()) query.addQueryItem(RETROGIT_LINK_COMMIT, commit);
    if (!prMsgId.isEmpty()) query.addQueryItem(RETROGIT_LINK_PR, prMsgId);
    url.setQuery(query);
    return url.toString(QUrl::FullyEncoded);
}

void MainWidget::copyRetroGitLink(const QString &groupId, const QString &name, const QString &commit, const QString &prMsgId)
{
    const QString link = retroGitLink(groupId, name, commit, prMsgId);
    if (link.isEmpty()) {
        showNotice(tr("Copy RetroShare Link"), tr("Could not create a link for this repository."));
        return;
    }
#ifdef RSLINK_HAS_PLUGIN_HOSTS
    // As an HTML link, so it pastes as a clickable link in chats, mails and forums.
    const RetroShareLink rsLink(QUrl::fromEncoded(link.toUtf8()));
    if (rsLink.valid()) {
        RSLinkClipboard::copyLinks(QList<RetroShareLink>() << rsLink);
        return;
    }
#endif
    QApplication::clipboard()->setText(link);
}

bool MainWidget::openLink(const QUrl &url)
{
    const QUrlQuery query(url);
    const RsGxsGroupId gid(query.queryItemValue(RETROGIT_LINK_ID).toStdString());
    if (gid.isNull()) return false;

    MainWindow::showWindow(this);
    mPendingLink = url;
    mPendingLinkStarted = QDateTime::currentMSecsSinceEpoch();
    mPendingLinkImported = false;
    mPendingLinkReloaded = false;
    applyPendingLink();
    return true;
}

void MainWidget::applyPendingLink()
{
    if (mPendingLink.isEmpty()) return;
    const QUrlQuery query(mPendingLink);
    const QString groupId = query.queryItemValue(RETROGIT_LINK_ID);
    const RsGxsGroupId gid(groupId.toStdString());

    std::vector<RsGitGroup> groups;
    const bool known = rsGit && rsGit->getGroups({gid}, groups) && !groups.empty();
    if (!known) {
        // Add the repository the link carries; it is validated like a received one.
        const QString data = query.queryItemValue(RETROGIT_LINK_DATA, QUrl::FullyDecoded);
        if (!mPendingLinkImported && !data.isEmpty() && rsGit) {
            mPendingLinkImported = true;
            std::string error;
            RsGxsGroupId imported;
            if (rsGit->importGitLink(data.toStdString(), imported, error) && imported == gid) {
                showNotice(tr("Adding Repository"),
                           tr("The repository from this link is being added. It opens as soon as RetroShare has verified it."));
                return; // the repository list reloads when it arrives
            }
            mPendingLink.clear();
            showNotice(tr("Repository Link"), tr("The repository in this link could not be added. %1")
                       .arg(QString::fromStdString(error)));
            return;
        }
        // Still being verified: wait for the repository to arrive (at most 2 minutes).
        if (mPendingLinkImported && QDateTime::currentMSecsSinceEpoch() - mPendingLinkStarted < 120000) return;
        mPendingLink.clear();
        showNotice(tr("Repository Not Found"),
                   tr("This repository has not reached you yet. Ask for a repository link, "
                      "or wait until RetroShare has synchronized it."));
        return;
    }

    if (!ui->treeWidget->activateId(groupId, false)) {
        // Known, but not in the current list: show all repositories and retry
        // once the list has been reloaded.
        if (mGroupSet != 0) {
            ui->comboBox->setCurrentIndex(0);
            return;
        }
        if (!mPendingLinkReloaded) {
            mPendingLinkReloaded = true;
            updateDisplay();
            return;
        }
        mPendingLink.clear();
        return;
    }

    mPendingLink.clear();
    const QString commit = query.queryItemValue(RETROGIT_LINK_COMMIT);
    const QString pr = query.queryItemValue(RETROGIT_LINK_PR);
    if (!pr.isEmpty()) {
        showPullRequestDetails(groupId, RsGxsMessageId(pr.toStdString()));
    } else if (!commit.isEmpty() && mGitWidget) {
        ui->rightPaneTabWidget->setCurrentWidget(mGitWidget);
        mGitWidget->selectCommit(commit);
    }
}

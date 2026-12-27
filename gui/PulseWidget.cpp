/*******************************************************************************
 * gui/PulseWidget.cpp                                                         *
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


#include "PulseWidget.h"
#include "ui_PulseWidget.h"
#include "CommitHistoryWidget.h"
#include "MainWidget.h"
#include "PullRequestNumbers.h"
#include "interface/rsGit.h"

#include "util/qtthreadsutils.h"
#include <retroshare/rsidentity.h>
#include <util/rsthreads.h>

#include <QApplication>
#include <QDateTime>
#include <QLocale>
#include <QPointer>

#include <algorithm>

namespace {
const int MAX_LISTED = 50; // pull requests per section
const QColor MERGED_COLOR(130, 80, 223);
const QColor OPEN_COLOR(48, 161, 78);
const QColor CLOSED_COLOR(218, 54, 51);

QString number(size_t value)
{
    return QLocale().toString(qulonglong(value));
}
}

PulseWidget::PulseWidget(QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::PulseWidget)
{
    ui->setupUi(this);

    const int days[] = {1, 3, 7, 0}; // 0 = one month
    for (int i = 0; i < ui->mPeriodCombo->count() && i < 4; ++i)
        ui->mPeriodCombo->setItemData(i, days[i]);
    connect(ui->mPeriodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PulseWidget::reload);
    connect(ui->mPullRequestsLabel, &QLabel::linkActivated, this, [this](const QString &id) {
        if (mMainWidget) mMainWidget->showPullRequestDetails(mGroupId, RsGxsMessageId(id.toStdString()));
    });
}

PulseWidget::~PulseWidget()
{
    delete ui;
}

void PulseWidget::setRepository(MainWidget *mainWidget, const QString &groupId, const std::string &repoPath, const QString &branchOrTag)
{
    mMainWidget = mainWidget;
    mGroupId = groupId;
    mRepoPath = repoPath;
    mBranchOrTag = branchOrTag;
    reload();
}

void PulseWidget::reload()
{
    if (mGroupId.isEmpty()) return;
    const quint64 requestId = ++mRequestId;
    const QDateTime now = QDateTime::currentDateTime();
    const int days = ui->mPeriodCombo->currentData().toInt();
    const QDateTime start = days > 0 ? now.addDays(-days) : now.addMonths(-1);
    const QLocale locale;
    ui->mRangeLabel->setText(QString("%1 \u2013 %2").arg(locale.toString(start.date(), "MMMM d, yyyy"),
                                                       locale.toString(now.date(), "MMMM d, yyyy")));

    const qint64 since = start.toSecsSinceEpoch();
    const std::string path = mRepoPath, branch = mBranchOrTag.toStdString(), group = mGroupId.toStdString();
    QPointer<PulseWidget> self(this);
    RsThread::async([self, requestId, since, path, branch, group]() {
        Result result;
        result.gitOk = GitManager::getActivity(path, branch, since, result.activity);

        const RsGxsGroupId groupId(group);
        std::vector<RsGitPullRequest> pullRequests;
        std::vector<RsGitUpdate> updates;
        result.messagesOk = rsGit && rsGit->getPullRequests(groupId, pullRequests) && rsGit->getUpdates(groupId, updates);
        for (const RsGitUpdate &update : updates)
            if (update.mMeta.mPublishTs >= since) ++result.updates;

        const std::string publishedPath = GitManager::getBareRepoPath(group);
        const auto numbers = pullRequestNumbers(pullRequests);
        for (const RsGitPullRequest &pr : pullRequests) {
            const auto numberIt = numbers.find(pr.mMeta.mMsgId);
            Entry entry{QString::fromStdString(pr.mMeta.mMsgId.toStdString()), QString::fromStdString(pr.mTitle),
                        pr.mMeta.mAuthorId.toStdString(), numberIt != numbers.end() ? numberIt->second : 0,
                        static_cast<qint64>(pr.mStatusTs)};
            const qint64 opened = static_cast<qint64>(pr.mMeta.mPublishTs);
            // Without a status message of the owner, a merge is only visible in the
            // repository and its time is unknown: count it when it was opened.
            const qint64 finished = entry.time > 0 ? entry.time : opened;
            if (pr.mStatus == 1) {
                if (finished >= since) result.closed.append(entry);
            } else if (pr.mStatus == 2 || !(pr.mMeta.mMsgStatus & GXS_SERV::GXS_MSG_STATUS_UNPROCESSED) ||
                       GitManager::isBranchMerged(publishedPath, pr.sourceRef(), pr.mTargetBranch)) {
                if (finished >= since) result.merged.append(entry);
            } else if (opened >= since) {
                entry.time = opened;
                result.open.append(entry);
            }
        }
        for (QVector<Entry> *entries : {&result.merged, &result.open, &result.closed})
            std::stable_sort(entries->begin(), entries->end(), [](const Entry &a, const Entry &b) { return a.time > b.time; });

        RsQThreadUtils::postToObject([self, requestId, result]() {
            if (self && requestId == self->mRequestId) self->showResult(result);
        }, qApp);
    });
}

void PulseWidget::showResult(const Result &result)
{
    const int merged = result.merged.size(), open = result.open.size(), closed = result.closed.size();
    const int active = merged + open + closed;
    ui->mActiveBar->setParts({{merged, MERGED_COLOR}, {open, OPEN_COLOR}, {closed, CLOSED_COLOR}});
    ui->mActiveLabel->setText(!result.messagesOk ? tr("Could not read the pull requests.")
                              : active == 1 ? tr("1 active pull request") : tr("%1 active pull requests").arg(active));
    ui->mMergedCount->setText(QString::number(merged));
    ui->mOpenCount->setText(QString::number(open));
    ui->mClosedCount->setText(QString::number(closed));
    ui->mUpdatesCount->setText(QString::number(result.updates));

    // Branch names come from remote peers: escape them.
    const GitActivity &a = result.activity;
    const QString branch = mBranchOrTag.toHtmlEscaped();
    const auto bold = [](const QString &text) { return "<b>" + text + "</b>"; };
    const auto commits = [&bold](size_t n) { return bold(n == 1 ? tr("1 commit") : tr("%1 commits").arg(number(n))); };
    QString summary;
    if (!result.gitOk) {
        summary = tr("Could not read the commit history.");
    } else if (a.commits == 0 && a.allCommits == 0 && a.files == 0) {
        summary = tr("There have been no commits in this period.");
    } else {
        summary = "<p>" + tr("Excluding merges, %1 pushed %2 to %3 and %4 to all branches.")
                              .arg(bold(a.authors.size() == 1 ? tr("1 author") : tr("%1 authors").arg(number(a.authors.size()))),
                                   commits(a.commits), branch, commits(a.allCommits)) + "</p>";
        summary += "<p>" + tr("On %1, %2 changed, with %3 and %4.")
                               .arg(branch, bold(a.files == 1 ? tr("1 file") : tr("%1 files").arg(number(a.files))),
                                    QString("<b style=\"color: %1\">%2</b>").arg(OPEN_COLOR.name(), tr("%1 additions").arg(number(a.additions))),
                                    QString("<b style=\"color: %1\">%2</b>").arg(CLOSED_COLOR.name(), tr("%1 deletions").arg(number(a.deletions)))) + "</p>";
    }
    ui->mSummaryLabel->setText(summary);
    ui->mCommittersChart->setAuthors(a.authors);

    const QString list =
        section(result.merged, merged == 1 ? tr("1 pull request merged") : tr("%1 pull requests merged").arg(merged),
                "git-merge-pink.png", tr("merged %1")) +
        section(result.open, open == 1 ? tr("1 pull request opened") : tr("%1 pull requests opened").arg(open),
                "git-pull-request-green.png", tr("opened %1")) +
        section(result.closed, closed == 1 ? tr("1 pull request closed") : tr("%1 pull requests closed").arg(closed),
                "git-pull-request-closed.png", tr("closed %1"));
    ui->mPullRequestsLabel->setText(list);
    ui->mPullRequestsLabel->setVisible(!list.isEmpty());
}

QString PulseWidget::section(const QVector<Entry> &entries, const QString &title, const QString &icon, const QString &when) const
{
    if (entries.isEmpty()) return QString();
    // The usual link blue can't be read in dark styles
    const QString color = palette().color(QPalette::WindowText).name();
    QString html = QString("<h3>%1</h3><table cellspacing=\"0\" cellpadding=\"4\">").arg(title);
    for (int i = 0; i < qMin(entries.size(), MAX_LISTED); ++i) {
        const Entry &entry = entries.at(i);
        QString author = QString::fromStdString(entry.authorId.substr(0, 8));
        RsIdentityDetails identity;
        const RsGxsId id(entry.authorId);
        if (rsIdentity && !id.isNull() && rsIdentity->getIdDetails(id, identity) && !identity.mNickname.empty())
            author = QString::fromUtf8(identity.mNickname.c_str());
        const QString time = entry.time > 0 ? CommitItemDelegate::relativeTime(entry.time) : QString();
        // Titles and names come from remote peers: escape them.
        html += QString("<tr><td><img src=\":/images/%1\" width=\"18\" height=\"18\"/></td>"
                        "<td><a href=\"%2\" style=\"color: %3; text-decoration: none;\"><b>%4</b></a><br/><small>%5</small></td></tr>")
                    .arg(icon, entry.id, color, entry.title.toHtmlEscaped(),
                         tr("#%1 by %2, %3").arg(QString::number(entry.number), author.toHtmlEscaped(), when.arg(time).trimmed()));
    }
    html += "</table>";
    if (entries.size() > MAX_LISTED) html += "<p>" + tr("... and %1 more").arg(entries.size() - MAX_LISTED) + "</p>";
    return html;
}

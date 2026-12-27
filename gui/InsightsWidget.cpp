/*******************************************************************************
 * gui/InsightsWidget.cpp                                                      *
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


#include "InsightsWidget.h"
#include "ui_InsightsWidget.h"
#include "ContributorCard.h"
#include "MainWidget.h"

#include "util/qtthreadsutils.h"
#include <util/rsthreads.h>

#include <QApplication>
#include <QDateTime>
#include <QHash>
#include <QLocale>
#include <QPointer>
#include <QResizeEvent>

#include <algorithm>

namespace {
const int MAX_CONTRIBUTORS = 100;          // like GitHub
const int CARD_WIDTH = 360;                // preferred width, decides the number of columns
const qint64 OLDEST_TIME = 631152000;      // 1990: earlier commit dates are wrong clocks
const QColor COMMITS_COLOR(9, 105, 218);
const QColor ADDITIONS_COLOR(48, 161, 78);
const QColor DELETIONS_COLOR(218, 54, 51);

enum Contribution { Commits = 0, Additions = 1, Deletions = 2 };

// The clock of this computer, comparable with GitCommitStat::time.
qint64 localNow()
{
    const QDateTime now = QDateTime::currentDateTime();
    return now.toSecsSinceEpoch() + now.offsetFromUtc();
}

/** The weeks of a chart, up to and including the current one. */
struct WeekRange
{
    qint64 first;
    int count;

    explicit WeekRange(qint64 from)
        : first(InsightsChart::weekStart(from))
        , count(1)
    {
        const qint64 now = InsightsChart::weekStart(localNow());
        if (first > now) first = now;
        count = int((now - first) / InsightsChart::SECS_PER_WEEK) + 1;
    }
    /** Index of the week of a commit, or -1 outside of the range. */
    int indexOf(qint64 time) const
    {
        if (time < first) return -1;
        const qint64 index = (time - first) / InsightsChart::SECS_PER_WEEK;
        // An author east of here may already be in the next week.
        if (index == count) return count - 1;
        return index < count ? int(index) : -1;
    }
    QVector<qint64> zeros() const { return QVector<qint64>(count, 0); }
};

qint64 firstCommitTime(const std::vector<GitCommitStat> &stats)
{
    qint64 first = localNow();
    for (const GitCommitStat &stat : stats)
        if (stat.time >= OLDEST_TIME) first = qMin<qint64>(first, stat.time);
    return first;
}

struct Contributor
{
    QString name;
    QString email;
    qint64 totals[3] = {0, 0, 0}; // by Contribution
    QVector<qint64> weeks;
};
}

InsightsWidget::InsightsWidget(MainWidget *mainWidget, const QString &groupId, const QString &branchOrTag, QWidget *parent)
    : QWidget(parent)
    , ui(new Ui::InsightsWidget)
    , mMainWidget(mainWidget)
    , mGroupId(groupId)
    , mBranchOrTag(branchOrTag)
{
    ui->setupUi(this);

    // Number of months, 0 = the whole history
    const int months[] = {0, 1, 3, 6, 12, 24};
    for (int i = 0; i < ui->mPeriodCombo->count() && i < 6; ++i)
        ui->mPeriodCombo->setItemData(i, months[i]);

    ui->mCommitsChart->setColors(ADDITIONS_COLOR);
    ui->mCommitsChart->setSeriesNames(tr("Commits"));
    ui->mFrequencyChart->setColors(ADDITIONS_COLOR, DELETIONS_COLOR);
    ui->mFrequencyChart->setSeriesNames(tr("Additions"), tr("Deletions"));
    ui->mProgressBar->hide();

    connect(ui->mPageList, &QListWidget::currentRowChanged, ui->mPages, &QStackedWidget::setCurrentIndex);
    ui->mPageList->setCurrentRow(0);
    connect(ui->mPeriodCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &InsightsWidget::updateContributors);
    connect(ui->mContributionCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &InsightsWidget::updateContributors);
    connect(ui->mBtnRefresh, &QToolButton::clicked, this, &InsightsWidget::reload);

    loadBranches(mBranchOrTag);
    connect(ui->mBranchCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &InsightsWidget::onBranchChanged);
    loadStats();
}

InsightsWidget::~InsightsWidget()
{
    if (mCancel) *mCancel = true;
    delete ui;
}

std::string InsightsWidget::repoPath(const QString &branchOrTag) const
{
    const QString workingPath = mMainWidget ? mMainWidget->getLocalPath() : QString();
    return GitManager::repoForBranch(workingPath.toStdString(),
        GitManager::getBareRepoPath(mGroupId.toStdString()), branchOrTag.toStdString());
}

void InsightsWidget::loadBranches(const QString &select)
{
    ui->mBranchCombo->blockSignals(true);
    ui->mBranchCombo->clear();

    // Branches of the working folder, then those only published so far.
    const std::string publishedPath = GitManager::getBareRepoPath(mGroupId.toStdString());
    std::vector<std::string> branches, published;
    std::string currentBranch, publishedBranch;
    GitManager::getBranches(repoPath(QString()), branches, currentBranch);
    GitManager::getBranches(publishedPath, published, publishedBranch);
    for (const std::string &branch : published)
        if (std::find(branches.begin(), branches.end(), branch) == branches.end()) branches.push_back(branch);

    const QIcon branchIcon(":/images/git-branch-2.png");
    for (const std::string &branch : branches)
        ui->mBranchCombo->addItem(branchIcon, QString::fromStdString(branch));
    // A tag selected in the Code tab
    if (!select.isEmpty() && ui->mBranchCombo->findText(select) < 0 &&
        GitManager::hasBranchOrTag(repoPath(select), select.toStdString()))
        ui->mBranchCombo->addItem(QIcon(":/images/tag.png"), select);

    int index = ui->mBranchCombo->findText(select);
    if (index < 0) index = ui->mBranchCombo->findText(QString::fromStdString(currentBranch));
    if (index < 0 && ui->mBranchCombo->count() > 0) index = 0;
    ui->mBranchCombo->setCurrentIndex(index);
    mBranchOrTag = ui->mBranchCombo->currentText();
    ui->mBranchCombo->blockSignals(false);
}

void InsightsWidget::setBranchOrTag(const QString &branchOrTag)
{
    if (branchOrTag.isEmpty() || branchOrTag == mBranchOrTag) return;
    loadBranches(branchOrTag);
    loadStats();
}

void InsightsWidget::reload()
{
    loadBranches(mBranchOrTag);
    loadStats();
}

void InsightsWidget::onBranchChanged(int)
{
    mBranchOrTag = ui->mBranchCombo->currentText();
    loadStats();
}

void InsightsWidget::loadStats()
{
    const quint64 requestId = ++mRequestId;
    if (mCancel) *mCancel = true;
    auto cancel = std::make_shared<std::atomic<bool>>(false);
    mCancel = cancel;

    mStats.clear();
    mLinesReady = false;
    showStats();
    ui->mStatusLabel->setText(tr("Reading commits..."));
    ui->mProgressBar->setRange(0, 0);
    ui->mProgressBar->show();

    const std::string path = repoPath(mBranchOrTag);
    const std::string branch = mBranchOrTag.toStdString();
    ui->mPulsePage->setRepository(mMainWidget, mGroupId, path, mBranchOrTag);
    QPointer<InsightsWidget> self(this);

    // Two passes, never on the GUI thread: the commits are read quickly and shown at
    // once, counting the lines compares the files of every commit and takes longer.
    RsThread::async([self, requestId, cancel, path, branch]() {
        const auto canceled = [cancel]() { return cancel->load(); };
        std::vector<GitCommitStat> stats;
        const bool ok = GitManager::getCommitStats(path, branch, stats, canceled);
        if (canceled()) return;
        RsQThreadUtils::postToObject([self, requestId, ok, stats]() {
            if (!self || requestId != self->mRequestId) return;
            self->mStats = stats;
            self->showStats();
            if (ok && !stats.empty()) {
                self->ui->mStatusLabel->setText(tr("Counting changed lines..."));
                return;
            }
            self->ui->mProgressBar->hide();
            self->ui->mStatusLabel->setText(ok ? tr("No commits found.") : tr("Could not read the commit history."));
        }, qApp);
        if (!ok || stats.empty()) return;

        qint64 lastReport = QDateTime::currentMSecsSinceEpoch();
        const bool counted = GitManager::countChangedLines(path, stats, [&](size_t done, size_t total) {
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now - lastReport >= 250) {
                lastReport = now;
                RsQThreadUtils::postToObject([self, requestId, done, total]() {
                    if (!self || requestId != self->mRequestId) return;
                    self->ui->mProgressBar->setRange(0, int(total));
                    self->ui->mProgressBar->setValue(int(done));
                }, qApp);
            }
            return !canceled();
        });
        if (canceled()) return;
        RsQThreadUtils::postToObject([self, requestId, counted, stats]() {
            if (!self || requestId != self->mRequestId) return;
            self->ui->mProgressBar->hide();
            self->ui->mStatusLabel->setText(counted ? QString() : tr("Could not count the changed lines."));
            if (!counted) return;
            self->mStats = stats;
            self->mLinesReady = true;
            self->showStats();
        }, qApp);
    });
}

void InsightsWidget::showStats()
{
    updateContributors();
    updateCommits();
    updateCodeFrequency();
}

void InsightsWidget::updateContributors()
{
    const int kind = ui->mContributionCombo->currentIndex();
    const int months = ui->mPeriodCombo->currentData().toInt();
    const WeekRange range(months > 0 ? QDateTime::currentDateTimeUtc().addMonths(-months).toSecsSinceEpoch()
                                     : firstCommitTime(mStats));

    // The same person: the same email address or the same name. The stats are
    // newest first, so the latest name is shown.
    std::vector<Contributor> people;
    QHash<QString, int> byEmail, byName;
    QVector<qint64> all = range.zeros();
    for (const GitCommitStat &stat : mStats) {
        const int week = range.indexOf(stat.time);
        if (week < 0) continue;
        const QString name = QString::fromStdString(stat.author).trimmed();
        const QString email = QString::fromStdString(stat.email).trimmed();
        const QString emailKey = email.toLower(), nameKey = name.toLower();
        int index = emailKey.isEmpty() ? -1 : byEmail.value(emailKey, -1);
        if (index < 0 && !nameKey.isEmpty()) index = byName.value(nameKey, -1);
        if (index < 0) {
            index = int(people.size());
            people.emplace_back();
            people.back().name = name;
            people.back().email = email;
            people.back().weeks = range.zeros();
        }
        if (!emailKey.isEmpty() && !byEmail.contains(emailKey)) byEmail.insert(emailKey, index);
        if (!nameKey.isEmpty() && !byName.contains(nameKey)) byName.insert(nameKey, index);

        const qint64 values[3] = {1, stat.additions, stat.deletions};
        Contributor &person = people[size_t(index)];
        for (int i = 0; i < 3; ++i) person.totals[i] += values[i];
        person.weeks[week] += values[kind];
        all[week] += values[kind];
    }
    std::stable_sort(people.begin(), people.end(), [kind](const Contributor &a, const Contributor &b) {
        return a.totals[kind] != b.totals[kind] ? a.totals[kind] > b.totals[kind]
                                                : a.totals[Commits] > b.totals[Commits];
    });

    const QColor color = kind == Additions ? ADDITIONS_COLOR : kind == Deletions ? DELETIONS_COLOR : COMMITS_COLOR;
    const QString kindName = ui->mContributionCombo->currentText();
    ui->mContributorsInfoLabel->setText(tr("Contributions per week to %1, excluding merge commits").arg(mBranchOrTag));
    ui->mContributorsChart->setColors(color);
    ui->mContributorsChart->setSeriesNames(kindName);
    ui->mContributorsChart->setData(range.first, all);

    const int shown = qMin(int(people.size()), MAX_CONTRIBUTORS);
    qint64 maximum = 0; // the same scale on all cards
    for (int i = 0; i < shown; ++i)
        for (const qint64 value : people[size_t(i)].weeks) maximum = qMax(maximum, value);

    const int before = mCards.size();
    while (mCards.size() > shown) delete mCards.takeLast();
    while (mCards.size() < shown) mCards.append(new ContributorCard(ui->mContributorsContents));
    for (int i = 0; i < shown; ++i) {
        const Contributor &person = people[size_t(i)];
        mCards.at(i)->setAuthor(person.name, person.email, i + 1);
        mCards.at(i)->setTotals(person.totals[Commits], person.totals[Additions], person.totals[Deletions], mLinesReady);
        mCards.at(i)->setChart(range.first, person.weeks, maximum, color, kindName);
    }
    if (before != shown) {
        mCardColumns = 0; // place the new cards
        layoutCards();
    }
    ui->mMoreLabel->setVisible(int(people.size()) > shown);
    ui->mMoreLabel->setText(tr("Showing the top %1 of %2 contributors.").arg(shown).arg(people.size()));
}

void InsightsWidget::updateCommits()
{
    const WeekRange range(localNow() - 52 * InsightsChart::SECS_PER_WEEK);
    QVector<qint64> commits = range.zeros();
    qint64 total = 0;
    for (const GitCommitStat &stat : mStats) {
        const int week = range.indexOf(stat.time);
        if (week < 0) continue;
        ++commits[week];
        ++total;
    }
    ui->mCommitsInfoLabel->setText(tr("%1 commits to %2 over the last year, excluding merge commits")
                                       .arg(QLocale().toString(total), mBranchOrTag));
    ui->mCommitsChart->setData(range.first, commits);
}

void InsightsWidget::updateCodeFrequency()
{
    const WeekRange range(firstCommitTime(mStats));
    QVector<qint64> additions = range.zeros(), deletions = range.zeros();
    for (const GitCommitStat &stat : mStats) {
        const int week = range.indexOf(stat.time);
        if (week < 0) continue;
        additions[week] += stat.additions;
        deletions[week] += stat.deletions;
    }
    ui->mFrequencyInfoLabel->setText(tr("Additions and deletions per week over the history of %1").arg(mBranchOrTag));
    if (mLinesReady) ui->mFrequencyChart->setData(range.first, additions, deletions);
    else ui->mFrequencyChart->setData(range.first, QVector<qint64>()); // nothing to show yet
}

void InsightsWidget::layoutCards()
{
    const int columns = qMax(1, ui->mContributorsScroll->viewport()->width() / CARD_WIDTH);
    if (columns == mCardColumns) return;
    for (int i = 0; i < qMax(columns, mCardColumns); ++i) ui->mCardsLayout->setColumnStretch(i, i < columns ? 1 : 0);
    for (ContributorCard *card : mCards) ui->mCardsLayout->removeWidget(card);
    for (int i = 0; i < mCards.size(); ++i) {
        ui->mCardsLayout->addWidget(mCards.at(i), i / columns, i % columns);
        mCards.at(i)->show();
    }
    mCardColumns = columns;
}

void InsightsWidget::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    layoutCards();
}

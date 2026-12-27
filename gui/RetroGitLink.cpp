/*******************************************************************************
 * gui/RetroGitLink.cpp                                                        *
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

#include "RetroGitLink.h"
#include "MainWidget.h"
#include "interface/rsGit.h"
#include "services/GitManager.h"

#include "gui/MainWindow.h"
#include "util/qtthreadsutils.h"
#include <retroshare/rsgxsflags.h>
#include <util/rsthreads.h>

#include <QApplication>
#include <QDir>
#include <QPointer>
#include <QRegularExpression>
#include <QStringList>
#include <QTimer>

#include <map>
#include <queue>
#include <set>
#include <string>
#include <vector>

namespace {
const size_t MAX_SCANNED_COMMITS = 20000;
const int MAX_OTHER_COMMITS = 200; // commits without an issue: only the newest

QObject *bugShare()
{
    QObject *link = qApp->findChild<QObject *>("BugShareLink", Qt::FindDirectChildrenOnly);
    int version = 0;
    if (!link || !QMetaObject::invokeMethod(link, "linkVersion", Qt::DirectConnection, Q_RETURN_ARG(int, version)) || version < 1)
        return nullptr;
    return link;
}

struct FoundCommit {
    GitCommitInfo info;
    QStringList issues;
};

// Newest first, but every commit before its parents, whatever its date says.
// The commits can come from two copies of the repository.
std::vector<FoundCommit> sorted(const std::vector<FoundCommit> &commits)
{
    std::map<std::string, size_t> positions;
    for (size_t i = 0; i < commits.size(); ++i) positions[commits[i].info.full_hash] = i;
    std::vector<int> children(commits.size(), 0); // not listed yet
    for (const FoundCommit &commit : commits)
        for (const std::string &parent : commit.info.parents) {
            const auto it = positions.find(parent);
            if (it != positions.end()) ++children[it->second];
        }

    // On equal dates the order of the history walk stays
    const auto older = [&commits](size_t a, size_t b) {
        const int64_t timeA = commits[a].info.time, timeB = commits[b].info.time;
        return timeA != timeB ? timeA < timeB : a > b;
    };
    std::priority_queue<size_t, std::vector<size_t>, decltype(older)> ready(older);
    for (size_t i = 0; i < commits.size(); ++i)
        if (children[i] == 0) ready.push(i);

    std::vector<FoundCommit> result;
    result.reserve(commits.size());
    while (!ready.empty()) {
        const size_t next = ready.top();
        ready.pop();
        result.push_back(commits[next]);
        for (const std::string &parent : commits[next].info.parents) {
            const auto it = positions.find(parent);
            if (it != positions.end() && --children[it->second] == 0) ready.push(it->second);
        }
    }
    return result;
}
}

RetroGitLink::RetroGitLink(MainWidget *mainWidget)
    : QObject(qApp)
    , mMainWidget(mainWidget)
{
    setObjectName("RetroGitLink");
}

void RetroGitLink::requestRepositories()
{
    QPointer<RetroGitLink> self(this);
    RsThread::async([self]() {
        std::vector<RsGitGroup> groups;
        const bool ok = rsGit && rsGit->getGroups(std::list<RsGxsGroupId>(), groups);
        QVariantList repositories;
        for (const RsGitGroup &group : groups) {
            const bool own = IS_GROUP_ADMIN(group.mMeta.mSubscribeFlags);
            if (!own && !IS_GROUP_SUBSCRIBED(group.mMeta.mSubscribeFlags)) continue;
            QVariantMap repository;
            repository["id"] = QString::fromStdString(group.mMeta.mGroupId.toStdString());
            repository["name"] = QString::fromUtf8(group.mMeta.mGroupName.c_str());
            repository["ownerId"] = group.mMeta.mAuthorId.isNull() ? QString() : QString::fromStdString(group.mMeta.mAuthorId.toStdString());
            repository["own"] = own;
            repositories.append(repository);
        }
        QVariantMap result;
        result["ok"] = ok;
        result["repositories"] = repositories;
        RsQThreadUtils::postToObject([self, result]() { if (self) emit self->repositoriesReady(result); }, qApp);
    });
}

void RetroGitLink::requestCommits(const QString &repositoryId, const QString &projectKey)
{
    // The working folder has the commits that are not published yet, RetroGit's copy
    // the received ones that are not pulled yet.
    std::vector<std::string> paths;
    const QString workingPath = mMainWidget->loadRepoLocalPath(repositoryId).trimmed();
    if (!workingPath.isEmpty()) paths.push_back(QDir::cleanPath(workingPath).toStdString());
    paths.push_back(GitManager::getBareRepoPath(repositoryId.toStdString()));

    QPointer<RetroGitLink> self(this);
    RsThread::async([self, repositoryId, projectKey, paths]() {
        // "BUG-5", or "BUG-5-a1b2c3" for an issue whose number was used twice
        const QRegularExpression mention("(?<![A-Za-z0-9])" + QRegularExpression::escape(projectKey) +
                                         "-[1-9][0-9]*(?:-[0-9a-f]{6})?(?![A-Za-z0-9])");
        bool ok = false;
        std::set<std::string> known;
        std::vector<FoundCommit> found;
        for (const std::string &path : paths) {
            int others = 0;
            ok |= GitManager::visitCommits(path, MAX_SCANNED_COMMITS, [&](const GitCommitInfo &info, const std::string &message) {
                QStringList issues;
                if (!projectKey.isEmpty()) {
                    QRegularExpressionMatchIterator matches = mention.globalMatch(QString::fromStdString(message));
                    while (matches.hasNext()) issues << matches.next().captured();
                    issues.removeDuplicates();
                }
                if (issues.isEmpty() && ++others > MAX_OTHER_COMMITS) return;
                if (known.insert(info.full_hash).second) found.push_back({info, issues});
            });
        }

        QVariantList commits;
        for (const FoundCommit &commit : sorted(found)) {
            QVariantMap entry;
            entry["hash"] = QString::fromStdString(commit.info.full_hash);
            entry["title"] = QString::fromStdString(commit.info.message);
            entry["author"] = QString::fromStdString(commit.info.author);
            entry["time"] = static_cast<qlonglong>(commit.info.time);
            entry["issues"] = commit.issues;
            QStringList parents;
            for (const std::string &parent : commit.info.parents) parents << QString::fromStdString(parent);
            entry["parents"] = parents;
            commits.append(entry);
        }
        QVariantMap result;
        result["ok"] = ok;
        result["commits"] = commits;
        RsQThreadUtils::postToObject([self, repositoryId, projectKey, result]() {
            if (self) emit self->commitsReady(repositoryId, projectKey, result);
        }, qApp);
    });
}

void RetroGitLink::openRepository(const QString &repositoryId, const QString &commitHash)
{
    // Later: the caller may be in the middle of an event of its own page.
    QTimer::singleShot(0, mMainWidget, [this, repositoryId, commitHash]() {
        MainWindow::showWindow(mMainWidget);
        mMainWidget->openRepository(repositoryId, commitHash);
    });
}

QVariantList RetroGitLink::issuesIn(const QString &repositoryId, const QString &text)
{
    QVariantList issues;
    if (repositoryId.isEmpty() || text.isEmpty()) return issues;
    if (QObject *link = bugShare())
        QMetaObject::invokeMethod(link, "issuesIn", Qt::DirectConnection, Q_RETURN_ARG(QVariantList, issues),
                                  Q_ARG(QString, repositoryId), Q_ARG(QString, text));
    return issues;
}

void RetroGitLink::openIssue(const QString &repositoryId, const QString &key)
{
    if (QObject *link = bugShare())
        QMetaObject::invokeMethod(link, "openIssue", Qt::DirectConnection, Q_ARG(QString, repositoryId), Q_ARG(QString, key));
}

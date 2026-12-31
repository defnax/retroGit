/*******************************************************************************
 * gui/RetroGitLink.h                                                          *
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

#ifndef RETROGITLINK_H
#define RETROGITLINK_H

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class MainWidget;

/**
 * The connection to other plugins, see docs/PluginLink.md.
 *
 * Other plugins find this object by its name "RetroGitLink" among the children
 * of the application and call it by name with QMetaObject::invokeMethod(). They
 * don't include this header and don't link to RetroGit, so both sides can be
 * built and installed independently. Only Qt value types are exchanged.
 *
 * Never change the meaning or the parameters of an existing function or signal:
 * add a new one and increase linkVersion().
 */
class RetroGitLink : public QObject
{
    Q_OBJECT
public:
    explicit RetroGitLink(MainWidget *mainWidget);

    Q_INVOKABLE int linkVersion() const { return 2; }

    /** Own and subscribed repositories. Answered by repositoriesReady(). */
    Q_INVOKABLE void requestRepositories();

    /** The newest commits of all branches, and the older ones that mention an issue
     *  of the project (e.g. "BUG-5" for the key "BUG"). Answered by commitsReady(). */
    Q_INVOKABLE void requestCommits(const QString &repositoryId, const QString &projectKey);

    /** Show RetroGit with this repository, and one of its commits if a hash is given. */
    Q_INVOKABLE void openRepository(const QString &repositoryId, const QString &commitHash);

    /** Issues of BugShare that the text mentions: maps with key, summary and status.
     *  Empty if BugShare is not installed or no project belongs to the repository. */
    static QVariantList issuesIn(const QString &repositoryId, const QString &text);
    /** Show an issue in BugShare. */
    static void openIssue(const QString &repositoryId, const QString &key);

signals:
    /** ok (bool) and repositories: maps with id, name, ownerId and own (bool). */
    void repositoriesReady(const QVariantMap &result);
    /** ok (bool, false if there is no downloaded repository) and commits, newest first
     *  and every commit before its parents: maps with hash, title, author, time (seconds
     *  since 1970), issues (list of keys) and parents (list of hashes, since version 2). */
    void commitsReady(const QString &repositoryId, const QString &projectKey, const QVariantMap &result);
    /** Repositories or commits may have changed: request them again. */
    void changed();

private:
    MainWidget *mMainWidget;
};

#endif // RETROGITLINK_H

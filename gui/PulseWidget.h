/*******************************************************************************
 * gui/PulseWidget.h                                                           *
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


#ifndef PULSEWIDGET_H
#define PULSEWIDGET_H

#include <QString>
#include <QVector>
#include <QWidget>
#include <string>
#include "services/GitManager.h"

namespace Ui {
class PulseWidget;
}

class MainWidget;

/** Pulse page of the Insights tab: what happened in the repository recently. */
class PulseWidget : public QWidget
{
    Q_OBJECT

public:
    explicit PulseWidget(QWidget *parent = nullptr);
    ~PulseWidget();

    /** Show a branch of the repository stored in repoPath. */
    void setRepository(MainWidget *mainWidget, const QString &groupId, const std::string &repoPath, const QString &branchOrTag);

public slots:
    void reload();

private:
    /** A pull request that was opened, merged or closed in the period. */
    struct Entry {
        QString id;
        QString title;
        std::string authorId;
        int number;
        qint64 time;   // 0: unknown
    };
    struct Result {
        GitActivity activity;
        bool gitOk = false;
        bool messagesOk = false;
        QVector<Entry> merged, open, closed;
        int updates = 0;
    };
    void showResult(const Result &result);
    QString section(const QVector<Entry> &entries, const QString &title, const QString &icon, const QString &when) const;

    Ui::PulseWidget *ui;
    MainWidget *mMainWidget = nullptr;
    QString mGroupId;
    QString mBranchOrTag;
    std::string mRepoPath;
    quint64 mRequestId = 0; // newer requests win
};

#endif // PULSEWIDGET_H

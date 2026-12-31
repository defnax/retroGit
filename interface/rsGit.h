/*******************************************************************************
 * interface/rsGit.h                                                           *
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

#ifndef INTERFACE_RS_GIT_H
#define INTERFACE_RS_GIT_H

#include <retroshare/rsevents.h>
#include <retroshare/rsgxscommon.h> // For RsGxsMeta
#include <retroshare/rsgxsifacetypes.h>
#include <retroshare/rstypes.h>
#include <stdint.h>
#include <string>
#include <vector>


#include <QString>
#include <QVariantMap>


class RsGit;
extern RsGit *rsGit;

static const uint32_t CONFIG_TYPE_RetroGit_PLUGIN = 0xe001;

/* RetroShare links:
 *   retroshare://git?name=<text>&id=<repository>[&data=<signed repository group, base64>]
 *                    [&commit=<sha1>][&pr=<pull request message id>]  */
constexpr const char *RETROGIT_LINK_HOST   = "git";
constexpr const char *RETROGIT_LINK_NAME   = "name";
constexpr const char *RETROGIT_LINK_ID     = "id";
constexpr const char *RETROGIT_LINK_DATA   = "data";
constexpr const char *RETROGIT_LINK_COMMIT = "commit";
constexpr const char *RETROGIT_LINK_PR     = "pr";

/** Largest pack sent inside a GXS message; bigger packs are attached as files.
 *  Keeps every RetroGit message well below RetroShare's 262143 byte item limit. */
static const size_t RETROGIT_MAX_INLINE_PACK = 180000;
// Published packs stay shared (anonymous routing) this long, by the publisher and
// by everyone who downloaded them: longer than GXS keeps the update messages (~1 year).
static const uint32_t RETROGIT_PACK_SHARE_PERIOD = 3600 * 24 * 730;
/** Longest pull request description accepted for publication. */
static const size_t RETROGIT_MAX_DESCRIPTION = 16000;

/**
 * @brief Data structure representing a RetroGit Group (Repository)
 */
struct RsGitGroup : public RsGxsGenericGroupData
{
      std::string mGroupName;
      std::string mGroupDescription;
    RsGxsGroupId mUpstreamGroupId;
    // Versioned JSON milestone definitions and PR assignments, signed with the group.
    std::string mMilestones;
};

struct RsGitUpdate
{
    RsMsgMetaData mMeta;
    std::string mPackfileData;
    std::map<std::string, std::string> mRefUpdates;
    std::vector<RsGxsFile> mFiles;
};

struct RsGitPullRequest
{
    RsMsgMetaData mMeta;
    std::string mTitle;
    std::string mDescription;
    std::string mTargetBranch;
    std::string mSourceBranch;
    std::string mPackfileData;
    uint32_t mStatus = 0;
    rstime_t mStatusTs = 0; // when it was closed or merged (0: open or unknown), not published
    RsGxsGroupId mSourceGroupId;
    std::string mSourceCommit;

    std::string sourceRef() const {
        return mSourceCommit.empty() ? mSourceBranch
            : "refs/retrogit/pull/" + mMeta.mMsgId.toStdString();
    }
    std::vector<RsGxsFile> mFiles;
};

enum class RsGitEventCode: uint8_t
{
    UNKNOWN                       = 0x00,  // event not recognized
    NEW_GIT                       = 0x01,  // emitted when new git is received
    NEW_POST                      = 0x02, // this event happens when there is a new commit
    SUBSCRIBE_STATUS_CHANGED      = 0x03, // this event happens when we subscribe a git repository
    POST_UPDATED                  = 0x04, // this event happens when there is any change to a commit
    GIT_UPDATED                   = 0x05, // this event happens when there is any change to the git account
    READ_STATUS_CHANGED           = 0x06, // existing message has been read or set to unread
    CLONE_STATUS_CHANGED          = 0x07  // clone progress/result status
};

struct RsGitEvent : RsEvent
{
    RsGitEvent(RsEventType type)
      : RsEvent(type),
      mGitEventCode(RsGitEventCode::UNKNOWN),
      mCloneSuccess(false) {}

    RsGitEventCode mGitEventCode;
    RsGxsGroupId mGitGroupId;
    RsGxsMessageId mGitMsgId;

    // Clone status tracking fields
    std::string mCloneStatus;
    bool mCloneSuccess;
    uint64_t mCloneBytesReceived = 0;
    uint64_t mCloneBytesTotal = 0;
};

class RsGit
{
public:
    virtual ~RsGit() {}

    virtual bool requestOfflineClone(const RsGxsGroupId &groupId, const std::string &localPath) = 0;
    virtual bool requestOfflinePull(const RsGxsGroupId &groupId, const std::string &localPath) = 0;

    /** RetroShare link to a repository (like RsGxsChannels::exportChannelLink()).
     *  With includeGxsData the link carries the signed repository group, so a
     *  receiver can add the repository before GXS has synchronized it. */
    virtual bool exportGitLink(std::string &link, const RsGxsGroupId &groupId, bool includeGxsData, std::string &errMsg) = 0;
    /** Add the repository carried by a link (or by its bare base64 data). It is
     *  validated like a repository received from the network. */
    virtual bool importGitLink(const std::string &link, RsGxsGroupId &groupId, std::string &errMsg) = 0;

    /** Return true while a clone for this repository is still transferring or being written. */
    virtual bool isCloneInProgress(const RsGxsGroupId &groupId) = 0;

    /**
    * @brief Create a new RetroGit group/repository.
    * @param[out] token A token to track the progress of the creation.
    * @param[in] group The group data to be published.
    * @return true if the request was successfully queued.
    */
    virtual bool createGroup(uint32_t &token, RsGitGroup &group) = 0;
    virtual bool updateGroup(uint32_t &token, RsGitGroup &group) = 0;

    // Blocking Interfaces.
    virtual bool createGroup(RsGitGroup &group) = 0;
    virtual bool updateGroup(RsGitGroup &group) = 0;
    virtual bool updateMilestones(const RsGxsGroupId &groupId, const std::string &expected, const std::string &data) = 0;

    /**
     * @brief Publish a Git Push/Update (Packfile + Refs) to a Repository.
     */
    virtual bool publishGitUpdate(uint32_t &token, RsGitUpdate &update) = 0;

    /**
     * @brief Publish a Pull Request to a Repository.
     */
    virtual bool preparePullRequest(const RsGitPullRequest &pr) = 0;

    virtual bool publishPullRequest(uint32_t &token, RsGitPullRequest &pr) = 0;

    /**
     * @brief Close or update status of a Pull Request.
     */
    virtual bool closePullRequest(uint32_t &token, const RsGxsGroupId &groupId, const RsGxsMessageId &msgId, uint32_t status) = 0;

    virtual bool getGroups(const std::list<RsGxsGroupId> &groupIds,std::vector<RsGitGroup> &groups) = 0;

    /**
     * @brief Retrieve all push updates (commits/packfiles metadata) for a group.
     */
    virtual bool getUpdates(const RsGxsGroupId &groupId, std::vector<RsGitUpdate> &updates) = 0;

    /**
     * @brief Retrieve all pull requests for a group.
     */
    virtual bool getPullRequests(const RsGxsGroupId &groupId, std::vector<RsGitPullRequest> &pullRequests) = 0;

    /**
     * @brief Manually unpack a downloaded packfile and update refs.
     */
    virtual bool unpackUpdate(const RsGxsGroupId &groupId, const RsGxsMessageId &msgId, const RsFileHash &fileHash, const std::map<std::string, std::string> &refUpdates) = 0;

    /**
    * @brief Set the processed status of a message (commit/issue)
    * @param msgId The Group ID and Message ID pair
    * @param processed True to mark as processed, false for unprocessed
    * @return true if successful
    */
    virtual bool setMessageProcessedStatus(const RsGxsGrpMsgIdPair &msgId, bool processed) = 0;

    /**
    * @brief Async set the processed status of a message
    * @param token Request token
    * @param msgId The Group ID and Message ID pair
    * @param processed True to mark as processed, false for unprocessed
    */
    virtual void setMessageProcessedStatus(uint32_t &token, const RsGxsGrpMsgIdPair &msgId, bool processed) = 0;

    /**
    * @brief Subscribe or unsubscribe to a RetroGit group
    * @param token Request token
    * @param groupId ID of the group
    * @param subscribe True to subscribe, false to unsubscribe
    * @return true if successful
    */
    virtual bool subscribeToGroup(uint32_t &token, const RsGxsGroupId &groupId,bool subscribe) = 0;

    /**
    * @brief Blocking/Simplified subscribe or unsubscribe to a RetroGit group
    * @param groupId ID of the group
    * @param subscribe True to subscribe, false to unsubscribe
    * @return true if successful
    */
    virtual bool subscribe(const RsGxsGroupId &groupId, bool subscribe) = 0;

    /**
    * @brief Set the read status of a message (commit/issue)
    * @param msgId The Group ID and Message ID pair
    * @param read True to mark as read, false for unread
    * @return true if successful
    */
    virtual bool setMessageReadStatus(const RsGxsGrpMsgIdPair &msgId,bool read) = 0;
    virtual void setMessageReadStatus(uint32_t &token,const RsGxsGrpMsgIdPair &msgId,bool read) = 0;

    virtual bool getGitStatistics(GxsServiceStatistic &stats) = 0;
};

#endif // INTERFACE_RS_GIT_H

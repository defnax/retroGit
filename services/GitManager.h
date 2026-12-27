/*******************************************************************************
 * gui/GitManager.h                                                          *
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

#ifndef GITMANAGER_H
#define GITMANAGER_H

#include <string>
#include <map>
#include <vector>
#include <set>
#include <functional>
#include <cstdint>
#include <git2.h>

struct GitCommitInfo {
    std::string hash;
    std::string message;
    std::string author;
    std::string date;
    std::string full_hash;
    std::string email;
    int64_t time = 0; // author time, seconds since epoch
    std::vector<std::string> parents; // full hashes (filled by getCommitLog)
};

/** Numbers of one commit for the statistics of a branch. */
struct GitCommitStat {
    std::string id; // full hash
    std::string author;
    std::string email;
    int64_t time = 0; // clock of the author (UTC offset added), like GitHub counts the weeks
    int64_t additions = 0; // filled by countChangedLines
    int64_t deletions = 0;
};

/** What happened in a repository since some time, like GitHub's Pulse page. */
struct GitActivity {
    struct Author {
        std::string name;
        std::string email;
        size_t commits = 0;
    };
    std::vector<Author> authors; // of the branch, most commits first
    size_t commits = 0;          // of the branch, without merge commits
    size_t allCommits = 0;       // of all branches, without merge commits
    size_t files = 0;            // changed between the start of the period and now
    size_t additions = 0;
    size_t deletions = 0;
};

struct GitDiffLine {
    char origin;
    std::string text;
};

struct GitLocalChange {
    std::string path;
    char status; // '+', '-', '~', '?'
    std::string color_hex;
};

struct GitCommitFileChange {
    std::string path;
    char status; // '+', '-', '~', '?'
};

class GitManager
{
public:
    /** Progress report for long operations: stage name, current, total (0 = unknown).
     *  Return false to cancel. Called from the thread doing the work. */
    typedef std::function<bool(const char *stage, uint64_t current, uint64_t total)> ProgressFn;

    /** Branches and tags (refs/heads, refs/tags) with their target ids. Cheap. */
    static bool getPublishableRefs(const std::string& repoPath, std::map<std::string, std::string>& refs);

    /** Build a pack of all branches and tags, omitting what 'known' commits contain,
     *  and stream it into outPath. Uses all CPU cores. Meant for large repositories. */
    static bool createPackfileToFile(const std::string& repoPath, const std::string& outPath,
                                     std::map<std::string, std::string>& outRefUpdates,
                                     const std::set<std::string>& known, uint64_t *outSize,
                                     const ProgressFn& progress = ProgressFn(), bool *canceled = nullptr);

    /**
     * @brief Initialize libgit2. Must be called once before using any Git features.
     */
    static bool init();
    static bool setReviewRef(const std::string& repoPath, const std::string& ref, const std::string& commit);
    static bool materializeForkBranches(const std::string& path);
    static bool configureFork(const std::string& localPath, const std::string& forkPath, const std::string& upstreamPath);
    static bool canFastForward(const std::string& repoPath, const std::string& source, const std::string& target, std::string* reason = nullptr);


    /**
     * @brief Shutdown libgit2 and free resources.
     */
    static void shutdown();

    /**
     * @brief Initialize a new Git repository at the given path.
     */
    static bool initRepository(const std::string& repoPath, bool isBare = true, std::string* errorMessage = nullptr);

    /**
     * @brief Check if the directory is a valid Git repository.
     */
    static bool isValidRepository(const std::string& repoPath, std::string* errorMessage = nullptr);

    /**
     * @brief Get the absolute bare repository path inside RsAccounts::AccountDirectory.
     */
    static std::string getBareRepoPath(const std::string& groupId);

    /**
     * @brief Clone a bare repository to a local working directory.
     */
    static bool cloneRepository(const std::string& bareRepoPath, const std::string& localPath);

    /**
     * @brief Pull changes from origin into a local working directory.
     */
    static bool pullRepository(const std::string& localPath, const std::string& sourcePath = "", std::string* errorMessage = nullptr, const std::string& expectedBranch = "");
    static bool hasCommit(const std::string& path, const std::string& commit);
    static std::set<std::string> knownTips(const std::string& path);
    /** HEAD commit id of the repository, or an empty string. Cheap; used to detect changes. */
    static std::string headCommit(const std::string& path);
    /** True if 'ancestor' equals 'descendant' or is part of its history. */
    static bool isAncestorOrSelf(const std::string& path, const std::string& ancestor, const std::string& descendant);
    /** Return the subset of candidate object ids that exist in the repository (opens it once). */
    static std::set<std::string> filterExistingCommits(const std::string& path, const std::set<std::string>& candidates);
    /** Point branches/tags at already imported commits once their history is complete. */
    static bool applyRefUpdates(const std::string& repoPath, const std::map<std::string, std::string>& refUpdates);
    /** Format a git timestamp safely ("" when it cannot be represented). */
    static std::string formatTime(int64_t when);
    /** True for a relative path without '.', '..', drive or root components. */
    static bool isSafeRelativePath(const std::string& path);

    /**
     * @brief Commit all changes in the working directory.
     */
    static bool commitChanges(const std::string& repoPath, const std::string& commitMessage, const std::string& authorName, const std::string& authorEmail, const std::string& targetBranch = "");

    /**
     * @brief Discard all local changes in the working directory.
     */
    static bool discardLocalChanges(const std::string& repoPath);

    /**
     * @brief Check out a local branch.
     */
    static bool checkoutBranch(const std::string& repoPath, const std::string& branchName);
    /** True when branchOrTag names a branch or tag of the repository. */
    static bool hasBranchOrTag(const std::string& repoPath, const std::string& branchOrTag);
    /** The repository to read branchOrTag from: the working folder when it has it,
     *  otherwise RetroGit's copy (e.g. a branch published after the clone). */
    static std::string repoForBranch(const std::string& workingPath, const std::string& barePath,
                                     const std::string& branchOrTag);

    /**
     * @brief Create a new branch pointing to a source branch.
     */
    static bool createBranch(const std::string& repoPath, const std::string& branchName, const std::string& sourceBranch);

    /**
     * @brief Merge a source branch into a target branch (fast-forward reference update).
     */
    static bool mergeBranch(const std::string& repoPath, const std::string& sourceBranch, const std::string& targetBranch);
    static bool rebaseBranch(const std::string& repoPath, const std::string& upstreamPath,
                             const std::string& branchName, const std::string& upstreamBranch,
                             std::string* errorMessage = nullptr);

    /**
     * @brief Check if a source branch has already been merged into a target branch.
     */
    static bool isBranchMerged(const std::string& repoPath, const std::string& sourceBranch, const std::string& targetBranch);


    /**
     * @brief Retrieve the commit log from the repository.
     */
    static bool getCommitLog(const std::string& repoPath, std::vector<GitCommitInfo>& commits, const std::string& branchOrTag = "");
    /** Newest commit that changed each of these files and each folder containing
     *  them (like GitHub's file list), walking at most maxCommits commits back from
     *  branchOrTag. Paths not found in that range are left out. */
    static bool getLastCommits(const std::string& repoPath, const std::string& branchOrTag,
                               const std::vector<std::string>& files,
                               std::map<std::string, GitCommitInfo>& lastCommits,
                               const std::function<bool()>& canceled = nullptr, size_t maxCommits = 20000);

    /**
     * @brief Commit history of a branch/tag, newest first (by commit time).
     * @param skip       number of matching commits to skip (paging)
     * @param limit      maximum number of commits to return (0 = only count)
     * @param author     if not empty, only commits whose author name or email equals it
     * @param total      if set, receives the number of matching commits
     * @param authors    if set, receives all author names of the branch (ignores the filter)
     */
    static bool getCommitHistory(const std::string& repoPath, std::vector<GitCommitInfo>& commits,
                                 const std::string& branchOrTag, size_t skip, size_t limit,
                                 const std::string& author = "", size_t* total = nullptr,
                                 std::set<std::string>* authors = nullptr);

    /** All commits of a branch or tag without merge commits, newest first. */
    static bool getCommitStats(const std::string& repoPath, const std::string& branchOrTag,
                               std::vector<GitCommitStat>& stats,
                               const std::function<bool()>& canceled = nullptr);
    /** Count the added and deleted lines of each commit. Slow for a long history; the
     *  results are remembered until RetroShare quits. 'progress' returns false to stop. */
    static bool countChangedLines(const std::string& repoPath, std::vector<GitCommitStat>& stats,
                                  const std::function<bool(size_t done, size_t total)>& progress = nullptr);

    /** Commits and changes of a branch or tag committed at or after 'since' (seconds
     *  since epoch). Only reads the recent part of the history. */
    static bool getActivity(const std::string& repoPath, const std::string& branchOrTag,
                            int64_t since, GitActivity& activity);

    /** Visit the commits of all branches, newest first, with their complete message.
     *  Stops after maxCommits. Returns false if the repository can't be read. */
    static bool visitCommits(const std::string& repoPath, size_t maxCommits,
                             const std::function<void(const GitCommitInfo& commit, const std::string& message)>& visit);

    /**
     * @brief Retrieve all commit SHAs present in the repository (across all references).
     */
    static bool getAllCommitShas(const std::string& repoPath, std::set<std::string>& shas);

    /**
     * @brief Retrieve a flat list of all files in the HEAD commit tree (or selected refName).
     */
    static bool getRepoFiles(const std::string& repoPath, std::vector<std::string>& files, const std::string& refName = "");

    /**
     * @brief Retrieve the list of all local branches and the current branch name.
     */
    static bool getBranches(const std::string& repoPath, std::vector<std::string>& branches, std::string& currentBranch);

    /**
     * @brief Retrieve the list of all tags.
     */
    static bool getTags(const std::string& repoPath, std::vector<std::string>& tags);

    /**
     * @brief Retrieve detailed info about a specific commit, including author, title, body, date and changed files.
     */
    static bool getCommitDetails(const std::string& repoPath, const std::string& commitHash,
                                 std::string& authorName, std::string& authorEmail,
                                 std::string& summary, std::string& body,
                                 std::string& date, std::vector<GitCommitFileChange>& changedFiles);

    /**
     * @brief Retrieve the diff of a specific file inside a commit.
     */
    static bool getFileDiff(const std::string& repoPath, const std::string& commitHash,
                            const std::string& relativePath, std::vector<GitDiffLine>& diffLines);

    /**
     * @brief Unpack a received packfile into the local bare repository and update references.
     * @param repoPath Path to the local repository
     * @param packfileData The raw bytes of the Git packfile
     * @param refUpdates A map of refnames to new commit SHAs
     */
    static bool unpackPackfile(const std::string& repoPath, const std::string& packfileData, const std::map<std::string, std::string>& refUpdates);

    /**
     * @brief Unpack a received packfile file into the local bare repository and update references.
     */
    static bool unpackPackfileFromFile(const std::string& repoPath, const std::string& packfilePath, const std::map<std::string, std::string>& refUpdates,
                                       const ProgressFn& progress = ProgressFn());

    /**
     * @brief Create a packfile for a specific reference (branch).
     */
    static bool createPackfileForRef(const std::string& repoPath, const std::string& refName, std::string& outPackfileData, std::map<std::string, std::string>& outRefUpdates, const std::set<std::string>& known = {});


    /**
     * @brief Retrieve uncommitted changes in the repository.
     */
    static bool getLocalChanges(const std::string& repoPath, std::vector<GitLocalChange>& changes);

    /**
     * @brief Extract a file from the repository's HEAD tree (or selected refName) to a destination path.
     */
    static bool extractFile(const std::string& repoPath, const std::string& relativePath, const std::string& destPath, const std::string& refName = "");

    /**
     * @brief Retrieve commits between source branch and target branch.
     */
    static bool getCommitsBetweenBranches(const std::string& repoPath, const std::string& sourceBranch, const std::string& targetBranch, std::vector<GitCommitInfo>& commits);

    /**
     * @brief Retrieve list of changed files between source branch and target branch.
     */
    static bool getPRChangedFiles(const std::string& repoPath, const std::string& sourceBranch, const std::string& targetBranch, std::vector<GitCommitFileChange>& changedFiles);

    /**
     * @brief Retrieve patch diff lines for a file between source branch and target branch.
     */
    static bool getPRFileDiff(const std::string& repoPath, const std::string& sourceBranch, const std::string& targetBranch, const std::string& relativePath, std::vector<GitDiffLine>& diffLines);
};

#endif // GITMANAGER_H

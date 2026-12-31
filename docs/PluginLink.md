# Link between RetroGit and BugShare

RetroGit and BugShare can work together, but neither needs the other. Nothing in RetroShare has to change for it.

- BugShare shows the commits of the repository that belongs to a project, and on every issue the commits that mention it.
- RetroGit shows the issues that a commit mentions below its title. A click opens the issue in BugShare.

A commit mentions an issue if its message contains the key in the same letters, such as `BUG-5`.

## How it works

Every plugin creates one `QObject` as a child of the application: `RetroGitLink` and `BugShareLink`. The other plugin looks for it by name while RetroShare runs, calls it by name with `QMetaObject::invokeMethod()` and connects to its signals by name.

No plugin includes a header of the other or links to its library. If one is missing, or is too old to have the link, the other hides the feature.

## RetroGitLink, version 2

| Function | Result |
| --- | --- |
| `int linkVersion()` | `2` |
| `requestRepositories()` | signal `repositoriesReady(QVariantMap)`: `ok`, `repositories` (`id`, `name`, `ownerId`, `own`) |
| `requestCommits(QString repositoryId, QString projectKey)` | signal `commitsReady(QString repositoryId, QString projectKey, QVariantMap)`: `ok`, `commits` (`hash`, `title`, `author`, `time`, `issues`, and since version 2 `parents`) |
| `openRepository(QString repositoryId, QString commitHash)` | shows RetroGit; the hash can be empty |

Commits come newest first, but always before their parents. `parents` has the hashes of the parents, which can be missing in the list.

The signal `changed()` says that repositories or commits may have changed.

## BugShareLink, version 1

| Function | Result |
| --- | --- |
| `int linkVersion()` | `1` |
| `QVariantList issuesIn(QString repositoryId, QString text)` | known issues that the text mentions (`key`, `summary`, `status`) |
| `bool openIssue(QString repositoryId, QString key)` | shows BugShare; `false` if there is no such issue |

## Rules that keep it stable

- Exchange only Qt value types: text, numbers, lists and maps. Never pointers or own classes.
- Never change or remove a function, signal or map entry. Add a new one and increase `linkVersion()`.
- Call the link only from the GUI thread. Slow work answers with a signal.
- Treat every text as untrusted, because it comes from other people.

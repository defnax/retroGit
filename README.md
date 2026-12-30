# RetroShare Git Plugin

RetroGit is a decentralized Git collaboration plugin for RetroShare.

# Features

- Create and initialize local Git repositories.
- Clone repositories from RetroShare peers.
- Publish commits and branches through GXS.
- Synchronize repository updates without a central server.
- Fork another user’s repository.
- Create branches and commit local changes.
- Rebase a fork onto the upstream repository.
- Create, review, merge, and close pull requests.
- Publish [repository milestones](docs/Milestones.md) with pull-request assignments and completion tracking.
- View commit history, changed files, and diffs.
- Show repository insights: pulse, contributors, commits per week, and code frequency.
- Download repository packs and update working folders.
- Show repository, commit, pull-request, and notification status.
- Display author identities and avatars from RetroShare.
- Work together with the [BugShare](docs/PluginLink.md) plugin, if it is installed: show the issues that a commit mentions.
- Transfer repositories only through signed GXS updates and their attached packs.
- Optional debug logging for diagnosing synchronization and pull-request issues.

# Dependencies 

### Install package dependencies:

#### Debian / Ubuntu / Linux Mint
	sudo apt install libgit2 libgit2-dev

#### Windows
	pacman -S mingw-w64-x86_64-libgit2        (MINGW64 shell)
	pacman -S mingw-w64-ucrt-x86_64-libgit2   (UCRT64 shell)

# Build and install

Build RetroShare first and install the [dependencies](#dependencies). Then clone RetroGit into `RetroShare/plugins/` and build it:

```bash
cd ${YOUR_DIR}/RetroShare/plugins/
git clone https://github.com/defnax/retroGit.git RetroGit
cd RetroGit
qmake
make
```

### Build with CMake

With CMake, RetroGit is built together with RetroShare. The folder must be named `RetroGit`, and `RetroShare/plugins/CMakeLists.txt` must contain this line inside `if(RS_GUI)`:

```cmake
add_subdirectory(RetroGit)
```

Configure RetroShare as described in its `BUILD-cmake.md`, with `-DRS_PLUGINS=ON`, then build:

```bash
cd ${YOUR_DIR}/RetroShare/
cmake -G Ninja -B Build-cmake -S . -DRS_GUI=ON -DRS_PLUGINS=ON [other options from BUILD-cmake.md]
cmake --build Build-cmake --target RetroGit
```

The plugin is built in `Build-cmake/plugins/` instead of `lib/`.

- On Windows, `-DRS_LIBRETROSHARE_STATIC=OFF -DRS_LIBRETROSHARE_SHARED=ON` is required. In the UCRT64 shell, install `mingw-w64-ucrt-x86_64-libgit2`.
- RetroGit supports Qt6, but VOIP and FeedReader do not yet. For a Qt6 build, comment out their `add_subdirectory()` lines.

### Install

The plugin is built in the `lib` folder. Copy it to the extensions folder of RetroShare and restart RetroShare:

| System | File | Copy to |
| --- | --- | --- |
| Windows | `lib/RetroGit.dll` | `%APPDATA%\RetroShare\extensions6`, or `Data\extensions6` in the portable version |
| Linux | `lib/libRetroGit.so` | `~/.retroshare/extensions6` |
| macOS | `lib/libRetroGit.dylib` | `~/.retroshare/extensions6` |

On Windows, RetroGit also needs `libgit2-1.9.dll` (the number depends on your libgit2 version) and the DLLs that libgit2 uses. If they are missing, RetroShare cannot load the plugin. Copy them from `C:\msys64\mingw64\bin` to the folder of `RetroShare.exe`, not to `extensions6`. This command in the MSYS2 MinGW 64-bit shell lists all DLLs the plugin uses from there; copy the ones that RetroShare does not have yet:

```bash
ldd lib/RetroGit.dll | grep -i mingw64
```

Allow the plugin if RetroShare asks for it. You will see the Git logo in the main toolbar.

# Usage:

RetroGit must be installed and enabled on both clients. Subscribe to a repository,
then clone it: RetroGit rebuilds it from the owner's signed GXS updates and the packs
they reference, so the owner does not need to be online. The owner must commit and
Push / Publish before subscribers can clone. Large packs are attached to updates and
downloaded with RetroShare file transfer; each pack is checked against the hash in the
signed update.
Repository packs can be downloaded separately from the Pushes / Packs tab.
When the repository owner publishes new commits, RetroGit notifies you. Select the repository and click Sync / Pull to update your local files.

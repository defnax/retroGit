################################################################################
# plugins/RetroGit/CMakeLists.txt                                              #
# Copyright (C) 2026, RetroShare team <retroshare.project@gmail.com>           #
#                                                                              #
# This program is free software: you can redistribute it and/or modify         #
# it under the terms of the GNU Affero General Public License as               #
# published by the Free Software Foundation, either version 3 of the           #
# License, or (at your option) any later version.                              #
#                                                                              #
# This program is distributed in the hope that it will be useful,              #
# but WITHOUT ANY WARRANTY; without even the implied warranty of               #
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the                #
# GNU Affero General Public License for more details.                          #
#                                                                              #
# You should have received a copy of the GNU Affero General Public License     #
# along with this program.  If not, see <https://www.gnu.org/licenses/>.       #
################################################################################

cmake_minimum_required(VERSION 3.18)
project(RetroGitPlugin LANGUAGES C CXX)

# The plugin shares C++ classes with RetroShare, so it has to be compiled with
# the same Qt, definitions and headers. It is therefore built as part of the
# RetroShare tree (see README.md), like FeedReader and VOIP.
if(NOT TARGET retroshare OR NOT TARGET retroshare-gui)
	message(FATAL_ERROR
		"RetroGit can not be configured on its own. Put it in "
		"RetroShare/plugins/RetroGit, add add_subdirectory(RetroGit) to "
		"RetroShare/plugins/CMakeLists.txt and configure the RetroShare root "
		"directory with -DRS_GUI=ON -DRS_PLUGINS=ON.")
endif()

# --- Dependencies ---
# Same probe as retroshare-gui/CMakeLists.txt: plugin and GUI must use the same Qt.
find_package(Qt6 QUIET COMPONENTS Core)
if(Qt6_FOUND)
	set(QT_VERSION_MAJOR 6)
else()
	set(QT_VERSION_MAJOR 5)
endif()
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Core Gui Widgets REQUIRED)
if(QT_VERSION_MAJOR EQUAL 6)
	# used by RetroShare GUI headers
	find_package(Qt6 COMPONENTS Core5Compat REQUIRED)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBGIT2 REQUIRED IMPORTED_TARGET libgit2)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# --- RetroGit own version ---
# Version numbers are in retrogit_version.h.in, which is shared with qmake; only
# the git commit is filled in here.
set(RETROGIT_GIT_REV 0000000)
# Without an own .git, git would report the commit of the RetroShare tree.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
	find_package(Git QUIET)
	if(GIT_FOUND)
		execute_process(
			COMMAND ${GIT_EXECUTABLE} rev-parse HEAD
			WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
			OUTPUT_VARIABLE RETROGIT_GIT_SHA
			OUTPUT_STRIP_TRAILING_WHITESPACE
			ERROR_QUIET )
		if(RETROGIT_GIT_SHA MATCHES "^[0-9a-f]+$")
			string(SUBSTRING "${RETROGIT_GIT_SHA}" 0 7 RETROGIT_GIT_REV)
		endif()

		# re-run cmake on the next build after a commit, pull or checkout
		foreach(git_file HEAD logs/HEAD)
			execute_process(
				COMMAND ${GIT_EXECUTABLE} rev-parse --git-path ${git_file}
				WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
				OUTPUT_VARIABLE git_path
				OUTPUT_STRIP_TRAILING_WHITESPACE
				ERROR_QUIET )
			get_filename_component(git_path "${git_path}" ABSOLUTE
				BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
			if(EXISTS "${git_path}" AND NOT IS_DIRECTORY "${git_path}")
				set_property(DIRECTORY APPEND PROPERTY
					CMAKE_CONFIGURE_DEPENDS "${git_path}")
			endif()
		endforeach()
	endif()
endif()
message(STATUS "RetroGit commit ${RETROGIT_GIT_REV}, Qt ${QT_VERSION_MAJOR}, libgit2 ${LIBGIT2_VERSION}")

# $$RETROGIT_GIT_REV is qmake syntax, configure_file() can not replace it.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS retrogit_version.h.in)
file(READ retrogit_version.h.in RETROGIT_VERSION_H)
string(REPLACE "\r" "" RETROGIT_VERSION_H "${RETROGIT_VERSION_H}") # CRLF checkout
string(REPLACE "$$RETROGIT_GIT_REV" "${RETROGIT_GIT_REV}"
	RETROGIT_VERSION_H "${RETROGIT_VERSION_H}")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/retrogit_version.h"
	CONTENT "${RETROGIT_VERSION_H}")

# --- Sources ---
set(RETROGIT_SOURCES
	RetroGitPlugin.cpp
	services/p3Git.cc
	services/rsGitItems.cc
	services/GitManager.cpp
	gui/MainWidget.cpp
	gui/RetroGitNotify.cpp
	gui/RetroGitLink.cpp
	gui/GitGroupDialog.cpp
	gui/GitCommitDialog.cpp
	gui/GitBranchDialog.cpp
	gui/GitNewPRDialog.cpp
	gui/GitUserNotify.cpp
	gui/GitWidget.cpp
	gui/CodeWidget.cpp
	gui/CommitHistoryWidget.cpp
	gui/PullRequestsWidget.cpp
	gui/MilestonesWidget.cpp
	gui/MilestoneDialog.cpp
	gui/PullRequestDetailsWidget.cpp
	gui/CommitGraph.cpp
	gui/InsightsChart.cpp
	gui/ContributorCard.cpp
	gui/PulseCharts.cpp
	gui/PulseWidget.cpp
	gui/InsightsWidget.cpp
	gui/PushesWidget.cpp
)

set(RETROGIT_HEADERS
	RetroGitPlugin.h
	services/p3Git.h
	services/rsGitItems.h
	services/GitManager.h
	interface/rsGit.h
	gui/MainWidget.h
	gui/RetroGitNotify.h
	gui/RetroGitLink.h
	gui/GitGroupDialog.h
	gui/GitCommitDialog.h
	gui/GitBranchDialog.h
	gui/GitNewPRDialog.h
	gui/GitUserNotify.h
	gui/GitWidget.h
	gui/CodeWidget.h
	gui/CommitHistoryWidget.h
	gui/PullRequestsWidget.h
	gui/MilestonesWidget.h
	gui/MilestoneDialog.h
	gui/PullRequestNumbers.h
	gui/PullRequestDetailsWidget.h
	gui/CommitGraph.h
	gui/InsightsChart.h
	gui/ContributorCard.h
	gui/PulseCharts.h
	gui/PulseWidget.h
	gui/InsightsWidget.h
	gui/PushesWidget.h
)

set(RETROGIT_FORMS
	gui/MainWidget.ui
	gui/GitWidget.ui
	gui/CodeWidget.ui
	gui/CommitHistoryWidget.ui
	gui/PullRequestsWidget.ui
	gui/MilestonesWidget.ui
	gui/MilestoneDialog.ui
	gui/PullRequestDetailsWidget.ui
	gui/ContributorCard.ui
	gui/PulseWidget.ui
	gui/InsightsWidget.ui
	gui/PushesWidget.ui
)

set(RETROGIT_RESOURCES
	gui/RetroGit_images.qrc
	lang/RetroGit_lang.qrc
)

# --- Target ---
add_library(RetroGit MODULE
	${RETROGIT_SOURCES}
	${RETROGIT_HEADERS}
	${RETROGIT_FORMS}
	${RETROGIT_RESOURCES}
)

set_target_properties(RetroGit PROPERTIES
	CXX_STANDARD 17
	CXX_STANDARD_REQUIRED ON
	LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
	RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
)
# Same file names as the qmake build (RetroGit.dll, libRetroGit.so/.dylib), so that a
# new build replaces the old plugin instead of being loaded next to it.
if(WIN32)
	set_target_properties(RetroGit PROPERTIES PREFIX "")
else()
	set_target_properties(RetroGit PROPERTIES PREFIX "lib")
endif()
if(APPLE)
	# RetroShare only accepts plugins named *.dylib there, CMake's default is .so
	set_target_properties(RetroGit PROPERTIES SUFFIX ".dylib")
endif()

# The ui_*.h headers of the GUI are generated while building it.
add_dependencies(RetroGit retroshare-gui)

# --- Links ---
target_link_libraries(RetroGit PRIVATE
	Qt${QT_VERSION_MAJOR}::Core
	Qt${QT_VERSION_MAJOR}::Gui
	Qt${QT_VERSION_MAJOR}::Widgets
	PkgConfig::LIBGIT2
)
if(QT_VERSION_MAJOR EQUAL 6)
	target_link_libraries(RetroGit PRIVATE Qt6::Core5Compat)
endif()

if(WIN32)
	# A DLL must resolve every symbol at link time. On Linux and macOS they are
	# resolved from the running retroshare-gui.
	target_link_libraries(RetroGit PRIVATE retroshare retroshare-gui)

	get_target_property(LIBRETROSHARE_TYPE retroshare TYPE)
	if(LIBRETROSHARE_TYPE STREQUAL "STATIC_LIBRARY")
		message(WARNING
			"libretroshare is built as static library: RetroGit.dll gets its own "
			"copy of rsIdentity, rsFiles, rsEvents, ... which are never set, and "
			"will crash. Configure RetroShare with "
			"-DRS_LIBRETROSHARE_STATIC=OFF -DRS_LIBRETROSHARE_SHARED=ON.")
	endif()
endif()

# --- Definitions ---
# Take over what RetroShare itself is compiled with (RS_EXTRA_VERSION, RS_JSONAPI,
# WINDOWS_SYS, ...) without linking to it.
target_compile_definitions(RetroGit PRIVATE
	$<TARGET_PROPERTY:retroshare,INTERFACE_COMPILE_DEFINITIONS>
	$<TARGET_PROPERTY:retroshare-gui,INTERFACE_COMPILE_DEFINITIONS>
	RS_NO_WARN_DEPRECATED
)

target_compile_options(RetroGit PRIVATE -Wall -Wno-deprecated-declarations)
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 15)
	# RetroShare's bundled RapidJSON has an invalid, unused StringRef assignment
	# operator, which GCC 15 diagnoses before instantiation.
	target_compile_options(RetroGit PRIVATE
		$<$<COMPILE_LANGUAGE:CXX>:-Wno-error=template-body>)
endif()
if(RS_DEVELOPMENT_BUILD)
	target_compile_options(RetroGit PRIVATE -g -O0)
endif()

# --- Includes ---
target_include_directories(RetroGit PRIVATE
	# first, because an in-source qmake build leaves its own retrogit_version.h
	${CMAKE_CURRENT_BINARY_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}
	$<TARGET_PROPERTY:retroshare,INTERFACE_INCLUDE_DIRECTORIES>
	$<TARGET_PROPERTY:retroshare-gui,SOURCE_DIR>/src
	$<TARGET_PROPERTY:retroshare-gui,BINARY_DIR>
)

# --- Installation ---
install(TARGETS RetroGit DESTINATION lib/retroshare/plugins)

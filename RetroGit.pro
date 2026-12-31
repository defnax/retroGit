!include("../Common/retroshare_plugin.pri"): error("Could not include file ../Common/retroshare_plugin.pri")

greaterThan(QT_MAJOR_VERSION, 4) {
	# Qt 5
	QT += widgets
}


############################ RetroGit own version ################################
# Version numbers are in retrogit_version.h.in; the git commit is read here.
RETROGIT_GIT_REV = 0000000
exists($$PWD/.git/HEAD) {
	RETROGIT_GIT_SHA = $$cat($$PWD/.git/HEAD)
	contains(RETROGIT_GIT_SHA, "ref:"): RETROGIT_GIT_SHA = $$cat($$PWD/.git/$$last(RETROGIT_GIT_SHA))
	!isEmpty(RETROGIT_GIT_SHA): RETROGIT_GIT_REV = $$str_member($$RETROGIT_GIT_SHA, 0, 6)
	# re-run qmake on the next "make" after a commit, pull or checkout
	QMAKE_INTERNAL_INCLUDED_FILES += $$PWD/.git/HEAD $$PWD/.git/logs/HEAD
}
QMAKE_SUBSTITUTES += retrogit_version.h.in
INCLUDEPATH += $$OUT_PWD

CONFIG += qt uic qrc resources
DESTDIR = lib
TARGET = RetroGit
CONFIG += c++17

# RetroShare's bundled RapidJSON has an invalid, unused StringRef assignment
# operator. GCC 15 diagnoses it before instantiation; keep the warning visible
# until the parent project's RapidJSON is updated.
win32-g++:greaterThan(QMAKE_GCC_MAJOR_VERSION, 14) {
	QMAKE_CXXFLAGS += -Wno-error=template-body
}

DEPENDPATH  += ../../retroshare-gui/src/temp/ui ../../libretroshare/src
INCLUDEPATH += ../../retroshare-gui/src/temp/ui ../../libretroshare/src
INCLUDEPATH += ../../../Build/retroshare-gui/src/temp/ui
INCLUDEPATH += ../../retroshare-gui/src/retroshare-gui

INCLUDEPATH += ../../rapidjson-1.1.0

#################################### Linux ########################################

linux-* {
	#INCLUDEPATH += /usr/include
	CONFIG += link_pkgconfig
	PKGCONFIG *= libgit2
}

#################################### Windows #####################################

win32 {
	# Use MSYS2 MinGW64 paths for libgit2
	isEmpty(PREFIX_MSYS2) {
		PREFIX_MSYS2 = C:/msys64/mingw64
	}
	
	message(Linking libgit2 from $${PREFIX_MSYS2})
	
	INCLUDEPATH += $${PREFIX_MSYS2}/include
	LIBS        += -L$${PREFIX_MSYS2}/lib -lgit2 -lws2_32 -lwldap32
}

	QMAKE_CXXFLAGS *= -Wall

################################### HEADERS & SOURCES #############################

SOURCES = RetroGitPlugin.cpp               \
          services/p3Git.cc           \
          services/rsGitItems.cc \
          services/GitManager.cpp \
          gui/MainWidget.cpp \
          gui/RetroGitNotify.cpp \
          gui/RetroGitLink.cpp \
          gui/GitGroupDialog.cpp \
          gui/GitCommitDialog.cpp \
          gui/GitBranchDialog.cpp \
          gui/GitNewPRDialog.cpp \
          gui/GitUserNotify.cpp \
          gui/GitWidget.cpp \
          gui/CodeWidget.cpp \
          gui/CommitHistoryWidget.cpp \
          gui/PullRequestsWidget.cpp \
          gui/MilestonesWidget.cpp \
          gui/MilestoneDialog.cpp \
          gui/PullRequestDetailsWidget.cpp \
          gui/CommitGraph.cpp \
          gui/InsightsChart.cpp \
          gui/ContributorCard.cpp \
          gui/PulseCharts.cpp \
          gui/PulseWidget.cpp \
          gui/InsightsWidget.cpp \
          gui/PushesWidget.cpp

HEADERS = RetroGitPlugin.h                 \
          services/p3Git.h            \
          services/rsGitItems.h       \
          services/GitManager.h       \
          interface/rsGit.h \
          gui/MainWidget.h \
          gui/RetroGitNotify.h \
          gui/RetroGitLink.h \
          gui/GitGroupDialog.h \
          gui/GitCommitDialog.h \
          gui/GitBranchDialog.h \
          gui/GitNewPRDialog.h \
          gui/GitUserNotify.h \
          gui/GitWidget.h \
          gui/CodeWidget.h \
          gui/CommitHistoryWidget.h \
          gui/PullRequestsWidget.h \
          gui/MilestonesWidget.h \
          gui/MilestoneDialog.h \
          gui/PullRequestNumbers.h \
          gui/PullRequestDetailsWidget.h \
          gui/CommitGraph.h \
          gui/InsightsChart.h \
          gui/ContributorCard.h \
          gui/PulseCharts.h \
          gui/PulseWidget.h \
          gui/InsightsWidget.h \
          gui/PushesWidget.h

FORMS += \
          gui/MainWidget.ui \
          gui/GitWidget.ui \
          gui/CodeWidget.ui \
          gui/CommitHistoryWidget.ui \
          gui/PullRequestsWidget.ui \
          gui/MilestonesWidget.ui \
          gui/MilestoneDialog.ui \
          gui/PullRequestDetailsWidget.ui \
          gui/ContributorCard.ui \
          gui/PulseWidget.ui \
          gui/InsightsWidget.ui \
          gui/PushesWidget.ui \

RESOURCES = gui/RetroGit_images.qrc
RESOURCES += lang/RetroGit_lang.qrc

TRANSLATIONS += \
    lang/RetroGit_af.ts \
    lang/RetroGit_ar.ts \
    lang/RetroGit_bg.ts \
    lang/RetroGit_ca_ES.ts \
    lang/RetroGit_cs.ts \
    lang/RetroGit_cy.ts \
    lang/RetroGit_da.ts \
    lang/RetroGit_de.ts \
    lang/RetroGit_el.ts \
    lang/RetroGit_es.ts \
    lang/RetroGit_et.ts \
    lang/RetroGit_fi.ts \
    lang/RetroGit_fr.ts \
    lang/RetroGit_ga.ts \
    lang/RetroGit_hr.ts \
    lang/RetroGit_hu.ts \
    lang/RetroGit_it.ts \
    lang/RetroGit_ja_JP.ts \
    lang/RetroGit_ko.ts \
    lang/RetroGit_lt.ts \
    lang/RetroGit_lv.ts \
    lang/RetroGit_mt.ts \
    lang/RetroGit_nb.ts \
    lang/RetroGit_nl.ts \
    lang/RetroGit_pl.ts \
    lang/RetroGit_pt.ts \
    lang/RetroGit_ru.ts \
    lang/RetroGit_sk.ts \
    lang/RetroGit_sl.ts \
    lang/RetroGit_sr.ts \
    lang/RetroGit_sv.ts \
    lang/RetroGit_tr.ts \
    lang/RetroGit_zh_CN.ts \
    lang/RetroGit_zh_TW.ts


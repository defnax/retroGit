/*******************************************************************************
 * RetroGitPlugin.cpp                                                          *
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

#include <iostream>
#include <QTranslator>
#include <QApplication>
#include <QString>
#include <QIcon>
#include <QMessageBox>

#include "RetroGitPlugin.h"
#include "gui/MainWidget.h"
#include "gui/RetroGitNotify.h"
#include <retroshare-gui/RsAutoUpdatePage.h>
#include <gxs/rsgds.h>
#include <gxs/rsdataservice.h>
#include <gxs/rsnxs.h>
#include <gxs/rsgxsnetservice.h>
#include <util/rsdir.h>
#include "services/p3Git.h"
#include "services/rsGitItems.h"
#include "services/GitManager.h"
#include <interface/rsGit.h>
#include "pqi/p3cfgmgr.h"

#include <retroshare/rsinit.h>
#include <retroshare/rsplugin.h>
#include <retroshare/rsversion.h>

#include <retrogit_version.h>   // generated from retrogit_version.h.in
#include <retroshare/rsreputations.h>
#include <gxs/rsgixs.h>

namespace {
// The sync service needs an RsGixsReputation. RetroShare gives plugins the
// RsReputations interface of the same service: forward to it, so no cast
// (which can fail across libraries) is needed and the pointer is never null.
class RetroGitSyncReputation : public RsGixsReputation
{
public:
    explicit RetroGitSyncReputation(RsReputations *reputations) : mReputations(reputations) {}

    RsReputationLevel overallReputationLevel(const RsGxsId &id, uint32_t *identity_flags = nullptr) override
    {
        if (identity_flags) *identity_flags = 0;
        // Without the reputation service nobody counts as banned.
        return mReputations ? mReputations->overallReputationLevel(id) : RsReputationLevel::NEUTRAL;
    }

private:
    RsReputations *mReputations;
};
}

#define IMAGE_GIT ":/images/git.png"


extern "C" {

	// This is *the* functions required by RS plugin system to give RS access to the plugin.
	// Be careful to:
	// - always respect the C linkage convention
	// - always return an object of type RsPlugin*
	//
	void *RETROSHARE_PLUGIN_provide()
	{
		static RetroGitPlugin *p = new RetroGitPlugin() ;

		return (void*)p ;
	}

	// This symbol contains the svn revision number grabbed from the executable.
	// It will be tested by RS to load the plugin automatically, since it is safe to load plugins
	// with same revision numbers, assuming that the revision numbers are up-to-date.
	//
	uint32_t RETROSHARE_PLUGIN_revision = abs(atoi(RS_EXTRA_VERSION)) ;

	// This symbol contains the svn revision number grabbed from the executable.
	// It will be tested by RS to load the plugin automatically, since it is safe to load plugins
	// with same revision numbers, assuming that the revision numbers are up-to-date.
	//
	uint32_t RETROSHARE_PLUGIN_api = RS_PLUGIN_API_VERSION ;
}

void RetroGitPlugin::getPluginVersion(int& major, int& minor, int& build, int& svn_rev) const
{
	// RetroGit's own version (retrogit_version.h.in); svn_rev is the first
	// 7 hex digits of the git commit. RETROSHARE_PLUGIN_revision above stays
	// the RetroShare one: it is the load compatibility check.
	major = RETROGIT_VERSION_MAJOR ;
	minor = RETROGIT_VERSION_MINOR ;
	build = RETROGIT_VERSION_BUILD ;
	svn_rev = RETROGIT_GIT_REV_NUM ;
}

uint16_t RetroGitPlugin::rs_service_id() const
{
	return RS_SERVICE_TYPE_RetroGit_PLUGIN;
}

RetroGitPlugin::RetroGitPlugin()
{
	qRegisterMetaType<RsPeerId>("RsPeerId");
	mainpage = NULL ;
	mRetroGit = NULL ;
	mRetroGitNetService = NULL ;
	mRetroGitGUIHandler = NULL ;
	mPlugInHandler = NULL;
	mPeers = NULL;
	mConfigPage = NULL ;
	mIcon = NULL ;

	mRetroGitNotify = new RetroGitNotify;

    mGds = NULL;
    mNxsMgr = NULL;
    mGixs = NULL;
    mReputations = NULL;
    mGxsCircles = NULL;
    mGxsIdService = NULL;
    mPgpAuxUtils = NULL;
    mGxsTunnels = NULL;
    mGxsNetTunnel = NULL;

    GitManager::init();
}

RetroGitPlugin::~RetroGitPlugin()
{
	delete mRetroGitNotify;
	// The sync service was fully stopped in stop(), before the plugin is deleted.
	delete mSyncReputation;
    GitManager::shutdown();
}

void RetroGitPlugin::setInterfaces(RsPlugInInterfaces &interfaces)
{
    mPeers = interfaces.mPeers;
    mNxsMgr = interfaces.mRsNxsNetMgr;
    mGixs = interfaces.mGxsIdService;
    mReputations = interfaces.mReputations;
    mGxsCircles = interfaces.mGxsCirlces;
    mGxsIdService = interfaces.mGxsIdService;
    mPgpAuxUtils = interfaces.mPgpAuxUtils;
    mGxsDir = interfaces.mGxsDir;
    mGxsTunnels = interfaces.mGxsTunnels;
#ifdef RS_PLUGIN_HAS_GXS_NET_TUNNEL
    mGxsNetTunnel = interfaces.mGxsNetTunnel;
#endif
}

ConfigPage *RetroGitPlugin::qt_config_page() const
{
	return NULL;
}

QDialog *RetroGitPlugin::qt_about_page() const
{
	static QMessageBox *about_dialog = NULL ;

	if(about_dialog == NULL)
	{
		about_dialog = new QMessageBox() ;

		QString text ;
		text += QObject::tr("<h3>RetroShare RetroGit plugin</h3>") ;
		text += QObject::tr("Version %1.%2.%3 (commit %4)<br/>")
		        .arg(RETROGIT_VERSION_MAJOR).arg(RETROGIT_VERSION_MINOR)
		        .arg(RETROGIT_VERSION_BUILD)
		        .arg(RETROGIT_GIT_REV_NUM, 7, 16, QChar('0')) ;
		text += QObject::tr("<br/>") ;
		text += QObject::tr("<br/>Decentralized Git Collaboration.<UL>") ;

		about_dialog->setText(text) ;
		about_dialog->setStandardButtons(QMessageBox::Ok) ;
	}

	return about_dialog ;
}

p3Service *RetroGitPlugin::p3_service() const
{
    if(mRetroGit == NULL)
    {
        std::string currGxsDir = RsAccounts::AccountDirectory() + "/gxs";
        RsDirUtil::checkCreateDirectory(currGxsDir);

        mGds = new RsDataService(currGxsDir + "/", "retrogit_db",
                        RS_SERVICE_TYPE_RetroGit_PLUGIN, NULL, "");

        mRetroGit = new p3Git(mGds, NULL, mGixs, mRetroGitNotify);

        // The sync service skips banned identities through this (never null).
        if (!mReputations)
            std::cerr << "RetroGitPlugin: WARNING no reputation service: banned identities are not filtered." << std::endl;
        mSyncReputation = new RetroGitSyncReputation(mReputations);

        mRetroGitNetService = new RsGxsNetService(
                        RS_SERVICE_TYPE_RetroGit_PLUGIN, mGds, mNxsMgr, 
            mRetroGit, mRetroGit->getServiceInfo(), 
            dynamic_cast<RsGixsReputation*>(mReputations), mGxsCircles, mGxsIdService,
            mPgpAuxUtils, mGxsNetTunnel,
            // Like channels: repositories also sync over anonymous tunnels when
            // no friend has them. Integrity still comes from the GXS signatures.
            RS_GXS_NET_SERVICE_DEFAULT_SYNC_FLAGS | RsGxsNetServiceSyncFlags::DISTANT_SYNC);
            mSyncReputation, mGxsCircles, mGxsIdService,
            mPgpAuxUtils);

        mRetroGit->setNetworkExchangeService(mRetroGitNetService);
        mRetroGit->start("RetroGit Engine");
        mRetroGitNetService->start("RetroGit NS");
    }
    return mRetroGitNetService;
}

p3Config *RetroGitPlugin::p3_config() const
{
    // ensure mRetroGit is created
    p3_service();
    return mRetroGit;
}

void RetroGitPlugin::setPlugInHandler(RsPluginHandler *pgHandler)
{
	mPlugInHandler = pgHandler;
}

void RetroGitPlugin::stop()
{
	// Finish background git work first: it may still use the GXS service.
	if(mRetroGit)
		mRetroGit->stopWorker();

	// Stop the network service before the exchange service it feeds.
	if(mRetroGitNetService)
		mRetroGitNetService->fullstop();

	if(mRetroGit)
		mRetroGit->fullstop();
}

QIcon *RetroGitPlugin::qt_icon() const
{
	if (mIcon == NULL)
	{
		Q_INIT_RESOURCE(RetroGit_images);

		mIcon = new QIcon(IMAGE_GIT);
	}

	return mIcon;
}

MainPage *RetroGitPlugin::qt_page() const
{
	// return Gits main page here
	if(mainpage == NULL)
	{
		mainpage = new MainWidget(0, mRetroGitNotify);
	}

	return mainpage ;
}

std::string RetroGitPlugin::getShortPluginDescription() const
{
	return "RetroGit is a decentralized Git collaboration plugin for RetroShare.";
}

std::string RetroGitPlugin::getPluginName() const
{
	return "RetroGit";
}

QTranslator* RetroGitPlugin::qt_translator(QApplication */*app*/, const QString& languageCode, const QString& externalDir) const
{
	if (languageCode == "en") {
		return NULL;
	}

	QTranslator* translator = new QTranslator();
	if (translator->load(externalDir + "/RetroGit_" + languageCode + ".qm")) {
		return translator;
	} else if (translator->load(":/lang/RetroGit_" + languageCode + ".qm")) {
		return translator;
	}

	delete(translator);
	return NULL;
}

void RetroGitPlugin::qt_sound_events(SoundEvents &/*events*/) const
{
//	events.addEvent(QApplication::translate("RetroGit", "RetroGit"), QApplication::translate("RetroGit", "Incoming call"), RetroGit_SOUND_INCOMING_CALL);
}

/*ToasterNotify *RetroGitPlugin::qt_toasterNotify(){
	if (!mRetroGitToasterNotify) {
		mRetroGitToasterNotify = new RetroGitToasterNotify(mRetroGit, mRetroGitNotify);
	}
	return mRetroGitToasterNotify;
}*/

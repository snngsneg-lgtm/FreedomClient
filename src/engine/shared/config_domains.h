// This file can be included several times.

#ifndef CONFIG_DOMAIN
#error "CONFIG_DOMAIN macro not defined"
#define CONFIG_DOMAIN(Name, ConfigPath, HasVars) ;
#endif

// Freedom: all settings (DDNet, TClient, BestClient, Freedom, the binds) in one file of its own, so
// Freedom Client starts with the default settings and never changes the files of DDNet or TClient.
// Players of an older Freedom Client (freedom_settings.cfg exists) get their old settings once
// (see CClient: settings_ddnet.cfg, settings_tclient.cfg and freedom_settings.cfg are read).
CONFIG_DOMAIN(DDNET, "settings_freedomclient.cfg", true)
CONFIG_DOMAIN(TCLIENT, nullptr, false)
CONFIG_DOMAIN(FREEDOM, nullptr, false)
CONFIG_DOMAIN(HUDLAYOUT, "freedom_hud_layout.cfg", false) // HUD editor layout (from BestClient)
CONFIG_DOMAIN(TCLIENTPROFILES, "tclient_profiles.cfg", false)
CONFIG_DOMAIN(TCLIENTCHATBINDS, "tclient_chatbinds.cfg", false)
CONFIG_DOMAIN(TCLIENTWARLIST, "tclient_warlist.cfg", false)
CONFIG_DOMAIN(FREEDOMASSETS, "freedom_assets.cfg", false) // Freedom: asset favorites and display names

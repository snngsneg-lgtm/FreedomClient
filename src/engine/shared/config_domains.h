// This file can be included several times.

#ifndef CONFIG_DOMAIN
#error "CONFIG_DOMAIN macro not defined"
#define CONFIG_DOMAIN(Name, ConfigPath, HasVars) ;
#endif

// Freedom: the settings of DDNet and TClient (and the binds) are shared with those clients: the same
// files, read at every start and written back. settings_freedomclient.cfg only has the settings of
// Freedom Client itself (fc_*, the BestClient ones and the inputs TClient does not have), so on the
// first start they are the defaults.
CONFIG_DOMAIN(DDNET, "settings_ddnet.cfg", true)
CONFIG_DOMAIN(TCLIENT, "settings_tclient.cfg", true)
CONFIG_DOMAIN(FREEDOM, "settings_freedomclient.cfg", true)
CONFIG_DOMAIN(HUDLAYOUT, "freedom_hud_layout.cfg", false) // HUD editor layout (from BestClient)
CONFIG_DOMAIN(TCLIENTPROFILES, "tclient_profiles.cfg", false)
CONFIG_DOMAIN(TCLIENTCHATBINDS, "tclient_chatbinds.cfg", false)
CONFIG_DOMAIN(TCLIENTWARLIST, "tclient_warlist.cfg", false)
CONFIG_DOMAIN(FREEDOMASSETS, "freedom_assets.cfg", false) // Freedom: asset favorites and display names

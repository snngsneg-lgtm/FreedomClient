// This file can be included several times.

#ifndef CONFIG_DOMAIN
#error "CONFIG_DOMAIN macro not defined"
#define CONFIG_DOMAIN(Name, ConfigPath, HasVars) ;
#endif

CONFIG_DOMAIN(DDNET, "settings_ddnet.cfg", true)
CONFIG_DOMAIN(TCLIENT, "settings_tclient.cfg", true)
CONFIG_DOMAIN(FREEDOM, "freedom_settings.cfg", true) // Freedom: every fc_* setting (loaded after settings_tclient.cfg, where they were before)
CONFIG_DOMAIN(HUDLAYOUT, "freedom_hud_layout.cfg", false) // HUD editor layout (from BestClient)
CONFIG_DOMAIN(TCLIENTPROFILES, "tclient_profiles.cfg", false)
CONFIG_DOMAIN(TCLIENTCHATBINDS, "tclient_chatbinds.cfg", false)
CONFIG_DOMAIN(TCLIENTWARLIST, "tclient_warlist.cfg", false)
CONFIG_DOMAIN(FREEDOMASSETS, "freedom_assets.cfg", false) // Freedom: asset favorites and display names

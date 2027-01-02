// This file can be included several times.

#ifndef MACRO_CONFIG_INT
#error "The config macros must be defined"
#define MACRO_CONFIG_INT(Tcme, ScriptName, Def, Min, Max, Save, Desc) ;
#define MACRO_CONFIG_COL(Tcme, ScriptName, Def, Save, Desc) ;
#define MACRO_CONFIG_STR(Tcme, ScriptName, Len, Def, Save, Desc) ;
#endif

#if defined(CONF_FAMILY_WINDOWS)
MACRO_CONFIG_INT(TcAllowAnyRes, tc_allow_any_res, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Whether to allow any resolution in game when zoom is allowed (buggy on Windows)")
#else
MACRO_CONFIG_INT(TcAllowAnyRes, tc_allow_any_res, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Whether to allow any resolution in game when zoom is allowed (buggy on Windows)")
#endif

MACRO_CONFIG_INT(TcShowChatClient, tc_show_chat_client, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show chat messages from the client such as echo")

MACRO_CONFIG_INT(TcShowFrozenText, tc_frozen_tees_text, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show how many tees in your team are currently frozen. (0 - off, 1 - show alive, 2 - show frozen)")
MACRO_CONFIG_INT(TcShowFrozenHud, tc_frozen_tees_hud, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show frozen tee HUD")
MACRO_CONFIG_INT(TcShowFrozenHudSkins, tc_frozen_tees_hud_skins, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Use ninja skin, or darkened skin for frozen tees on hud")

MACRO_CONFIG_INT(TcFrozenHudTeeSize, tc_frozen_tees_size, 15, 8, 20, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Size of tees in frozen tee hud. (Default : 15)")
MACRO_CONFIG_INT(TcFrozenHudExpandDir, tc_frozen_tees_hud_expand_dir, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Frozen tee HUD expansion direction")
MACRO_CONFIG_INT(TcFrozenMaxRows, tc_frozen_tees_max_rows, 1, 1, 6, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Maximum number of rows in frozen tee HUD display")
MACRO_CONFIG_INT(TcFrozenHudTeamOnly, tc_frozen_tees_only_inteam, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Only render frozen tee HUD display while in team")

MACRO_CONFIG_INT(TcNameplatePingCircle, tc_nameplate_ping_circle, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Shows a circle to indicate ping in the nameplate")
MACRO_CONFIG_INT(TcNameplateCountry, tc_nameplate_country, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Shows the country flag in the nameplate")
MACRO_CONFIG_INT(TcNameplateSkins, tc_nameplate_skins, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Shows skin names in nameplates, good for finding missing skins")

MACRO_CONFIG_INT(TcFakeCtfFlags, tc_fake_ctf_flags, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Shows fake CTF flags on people (0 = off, 1 = red, 2 = blue)")

MACRO_CONFIG_INT(TcLimitMouseToScreen, tc_limit_mouse_to_screen, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Limit mouse to screen boundaries")
MACRO_CONFIG_INT(TcScaleMouseDistance, tc_scale_mouse_distance, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Improve mouse precision by scaling max distance to 1000")

MACRO_CONFIG_INT(TcHammerRotatesWithCursor, tc_hammer_rotates_with_cursor, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Allow your hammer to rotate like other weapons")

// Anti Latency Tools
MACRO_CONFIG_INT(TcRemoveAnti, tc_remove_anti, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Removes some amount of antiping & player prediction in freeze")
MACRO_CONFIG_INT(TcUnfreezeLagTicks, tc_remove_anti_ticks, 5, 0, 20, CFGFLAG_CLIENT | CFGFLAG_SAVE, "The biggest amount of prediction ticks that are removed")
MACRO_CONFIG_INT(TcUnfreezeLagDelayTicks, tc_remove_anti_delay_ticks, 25, 5, 150, CFGFLAG_CLIENT | CFGFLAG_SAVE, "How many ticks it takes to remove the maximum prediction after being frozen")

MACRO_CONFIG_INT(TcUnpredOthersInFreeze, tc_unpred_others_in_freeze, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Dont predict other players if you are frozen")
MACRO_CONFIG_INT(TcPredMarginInFreeze, tc_pred_margin_in_freeze, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable changing prediction margin while frozen")
MACRO_CONFIG_INT(TcPredMarginInFreezeAmount, tc_pred_margin_in_freeze_amount, 15, 0, 2000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Set what your prediction margin while frozen should be")

MACRO_CONFIG_INT(TcShowOthersGhosts, tc_show_others_ghosts, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show ghosts for other players in their unpredicted position")
MACRO_CONFIG_INT(TcSwapGhosts, tc_swap_ghosts, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show predicted players as ghost and normal players as unpredicted")
MACRO_CONFIG_INT(TcHideFrozenGhosts, tc_hide_frozen_ghosts, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide Ghosts of other players if they are frozen")

MACRO_CONFIG_INT(TcPredGhostsAlpha, tc_pred_ghosts_alpha, 100, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Alpha of predicted ghosts (0-100)")
MACRO_CONFIG_INT(TcUnpredGhostsAlpha, tc_unpred_ghosts_alpha, 50, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Alpha of unpredicted ghosts (0-100)")
MACRO_CONFIG_INT(TcRenderGhostAsCircle, tc_render_ghost_as_circle, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Render Ghosts as circles instead of tee")

MACRO_CONFIG_INT(TcShowCenter, tc_show_center, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Draws lines to show the center of your screen/hitbox")
MACRO_CONFIG_INT(TcShowCenterWidth, tc_show_center_width, 0, 0, 20, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Center lines width (enabled by tc_show_center)")
MACRO_CONFIG_COL(TcShowCenterColor, tc_show_center_color, 1694498688, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Center lines color (enabled by tc_show_center)") // transparent red

MACRO_CONFIG_INT(TcFastInput, tc_fast_input, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Uses input for prediction before the next tick")
MACRO_CONFIG_INT(TcFastInputAmount, tc_fast_input_amount, 20, 1, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "How many milliseconds fast input will apply")
MACRO_CONFIG_INT(TcFastInputOthers, tc_fast_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply fast input to other tees")
MACRO_CONFIG_INT(TcOldFastInputAmount, tc_old_fast_input_amount, 20, 1, 50, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Old Fast (fast input of TClient 10.8.2): how many milliseconds it applies")
MACRO_CONFIG_INT(TcOldFastInputOthers, tc_old_fast_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Old Fast: also for the other tees")
MACRO_CONFIG_INT(TcFastInputRepredictHook, tc_fast_input_repredict_hook, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Repredict fast input hook when the direction changes (requires Sub-Tick aiming disabled)")
MACRO_CONFIG_INT(TcFastInputMode, tc_fast_input_mode, 1, 1, 12, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Fast input prediction mode")
MACRO_CONFIG_INT(TcBestInputAmount, tc_best_input_amount, 0, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(TcBestInputSmoothing, tc_best_input_smoothing, 0, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input smoothing amount")
MACRO_CONFIG_INT(TcBestInputLatencyComp, tc_best_input_latency_comp, 0, 0, 50, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input latency compensation")
MACRO_CONFIG_INT(TcBestInputInterpolation, tc_best_input_interpolation, 1, 1, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Best input interpolation mode")
MACRO_CONFIG_INT(TcBestInputOthers, tc_best_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Best input prediction to other tees")
MACRO_CONFIG_INT(TcSaikoInputAmount, tc_saiko_input_amount, 0, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Saiko input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(TcSaikoInputOthers, tc_saiko_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Saiko input prediction to other tees")
MACRO_CONFIG_INT(TcSaikoPlusInputAmount, tc_saiko_plus_input_amount, 0, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Saiko+ input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(TcSaikoPlusInputOthers, tc_saiko_plus_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Saiko+ input prediction to other tees")
MACRO_CONFIG_INT(TcDeltaInputAmount, tc_delta_input_amount, 0, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Delta input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(TcDeltaInputOthers, tc_delta_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Delta input prediction to other tees")
MACRO_CONFIG_INT(TcFInputAmount, tc_f_input_amount, 0, 0, 5000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "F input prediction amount in 0.001 ticks")
MACRO_CONFIG_INT(TcFInputOthers, tc_f_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply F input prediction to other tees")
MACRO_CONFIG_INT(TcCloudInputAmount, tc_cloud_input_amount, 0, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Cloud input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(TcCloudInputOthers, tc_cloud_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Cloud input prediction to other tees")
MACRO_CONFIG_INT(TcMeowInputAmount, tc_meow_input_amount, 0, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Meow input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(TcMeowInputOthers, tc_meow_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Meow input prediction to other tees")
// Fast input modes ported from MeowClient (Next / Snow)
MACRO_CONFIG_INT(TcNextInputAmount, tc_next_input_amount, 0, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Next input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(TcNextInputOthers, tc_next_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Next input prediction to other tees")
MACRO_CONFIG_INT(TcSnowInputAmount, tc_snow_input_amount, 0, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Snow input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(TcSnowInputOthers, tc_snow_input_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Snow input prediction to other tees")
MACRO_CONFIG_INT(TcSnowInputHookAmountEnabled, tc_snow_input_hook_amount_enabled, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Use a separate Snow input amount while hooking")
MACRO_CONFIG_INT(TcSnowInputHookAmount, tc_snow_input_hook_amount, 37, 1, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Snow input amount while hooking in milliseconds")
// Fast input mode "Freedom"
MACRO_CONFIG_INT(FcFreedomInputTicks, fc_freedom_input_ticks, 300, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Freedom input prediction amount in 0.01 ticks")
MACRO_CONFIG_INT(FcFreedomInputOthers, fc_freedom_input_others, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply Freedom input prediction to other tees")

// Freedom Client features
MACRO_CONFIG_INT(FcOptimizer, fc_optimizer, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable the Freedom Client optimizer")
MACRO_CONFIG_INT(FcOptimizerDisableParticles, fc_optimizer_disable_particles, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Disable particle rendering while the optimizer is enabled")
MACRO_CONFIG_INT(FcOptimizerDisableQuads, fc_optimizer_disable_quads, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Disable map quad layers while the optimizer is enabled")
MACRO_CONFIG_INT(FcOptimizerDisableHighDetail, fc_optimizer_disable_high_detail, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Disable high-detail map layers while the optimizer is enabled")
MACRO_CONFIG_INT(FcOptimizerFpsFog, fc_optimizer_fps_fog, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Cull rendering outside the optimizer's visible area")
MACRO_CONFIG_INT(FcOptimizerFpsFogMode, fc_optimizer_fps_fog_mode, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Optimizer fog mode")
MACRO_CONFIG_INT(FcOptimizerFpsFogRadiusTiles, fc_optimizer_fps_fog_radius_tiles, 40, 5, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Optimizer fog radius in tiles")
MACRO_CONFIG_INT(FcOptimizerFpsFogZoomPercent, fc_optimizer_fps_fog_zoom_percent, 70, 10, 120, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Optimizer fog visible area percentage")
MACRO_CONFIG_INT(FcOptimizerFpsFogRenderRect, fc_optimizer_fps_fog_render_rect, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show the optimizer fog boundary")
MACRO_CONFIG_INT(FcOptimizerFpsFogCullMapTiles, fc_optimizer_fps_fog_cull_map_tiles, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Cull map tiles outside the optimizer fog")
MACRO_CONFIG_INT(FcHighProcessPriority, fc_high_process_priority, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Set Freedom Client process priority to high")
MACRO_CONFIG_INT(FcDiscordNormalProcessPriority, fc_discord_normal_process_priority, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Set Discord process priority to normal")
MACRO_CONFIG_STR(FcTwitchChatNick, fc_twitch_chat_nick, 64, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Twitch channel for chat integration")
MACRO_CONFIG_STR(FcDiscordImage, fc_discord_image, 256, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Discord activity picture: empty for the first picture of the app on the Developer Portal, or an asset key, or a direct https:// image/GIF link")
MACRO_CONFIG_INT(FcAspectRatioMode, fc_aspect_ratio_mode, 0, 0, 4, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Aspect ratio mode (0=off, 1=5:4, 2=4:3, 3=3:2, 4=custom)")
MACRO_CONFIG_INT(FcAspectRatioApplyMode, fc_aspect_ratio_apply_mode, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Aspect ratio apply mode (0=game, 1=full)")
MACRO_CONFIG_INT(FcAspectRatioNum, fc_aspect_ratio_num, 16, 1, 100000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom aspect ratio numerator")
MACRO_CONFIG_INT(FcAspectRatioDen, fc_aspect_ratio_den, 9, 1, 100000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom aspect ratio denominator")
MACRO_CONFIG_INT(FcFreezeRounding, fc_freeze_rounding, 0, 0, 150, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Freeze tile corner rounding in entities")
MACRO_CONFIG_INT(FcTeleRounding, fc_tele_rounding, 0, 0, 150, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Teleporter tile corner rounding in entities (the yellow 'to' ones stay square), the same as fc_freeze_rounding")
MACRO_CONFIG_INT(FcCustomEyes, fc_custom_eyes, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show the eyes you drew (eyes editor in the skin settings) on your tee, only you see them")
MACRO_CONFIG_INT(FcCustomEyesDummy, fc_custom_eyes_dummy, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show the eyes you drew on your dummy too")
MACRO_CONFIG_INT(FcWeaponDrawAnim, fc_weapon_draw_anim, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Animate drawing a weapon: when the weapon changes it comes out of the tee")
MACRO_CONFIG_INT(FcWeaponDrawAnimTime, fc_weapon_draw_anim_time, 180, 50, 600, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Duration of the weapon drawing animation in milliseconds")
MACRO_CONFIG_INT(FcWeaponDrawAnimAngle, fc_weapon_draw_anim_angle, -90, -180, 180, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Angle in degrees the drawn weapon starts turned by, it turns to the aim")
MACRO_CONFIG_INT(FcWeaponDrawAnimSize, fc_weapon_draw_anim_size, 35, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Size in percent the drawn weapon starts at")
MACRO_CONFIG_INT(FcAutoLockStart, fc_auto_lock_start, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Lock your team when the race starts")
MACRO_CONFIG_INT(FcAutoLockKill, fc_auto_lock_kill, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Lock your team right before a kill (the kill waits for the lock), so the team is reset instead of going to team 0")
MACRO_CONFIG_INT(FcKillHold, fc_kill_hold, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Holding the key bound to kill sends /kill (past the kill protection)")
MACRO_CONFIG_INT(FcKillHoldTime, fc_kill_hold_time, 10, 1, 30, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Seconds to hold the kill key for /kill")
MACRO_CONFIG_INT(FcSpecSelfView, fc_spec_self_view, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "While spectating, show a small view of your own tee in a corner")
MACRO_CONFIG_INT(FcSpecSelfViewSize, fc_spec_self_view_size, 30, 15, 50, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Size of the own view in percent of the screen height")
MACRO_CONFIG_INT(FcSpecSelfViewZoom, fc_spec_self_view_zoom, 100, 40, 250, CFGFLAG_CLIENT | CFGFLAG_SAVE, "How much of the world the own view shows, in percent of a normal view height")
MACRO_CONFIG_INT(FcSpecSelfViewCorner, fc_spec_self_view_corner, 3, 0, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Corner of the own view: 0 top left, 1 top right, 2 bottom left, 3 bottom right")
MACRO_CONFIG_INT(FcSpecSelfViewShowAll, fc_spec_self_view_showall, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Send /showall while the own view is shown, so players around you are sent too")
MACRO_CONFIG_STR(FcServiceUrl, fc_service_url, 128, "https://freedom-client.snngsneg.workers.dev", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Freedom Client service (presence of Freedom players, short eyes preset codes); empty turns it off")
MACRO_CONFIG_INT(FcAntiIgnore, fc_anti_ignore, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Anti-ignore: a red exclamation mark above your tee when someone mentions you in the chat")
MACRO_CONFIG_INT(FcAntiIgnoreTime, fc_anti_ignore_time, 4, 1, 15, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Seconds the anti-ignore mark stays above your tee")
MACRO_CONFIG_INT(FcChatCursor, fc_chat_cursor, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "A mouse cursor while the chat is open: right click on a message to copy it or reply")
MACRO_CONFIG_INT(FcInvisibleHook, fc_invisible_hook, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Invisible hook: your own hook chain and head are not drawn (others' stay visible)")
MACRO_CONFIG_INT(FcRunStats, fc_run_stats, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Run statistics in a team: saves, aleds and freezes of every player (HUD module, run history)")
MACRO_CONFIG_INT(FcStatsSaves, fc_stats_saves, 0, 0, 2000000000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Your saves of all runs (titles)")
MACRO_CONFIG_INT(FcStatsAleds, fc_stats_aleds, 0, 0, 2000000000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Your aleds of all runs (titles)")
MACRO_CONFIG_INT(FcStatsFreezes, fc_stats_freezes, 0, 0, 2000000000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "How often you fell into freeze in all runs")
MACRO_CONFIG_INT(FcStatsRuns, fc_stats_runs, 0, 0, 2000000000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Your runs (titles)")
MACRO_CONFIG_STR(FcAccountKey, fc_account_key, 48, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Key of your account on the Freedom Client site: only the client with the key counts for your nickname and wears its title")
MACRO_CONFIG_INT(FcTitles, fc_titles, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Titles of Freedom Client players above their names (from their run statistics)")
MACRO_CONFIG_INT(FcTitlesSize, fc_titles_size, 100, 40, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Size of the titles above the players in percent")
MACRO_CONFIG_INT(FcFx, fc_fx, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Falling stuff in the game: snow, leaves or bottles land on the blocks and go away after a while")
MACRO_CONFIG_INT(FcFxType, fc_fx_type, 0, 0, 4, CFGFLAG_CLIENT | CFGFLAG_SAVE, "What falls: 0 snow, 1 leaves, 2 vodka bottles, 3 everything (snow, leaves, bottles), 4 rain")
MACRO_CONFIG_INT(FcFxOnTees, fc_fx_on_tees, 1, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "The falling stuff lands on the players (rain splashes on them): 0 on nobody, 1 on everybody, 2 on the others but not on you")
MACRO_CONFIG_INT(FcFxRainSpeed, fc_fx_rain_speed, 100, 25, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Speed of the rain in percent")
MACRO_CONFIG_INT(FcMusicIdleSimple, fc_music_idle_simple, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Music player: with no track playing show only an outlined pill with the time")
MACRO_CONFIG_INT(FcMusicIdleTime, fc_music_idle_time, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Time in the idle music player pill (0 = clock, 1 = map timer)")
MACRO_CONFIG_INT(FcEyeComfort, fc_eye_comfort, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Eye comfort: a warm filter over the picture that takes the blue light away")
MACRO_CONFIG_INT(FcEyeComfortStrength, fc_eye_comfort_strength, 40, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Eye comfort strength in percent")
MACRO_CONFIG_INT(FcFxBetterSnow, fc_fx_better_snow, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Better snowflakes: small soft glowing flakes that pile up on top of the blocks")
MACRO_CONFIG_INT(FcFxAmount, fc_fx_amount, 100, 10, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "How much falls, in percent")
MACRO_CONFIG_INT(FcFxSize, fc_fx_size, 100, 25, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Size of the falling things in percent")
MACRO_CONFIG_INT(FcMotionBlur, fc_motion_blur, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Motion blur of the whole game (the HUD stays sharp)")
MACRO_CONFIG_INT(FcMotionBlurStrength, fc_motion_blur_strength, 40, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Strength of the motion blur in percent")
MACRO_CONFIG_INT(FcBgSmooth, fc_bg_smooth, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Smooth background: motion blur only for the background of the map")
MACRO_CONFIG_INT(FcBgSmoothStrength, fc_bg_smooth_strength, 60, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Strength of the motion blur of the background in percent")
MACRO_CONFIG_INT(FcZeroDelay, fc_zero_delay, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Zero delay: pictures never queue up, the keys and the mouse are read right before the picture is made")
MACRO_CONFIG_INT(FcBgMode, fc_bg_mode, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Background of the maps: 0 as usual, 1 gradient, 2 own picture from the folder backgrounds")
MACRO_CONFIG_INT(FcBgHideMap, fc_bg_hide_map, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: leave out the sky and the scenery of the map")
MACRO_CONFIG_INT(FcBgColors, fc_bg_colors, 3, 2, 5, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: number of colors of the gradient")
MACRO_CONFIG_COL(FcBgColor1, fc_bg_color1, 11047480, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: first color of the gradient")
MACRO_CONFIG_COL(FcBgColor2, fc_bg_color2, 14327945, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: second color of the gradient")
MACRO_CONFIG_COL(FcBgColor3, fc_bg_color3, 917420, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: third color of the gradient")
MACRO_CONFIG_COL(FcBgColor4, fc_bg_color4, 1900472, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: fourth color of the gradient")
MACRO_CONFIG_COL(FcBgColor5, fc_bg_color5, 9157535, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: fifth color of the gradient")
MACRO_CONFIG_INT(FcBgShape, fc_bg_shape, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: 0 straight gradient, 1 round gradient")
MACRO_CONFIG_INT(FcBgAngle, fc_bg_angle, 0, 0, 359, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: direction of the gradient in degrees")
MACRO_CONFIG_INT(FcBgSpeed, fc_bg_speed, 0, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: how fast the gradient moves (0 = it doesn't)")
MACRO_CONFIG_STR(FcBgPicture, fc_bg_picture, IO_MAX_PATH_LENGTH, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: picture in the folder backgrounds")
MACRO_CONFIG_INT(FcBgFit, fc_bg_fit, 0, 0, 5, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: place of the picture: 0 fill, 1 fit, 2 stretch, 3 tile, 4 center, 5 span (over the whole map)")
MACRO_CONFIG_INT(FcBgZoom, fc_bg_zoom, 50, -100, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: how much the picture grows when zooming out in percent (negative = it shrinks)")
MACRO_CONFIG_INT(FcBgParallax, fc_bg_parallax, 30, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: how much the picture moves with the camera")
MACRO_CONFIG_INT(FcBgDim, fc_bg_dim, 0, 0, 90, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Own background: how much darker the picture is, in percent")
MACRO_CONFIG_INT(FcClips, fc_clips, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: always keep the last seconds of the game as a video with sound, fc_clip_save writes them to the folder clips")
MACRO_CONFIG_INT(FcClipsLength, fc_clips_length, 30, 5, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: length in seconds")
MACRO_CONFIG_INT(FcClipsHeight, fc_clips_height, 1440, 240, 2160, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: height of the video in pixels (at most that of the screen)")
MACRO_CONFIG_INT(FcClipsFps, fc_clips_fps, 60, 15, 120, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: pictures per second")
MACRO_CONFIG_INT(FcClipsQuality, fc_clips_quality, 1, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: 0 smallest files, 1 medium, 2 best picture")
MACRO_CONFIG_INT(FcClipsAv1, fc_clips_av1, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: AV1 instead of H.264, smaller files with the same picture (needs an NVIDIA RTX 40 or newer, not every video editor opens it)")
MACRO_CONFIG_INT(FcClipsGame, fc_clips_game, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: record the sound of the game")
MACRO_CONFIG_INT(FcClipsGameVolume, fc_clips_game_volume, 100, 0, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: volume of the game in percent")
MACRO_CONFIG_INT(FcClipsDesktop, fc_clips_desktop, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: record the sound of the other programs (Discord, music)")
MACRO_CONFIG_INT(FcClipsDesktopVolume, fc_clips_desktop_volume, 100, 0, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: volume of the other programs in percent")
MACRO_CONFIG_INT(FcClipsMic, fc_clips_mic, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: record the microphone")
MACRO_CONFIG_INT(FcClipsMicVolume, fc_clips_mic_volume, 100, 0, 300, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: volume of the microphone in percent")
MACRO_CONFIG_STR(FcClipsMicDevice, fc_clips_mic_device, 256, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Clips: name of the microphone (empty = the default one)")
MACRO_CONFIG_INT(FcFxLieTime, fc_fx_lie_time, 5, 1, 20, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Seconds the fallen things lie on the blocks before they go away")
MACRO_CONFIG_INT(FcPresence, fc_presence, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tell the Freedom Client service the server you play on and your name, to see other Freedom Client players and be seen")
MACRO_CONFIG_INT(FcSpecZoom, fc_spec_zoom, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Use an own zoom while spectating (fc_spec_zoom_level), the game zoom comes back when you leave")
MACRO_CONFIG_INT(FcSpecZoomLevel, fc_spec_zoom_level, 6, 0, 20, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Zoom while spectating, like cl_default_zoom (lower shows more of the map)")
MACRO_CONFIG_INT(FcCustomEyesStatic, fc_custom_eyes_static, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Static eyes: the eyes of your tee stay in the middle of the face and don't follow the aim")
MACRO_CONFIG_INT(FcMenuRedesign, fc_menu_redesign, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Freedom menu redesign (rounded translucent widgets, black and white background)")
MACRO_CONFIG_INT(FcMenuStyle, fc_menu_style, 0, 0, 3, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Style of the redesigned menu: 0 glass, 1 flat, 2 frames, 3 lines")
MACRO_CONFIG_COL(FcMenuColorBackground, fc_menu_color_background, 11146264, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Redesigned menu: color of the background")
MACRO_CONFIG_COL(FcMenuColorPanel, fc_menu_color_panel, 0, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Redesigned menu: color of the panels")
MACRO_CONFIG_COL(FcMenuColorAccent, fc_menu_color_accent, 255, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Redesigned menu: color of the buttons and of what is selected")
MACRO_CONFIG_COL(FcMenuColorText, fc_menu_color_text, 255, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Redesigned menu: color of the text")
MACRO_CONFIG_INT(FcHammerRadius, fc_hammer_radius, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show the hammer hit area following the aim direction")
MACRO_CONFIG_COL(FcHammerRadiusColor, fc_hammer_radius_color, 4294934656, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Hammer hit area color")
MACRO_CONFIG_INT(FcHammerRadiusAlpha, fc_hammer_radius_alpha, 55, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hammer hit area opacity")

MACRO_CONFIG_INT(TcAntiPingImproved, tc_antiping_improved, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Different antiping smoothing algorithm, not compatible with cl_antiping_smooth")
MACRO_CONFIG_INT(TcAntiPingNegativeBuffer, tc_antiping_negative_buffer, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Helps in Gores. Allows internal certainty value to be negative which causes more conservative prediction")
MACRO_CONFIG_INT(TcAntiPingStableDirection, tc_antiping_stable_direction, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Predicts optimistically along the tees stable axis to reduce delay in gaining overall stability")
MACRO_CONFIG_INT(TcAntiPingUncertaintyScale, tc_antiping_uncertainty_scale, 150, 25, 400, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Determines uncertainty duration as a factor of ping, 100 = 1.0")

MACRO_CONFIG_INT(TcColorFreeze, tc_color_freeze, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Use skin colors for frozen tees")
MACRO_CONFIG_INT(TcColorFreezeDarken, tc_color_freeze_darken, 90, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Makes color of tees darker when in freeze (0-100)")
MACRO_CONFIG_INT(TcColorFreezeFeet, tc_color_freeze_feet, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Also use color for frozen tee feet")

// Revert Variables
MACRO_CONFIG_INT(TcSmoothPredictionMargin, tc_prediction_margin_smooth, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Makes prediction margin transition smooth, causes worse ping jitter adjustment (reverts a DDNet change)")
MACRO_CONFIG_INT(TcFrozenKatana, tc_frozen_katana, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show katana on frozen players (reverts a DDNet change)")
MACRO_CONFIG_INT(TcOldTeamColors, tc_old_team_colors, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Use rainbow team colors (reverts a DDNet change)")
MACRO_CONFIG_INT(TcRevertHookLine, tc_revert_hook_line, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Revert hookline tip behavior")

// Outline Variables
MACRO_CONFIG_INT(TcOutline, tc_outline, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Draws outlines")
MACRO_CONFIG_INT(TcOutlineEntities, tc_outline_in_entities, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Only show outlines in entities")

MACRO_CONFIG_INT(TcOutlineSolid, tc_outline_solid, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Draws outline around hook and unhook")
MACRO_CONFIG_INT(TcOutlineFreeze, tc_outline_freeze, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Draws outline around freeze and deep")
MACRO_CONFIG_INT(TcOutlineUnfreeze, tc_outline_unfreeze, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Draws outline around unfreeze and undeep")
MACRO_CONFIG_INT(TcOutlineKill, tc_outline_kill, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Draws outline around kill")
MACRO_CONFIG_INT(TcOutlineTele, tc_outline_tele, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Draws outline around teleporters")

MACRO_CONFIG_INT(TcOutlineWidthSolid, tc_outline_width_solid, 2, 1, 16, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Width of outline around hook and unhook")
MACRO_CONFIG_INT(TcOutlineWidthFreeze, tc_outline_width_freeze, 2, 1, 16, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Width of outline around freeze and deep")
MACRO_CONFIG_INT(TcOutlineWidthUnfreeze, tc_outline_width_unfreeze, 2, 1, 16, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Width of outline around unfreeze and undeep")
MACRO_CONFIG_INT(TcOutlineWidthKill, tc_outline_width_kill, 2, 1, 16, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Width of outline around kill")
MACRO_CONFIG_INT(TcOutlineWidthTele, tc_outline_width_tele, 2, 1, 16, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Width of outline around teleporters")

MACRO_CONFIG_COL(TcOutlineColorSolid, tc_outline_color_solid, 4294901760, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Color of outline around hook and unhook") // 255 0 0 0
MACRO_CONFIG_COL(TcOutlineColorFreeze, tc_outline_color_freeze, 4294901760, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Color of outline around freeze and deep") // 255 0 0 0
MACRO_CONFIG_COL(TcOutlineColorUnfreeze, tc_outline_color_unfreeze, 4294901760, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Color of outline around unfreeze and undeep") // 255 0 0 0
MACRO_CONFIG_COL(TcOutlineColorKill, tc_outline_color_kill, 4294901760, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Color of outline around kill") // 0 0 0
MACRO_CONFIG_COL(TcOutlineColorTele, tc_outline_color_tele, 4294901760, CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_COLALPHA, "Color of outline around teleporters") // 255 0 0 0

// Indicator Variables
MACRO_CONFIG_COL(TcIndicatorAlive, tc_indicator_alive, 255, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color of alive tees in player indicator")
MACRO_CONFIG_COL(TcIndicatorFreeze, tc_indicator_freeze, 65407, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color of frozen tees in player indicator")
MACRO_CONFIG_COL(TcIndicatorSaved, tc_indicator_dead, 0, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color of tees who is getting saved in player indicator")
MACRO_CONFIG_INT(TcIndicatorOffset, tc_indicator_offset, 42, 16, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "(16-128) Offset of indicator position")
MACRO_CONFIG_INT(TcIndicatorOffsetMax, tc_indicator_offset_max, 100, 16, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "(16-128) Max indicator offset for variable offset setting")
MACRO_CONFIG_INT(TcIndicatorVariableDistance, tc_indicator_variable_distance, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Indicator circles will be further away the further the tee is")
MACRO_CONFIG_INT(TcIndicatorMaxDistance, tc_indicator_variable_max_distance, 1000, 500, 7000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Maximum tee distance for variable offset")
MACRO_CONFIG_INT(TcIndicatorRadius, tc_indicator_radius, 4, 1, 16, CFGFLAG_CLIENT | CFGFLAG_SAVE, "(1-16) indicator circle size")
MACRO_CONFIG_INT(TcIndicatorOpacity, tc_indicator_opacity, 50, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Opacity of indicator circles")
MACRO_CONFIG_INT(TcPlayerIndicator, tc_player_indicator, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show radial indicator of other tees")
MACRO_CONFIG_INT(TcPlayerIndicatorFreeze, tc_player_indicator_freeze, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Only show frozen tees in indicator")
MACRO_CONFIG_INT(TcIndicatorTeamOnly, tc_indicator_inteam, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Only show indicator while in team")
MACRO_CONFIG_INT(TcIndicatorTees, tc_indicator_tees, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show tees instead of circles")
MACRO_CONFIG_INT(TcIndicatorHideVisible, tc_indicator_hide_visible_tees, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Don't show tees that are on your screen")

// Bind Wheel
MACRO_CONFIG_INT(TcResetBindWheelMouse, tc_reset_bindwheel_mouse, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Reset position of mouse when opening bindwheel")

// Regex chat matching
MACRO_CONFIG_STR(TcRegexChatIgnore, tc_regex_chat_ignore, 512, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Filters out chat messages based on a regular expression.")

// Misc visual
MACRO_CONFIG_INT(TcWhiteFeet, tc_white_feet, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Render all feet as perfectly white base color")
MACRO_CONFIG_STR(TcWhiteFeetSkin, tc_white_feet_skin, 255, "x_ninja", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Base skin for white feet")
MACRO_CONFIG_INT(TcRenderWeaponsAsGun, tc_render_weapons_as_gun, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Renders weapons as the gun sprite instead of the weapon, with the exception of hammer and ninja (1 = with hue, 2 = without hue)")
MACRO_CONFIG_INT(TcMovingTilesEntities, tc_moving_tiles_entities, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show moving tiles in entities")

MACRO_CONFIG_INT(TcMiniDebug, tc_mini_debug, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show position and angle")

MACRO_CONFIG_INT(TcNotifyWhenLast, tc_last_notify, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Notify when you are last")
MACRO_CONFIG_STR(TcNotifyWhenLastText, tc_last_notify_text, 64, "Last!", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Text for last notify")
MACRO_CONFIG_COL(TcNotifyWhenLastColor, tc_last_notify_color, 256, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color for last notify")
MACRO_CONFIG_INT(TcNotifyWhenLastX, tc_last_notify_x, 20, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Horizontal position for last notify as percentage of screen width")
MACRO_CONFIG_INT(TcNotifyWhenLastY, tc_last_notify_y, 1, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Vertical position for last notify as percentage of screen height")
MACRO_CONFIG_INT(TcNotifyWhenLastSize, tc_last_notify_size, 10, 0, 50, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Font size for last notify")

MACRO_CONFIG_INT(TcRenderCursorSpec, tc_cursor_in_spec, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Render your gun cursor when spectating in freeview")
MACRO_CONFIG_INT(TcRenderCursorSpecAlpha, tc_cursor_in_spec_alpha, 100, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Alpha of cursor in freeview")

// MACRO_CONFIG_INT(TcRenderNameplateSpec, tc_render_nameplate_spec, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Render nameplates when spectating")

MACRO_CONFIG_INT(TcTinyTees, tc_tiny_tees, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Render tees smaller")
MACRO_CONFIG_INT(TcTinyTeeSize, tc_indicator_tees_size, 100, 85, 115, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Define the Size of the Tiny Tee")
MACRO_CONFIG_INT(TcTinyTeesOthers, tc_tiny_tees_others, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Render other tees smaller")

MACRO_CONFIG_INT(TcCursorScale, tc_cursor_scale, 100, 0, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Percentage to scale the in game cursor by as a percentage (50 = half, 200 = double)")

// Profiles
MACRO_CONFIG_INT(TcProfileSkin, tc_profile_skin, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply skin in profiles")
MACRO_CONFIG_INT(TcProfileName, tc_profile_name, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply name in profiles")
MACRO_CONFIG_INT(TcProfileClan, tc_profile_clan, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply clan in profiles")
MACRO_CONFIG_INT(TcProfileFlag, tc_profile_flag, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply flag in profiles")
MACRO_CONFIG_INT(TcProfileColors, tc_profile_colors, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply colors in profiles")
MACRO_CONFIG_INT(TcProfileEmote, tc_profile_emote, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Apply emote in profiles")
MACRO_CONFIG_INT(TcProfileOverwriteClanWithEmpty, tc_profile_overwrite_clan_with_empty, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Overwrite clan name even if profile has an empty clan name")

// Rainbow
MACRO_CONFIG_INT(TcRainbowTees, tc_rainbow_tees, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Turn on rainbow client side")
MACRO_CONFIG_INT(TcRainbowHook, tc_rainbow_hook, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Rainbow hook")
MACRO_CONFIG_INT(TcRainbowWeapon, tc_rainbow_weapon, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Rainbow Weapons")

MACRO_CONFIG_INT(TcRainbowOthers, tc_rainbow_others, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Turn on rainbow client side for others")
MACRO_CONFIG_INT(TcRainbowMode, tc_rainbow_mode, 1, 1, 4, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Rainbow mode (1: rainbow, 2: pulse, 3: darkness, 4: random)")
MACRO_CONFIG_INT(TcRainbowSpeed, tc_rainbow_speed, 100, 0, 10000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Rainbow speed as a percentage (50 = half speed, 200 = double speed)")

// War List
MACRO_CONFIG_INT(TcWarList, tc_warlist, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Toggles war list visuals")
MACRO_CONFIG_INT(TcWarListShowClan, tc_warlist_show_clan_if_war, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show clan in nameplate if there is a war")
MACRO_CONFIG_INT(TcWarListReason, tc_warlist_reason, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show war reason")
MACRO_CONFIG_INT(TcWarListChat, tc_warlist_chat, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show war colors in chat")
MACRO_CONFIG_INT(TcWarListScoreboard, tc_warlist_scoreboard, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show war colors in scoreboard")
MACRO_CONFIG_INT(TcWarListAllowDuplicates, tc_warlist_allow_duplicates, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Allow duplicate war entries")
MACRO_CONFIG_INT(TcWarListSpectate, tc_warlist_spectate, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show war colors in spectator menu")

MACRO_CONFIG_INT(TcWarListIndicator, tc_warlist_indicator, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Use warlist for indicator")
MACRO_CONFIG_INT(TcWarListIndicatorColors, tc_warlist_indicator_colors, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show warlist colors instead of freeze colors")
MACRO_CONFIG_INT(TcWarListIndicatorAll, tc_warlist_indicator_all, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show all groups")
MACRO_CONFIG_INT(TcWarListIndicatorEnemy, tc_warlist_indicator_enemy, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show players from the first group")
MACRO_CONFIG_INT(TcWarListIndicatorTeam, tc_warlist_indicator_team, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show players from second group")

// Status Bar
MACRO_CONFIG_INT(TcStatusBar, tc_statusbar, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable status bar")

MACRO_CONFIG_INT(TcStatusBar12HourClock, tc_statusbar_12_hour_clock, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Use 12 hour clock in local time")
MACRO_CONFIG_INT(TcStatusBarLocalTimeSeconds, tc_statusbar_local_time_seconds, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show seconds in local time")
MACRO_CONFIG_INT(TcStatusBarHeight, tc_statusbar_height, 8, 1, 16, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Height of the status bar")

MACRO_CONFIG_COL(TcStatusBarColor, tc_statusbar_color, 3221225472, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Status bar background color")
MACRO_CONFIG_COL(TcStatusBarTextColor, tc_statusbar_text_color, 4278190335, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Status bar text color")
MACRO_CONFIG_INT(TcStatusBarAlpha, tc_statusbar_alpha, 75, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Status bar background alpha")
MACRO_CONFIG_INT(TcStatusBarTextAlpha, tc_statusbar_text_alpha, 100, 0, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Status bar text alpha")

MACRO_CONFIG_INT(TcStatusBarLabels, tc_statusbar_labels, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show labels on status bar entries")
MACRO_CONFIG_STR(TcStatusBarScheme, tc_statusbar_scheme, 128, "ac pf r", CFGFLAG_CLIENT | CFGFLAG_SAVE, "The order in which to show status bar items")

// Trails
MACRO_CONFIG_INT(TcTeeTrail, tc_tee_trail, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Enable Tee trails")
MACRO_CONFIG_INT(TcTeeTrailOthers, tc_tee_trail_others, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show tee trails for other players")
MACRO_CONFIG_INT(TcTeeTrailWidth, tc_tee_trail_width, 15, 0, 20, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tee trail width")
MACRO_CONFIG_INT(TcTeeTrailLength, tc_tee_trail_length, 25, 5, 200, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tee trail length")
MACRO_CONFIG_INT(TcTeeTrailAlpha, tc_tee_trail_alpha, 80, 1, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tee trail alpha")
MACRO_CONFIG_COL(TcTeeTrailColor, tc_tee_trail_color, 255, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tee trail color")
MACRO_CONFIG_INT(TcTeeTrailTaper, tc_tee_trail_taper, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Taper tee trail over length")
MACRO_CONFIG_INT(TcTeeTrailFade, tc_tee_trail_fade, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Fade trail alpha over length")
MACRO_CONFIG_INT(TcTeeTrailColorMode, tc_tee_trail_color_mode, 1, 1, 5, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tee trail color mode (1: Solid color, 2: Current Tee color, 3: Rainbow, 4: Color based on Tee speed, 5: Random)")

// Chat Reply
MACRO_CONFIG_INT(TcAutoReplyMuted, tc_auto_reply_muted, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Auto reply to muted players with a message")
MACRO_CONFIG_STR(TcAutoReplyMutedMessage, tc_auto_reply_muted_message, 128, "I have muted you", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Message to reply to muted players")
MACRO_CONFIG_INT(TcAutoReplyMinimized, tc_auto_reply_minimized, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Auto reply when your game is minimized")
MACRO_CONFIG_STR(TcAutoReplyMinimizedMessage, tc_auto_reply_minimized_message, 128, "I am not tabbed in", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Message to reply when your game is minimized")

// Voting
MACRO_CONFIG_INT(TcAutoVoteWhenFar, tc_auto_vote_when_far, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Auto vote no if you far on a map")
MACRO_CONFIG_STR(TcAutoVoteWhenFarMessage, tc_auto_vote_when_far_message, 128, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Message to send when auto far vote happens, leave empty to disable")
MACRO_CONFIG_INT(TcAutoVoteWhenFarTime, tc_auto_vote_when_far_time, 5, 0, 20, CFGFLAG_CLIENT | CFGFLAG_SAVE, "How long until auto vote far happens")

// Font
MACRO_CONFIG_STR(TcCustomFont, tc_custom_font, 255, "DejaVu Sans", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Custom font face")

// Bg Draw
MACRO_CONFIG_INT(TcBgDrawWidth, tc_bg_draw_width, 5, 1, 50, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Width of background draw strokes")
MACRO_CONFIG_INT(TcBgDrawFadeTime, tc_bg_draw_fade_time, 0, 0, 600, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Time until strokes disappear (0 = never)")
MACRO_CONFIG_INT(TcBgDrawMaxItems, tc_bg_draw_max_items, 128, 0, 2048, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Maximum number of strokes")
MACRO_CONFIG_COL(TcBgDrawColor, tc_bg_draw_color, 14024576, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Color of background draw strokes")
MACRO_CONFIG_INT(TcBgDrawAutoSaveLoad, tc_bg_draw_auto_save_load, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Automatically save and load background drawings")

// Translate
MACRO_CONFIG_STR(TcTranslateBackend, tc_translate_backend, 32, "google", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Translate backend to use (google, libretranslate)")
MACRO_CONFIG_STR(TcTranslateTarget, tc_translate_target, 16, "en", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Translate target language (must be 2 character ISO 639 code)")
MACRO_CONFIG_STR(TcTranslateEndpoint, tc_translate_endpoint, 256, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "For backends which need it, endpoint to use (must be https)")
MACRO_CONFIG_STR(TcTranslateKey, tc_translate_key, 256, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "For backends which need it, api key to use")
MACRO_CONFIG_INT(TcTranslateAuto, tc_translate_auto, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Legacy setting; automatic incoming chat translation is disabled")
MACRO_CONFIG_INT(TcTranslateOutgoing, tc_translate_outgoing, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Translate your own outgoing chat messages into another language before sending them")
MACRO_CONFIG_STR(TcTranslateOutgoingTarget, tc_translate_outgoing_target, 16, "en", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Language to translate your outgoing messages into (must be 2 character ISO 639 code)")

// Animations
MACRO_CONFIG_INT(TcAnimateWheelTime, tc_animate_wheel_time, 80, 0, 1000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Duration of emote and bind wheel animations, in milliseconds (0 == no animation, 1000 = 1 second)")

// Pets
MACRO_CONFIG_INT(TcPetShow, tc_pet_show, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show a pet")
MACRO_CONFIG_STR(TcPetSkin, tc_pet_skin, 24, "twinbop", CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_INSENSITIVE, "Pet skin")
MACRO_CONFIG_INT(TcPetSize, tc_pet_size, 60, 10, 500, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Size of the pet as a percentage of a normal player")
MACRO_CONFIG_INT(TcPetAlpha, tc_pet_alpha, 90, 10, 100, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Alpha of pet (100 = fully opaque, 50 = half transparent)")

// Change name near finish
MACRO_CONFIG_INT(TcChangeNameNearFinish, tc_change_name_near_finish, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Attempt to change your name when near finish")
MACRO_CONFIG_STR(TcFinishName, tc_finish_name, 16, "nameless tee", CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_INSENSITIVE, "Name to change to when near finish when tc_change_name_near_finish is 1")

// Flags
MACRO_CONFIG_INT(TcTClientSettingsTabs, tc_tclient_settings_tabs, 0, 0, 65536, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Bit flags to disable settings tabs")

// Volleyball
MACRO_CONFIG_INT(TcVolleyBallBetterBall, tc_volleyball_better_ball, 1, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Make frozen players in volleyball look more like volleyballs (0 = disabled, 1 = in volleyball maps, 2 = always)")
MACRO_CONFIG_STR(TcVolleyBallBetterBallSkin, tc_volleyball_better_ball_skin, 24, "Volleyball", CFGFLAG_CLIENT | CFGFLAG_SAVE | CFGFLAG_INSENSITIVE, "Player skin to use for better volleyball ball")

// Mod
MACRO_CONFIG_INT(TcShowPlayerHitBoxes, tc_show_player_hit_boxes, 0, 0, 2, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show player hit boxes (1 = predicted, 2 = predicted and unpredicted)")
MACRO_CONFIG_INT(TcHideChatBubbles, tc_hide_chat_bubbles, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Hide your own chat bubbles, only works when authed in remote console")
MACRO_CONFIG_INT(TcModWeapon, tc_mod_weapon, 0, 0, 1, CFGFLAG_CLIENT, "Run a command (default kill) when you point and shoot at someone, only works when authed in remote console")
MACRO_CONFIG_STR(TcModWeaponCommand, tc_mod_weapon_command, 256, "rcon kill_pl", CFGFLAG_CLIENT | CFGFLAG_SAVE, "Command to run with tc_mod_weapon, id is appended to end of command")

// Run on join
MACRO_CONFIG_STR(TcExecuteOnConnect, tc_execute_on_connect, 100, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "")
MACRO_CONFIG_STR(TcExecuteOnJoin, tc_execute_on_join, 100, "", CFGFLAG_CLIENT | CFGFLAG_SAVE, "")
MACRO_CONFIG_INT(TcExecuteOnJoinDelay, tc_execute_on_join_delay, 7, 7, 50000, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Tick delay before executing tc_execute_on_join")

// Custom Communities
MACRO_CONFIG_STR(TcCustomCommunitiesUrl, tc_custom_communities_url, 256, "https://raw.githubusercontent.com/TaterClient/ddnet-custom-communities/refs/heads/main/custom-communities-ddnet-info.json", CFGFLAG_CLIENT | CFGFLAG_SAVE, "URL to fetch custom communities from (must be https), empty to disable")

// Discord Rich Presence
MACRO_CONFIG_INT(TcDiscordRPC, tc_discord_rpc, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Toggle Discord Rich Presence")

MACRO_CONFIG_INT(TcShowLocalTimeSeconds, tc_show_local_time_seconds, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show local time in seconds")

// Configs tab UI
MACRO_CONFIG_INT(TcUiShowDDNet, tc_ui_show_ddnet, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show DDNet domain in Configs tab")
MACRO_CONFIG_INT(TcUiShowTClient, tc_ui_show_tclient, 1, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show TClient domain in Configs tab")
MACRO_CONFIG_INT(TcUiOnlyModified, tc_ui_only_modified, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show only modified settings in Configs tab")
MACRO_CONFIG_INT(TcUiCompactList, tc_ui_compact_list, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Use compact row layout in Configs tab")

// Dummy Info
MACRO_CONFIG_INT(TcShowhudDummyPosition, tc_showhud_dummy_position, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show ingame HUD (Dummy Position)")
MACRO_CONFIG_INT(TcShowhudDummySpeed, tc_showhud_dummy_speed, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show ingame HUD (Dummy Speed)")
MACRO_CONFIG_INT(TcShowhudDummyAngle, tc_showhud_dummy_angle, 0, 0, 1, CFGFLAG_CLIENT | CFGFLAG_SAVE, "Show ingame HUD (Dummy Aim Angle)")

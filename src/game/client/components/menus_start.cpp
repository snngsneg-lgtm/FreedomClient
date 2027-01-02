/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#include "menus_start.h"

#include <engine/client/updater.h>
#include <engine/font_icons.h>
#include <engine/graphics.h>
#include <engine/keys.h>
#include <engine/serverbrowser.h>
#include <engine/shared/config.h>
#include <engine/textrender.h>

#include <generated/client_data.h>

#include <game/client/components/freedomclient/menu_theme.h>
#include <game/client/gameclient.h>
#include <game/client/ui.h>
#include <game/localization.h>
#include <game/version.h>

#include <algorithm>
#include <cmath>

#if defined(CONF_PLATFORM_ANDROID)
#include <android/android_main.h>
#endif

void CMenusStart::RenderStartMenu(CUIRect MainView)
{
	GameClient()->m_MenuBackground.ChangePosition(CMenuBackground::POS_START);

	// Freedom: logo on the left side, buttons in a column on the right
	const float LogoW = 360.0f, LogoH = 120.0f;
	const float LogoCenterX = std::max(MainView.w * 0.37f, LogoW / 2.0f + 20.0f);
	const bool Redesign = CUi::MenuRedesign();
	if(Redesign)
	{
		// soft white glow behind the logo, gently breathing (smooth gradient, no rings)
		const float Breath = 0.85f + 0.15f * std::sin(Client()->GlobalTime() * 1.3f);
		if(MenuTheme::Style() == MenuTheme::STYLE_GLASS)
			GameClient()->m_Menus.DrawSoftGlow(LogoCenterX, MainView.h * 0.52f, 190.0f, ColorRGBA(1.0f, 1.0f, 1.0f, 0.12f * Breath));
	}

	// render logo
	Graphics()->TextureSet(g_pData->m_aImages[IMAGE_BANNER].m_Id);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(1, 1, 1, 1);
	IGraphics::CQuadItem QuadItem(LogoCenterX - LogoW / 2.0f, MainView.h * 0.52f - LogoH / 2.0f, LogoW, LogoH);
	Graphics()->QuadsDrawTL(&QuadItem, 1);
	Graphics()->QuadsEnd();

	const float Rounding = 10.0f;
	const float VMargin = MainView.w / 2 - 190.0f;

	CUIRect Button;
	int NewPage = -1;

	CUIRect Menu;
	MainView.VMargin(VMargin, &Menu);
	Menu.HSplitBottom(25.0f, &Menu, nullptr);

	// Freedom: the update button under quit (GitHub releases): check, update, restart
	{
		CUIRect UpdateButton;
		Menu.HSplitBottom(28.0f, &Menu, &UpdateButton);
		Menu.HSplitBottom(6.0f, &Menu, nullptr);
		// smaller than the buttons above, centered under quit
		UpdateButton.w = 180.0f;
		UpdateButton.x = MainView.x + MainView.w - 40.0f - 240.0f + (240.0f - UpdateButton.w) / 2.0f;
		CFreedomUpdater &Updater = GameClient()->m_FreedomUpdater;
		const bool Russian = str_find_nocase(g_Config.m_ClLanguagefile, "russian") != nullptr;
		char aLabel[128];
		switch(Updater.State())
		{
		case CFreedomUpdater::CHECKING:
			str_copy(aLabel, Russian ? "Проверка обновлений..." : "Checking for updates...");
			break;
		case CFreedomUpdater::AVAILABLE:
			str_format(aLabel, sizeof(aLabel), Russian ? "Обновить до %s" : "Update to %s", Updater.LatestVersion());
			break;
		case CFreedomUpdater::DOWNLOADING:
			str_format(aLabel, sizeof(aLabel), Russian ? "Загрузка %d%%" : "Downloading %d%%", (int)(Updater.Progress() * 100.0f));
			break;
		case CFreedomUpdater::READY:
			str_copy(aLabel, Russian ? "Перезапустить" : "Restart");
			break;
		case CFreedomUpdater::FAILED:
			str_copy(aLabel, Russian ? "Ошибка: проверить снова" : "Failed: check again");
			break;
		default:
			str_copy(aLabel, Russian ? "Проверить обновления" : "Check updates");
			break;
		}
		const bool Highlight = Updater.State() == CFreedomUpdater::AVAILABLE || Updater.State() == CFreedomUpdater::READY;
		static CButtonContainer s_UpdateButton;
		if(Updater.State() == CFreedomUpdater::DOWNLOADING)
			Ui()->RenderProgressBar(UpdateButton, Updater.Progress());
		if(GameClient()->m_Menus.DoButton_Menu(&s_UpdateButton, aLabel, 0, &UpdateButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, Rounding, 0.25f, Highlight ? ColorRGBA(0.2f, 0.6f, 0.25f, 0.55f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
		{
			if(Updater.State() == CFreedomUpdater::AVAILABLE)
				Updater.StartUpdate();
			else if(Updater.State() == CFreedomUpdater::READY)
				Client()->Restart();
			else if(Updater.State() != CFreedomUpdater::DOWNLOADING && Updater.State() != CFreedomUpdater::CHECKING)
				Updater.Check();
		}
		if(Updater.State() == CFreedomUpdater::FAILED)
			GameClient()->m_Tooltips.DoToolTip(&s_UpdateButton, &UpdateButton, Updater.Error());
	}

	Menu.HSplitBottom(40.0f, &Menu, &Button);
	// Freedom: quit button bottom right, aligned with the right button column
	Button.w = 240.0f;
	Button.x = MainView.x + MainView.w - 40.0f - Button.w;
	static CButtonContainer s_QuitButton;
	bool UsedEscape = false;
	if(GameClient()->m_Menus.DoButton_Menu(&s_QuitButton, Localize("Quit"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || (UsedEscape = Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE)) || CheckHotKey(KEY_Q))
	{
		if(UsedEscape || GameClient()->Editor()->HasUnsavedData() || (GameClient()->CurrentRaceTime() / 60 >= g_Config.m_ClConfirmQuitTime && g_Config.m_ClConfirmQuitTime >= 0))
		{
			GameClient()->m_Menus.ShowQuitPopup();
		}
		else
		{
			Client()->Quit();
		}
	}
	const CUIRect QuitRect = Button;

	// right column: 5 buttons (40 high, 5 apart), vertically centered a bit below the middle
	{
		const float ColW = 240.0f;
		const float ColH = 5 * 40.0f + 4 * 5.0f;
		Menu.x = MainView.x + MainView.w - 40.0f - ColW;
		Menu.w = ColW;
		Menu.y = MainView.y + MainView.h * 0.52f - ColH / 2.0f;
		Menu.h = ColH;
		if(Redesign)
		{
			// glass card around the column
			CUIRect Card = {Menu.x - 14.0f, Menu.y - 14.0f, Menu.w + 28.0f, Menu.h + 28.0f};
			if(MenuTheme::Style() == MenuTheme::STYLE_GLASS || MenuTheme::Style() == MenuTheme::STYLE_FLAT)
				MenuTheme::DrawCard(Card, ColorRGBA(1.0f, 1.0f, 1.0f, 0.1f), ColorRGBA(0.03f, 0.03f, 0.045f, 0.72f), 20.0f);
		}
	}
	// icon on the left side of a start menu button (redesign only)
	const auto DrawStartIcon = [&](const CUIRect &Btn, const char *pIcon) {
		if(!Redesign)
			return;
		CUIRect Icon;
		Btn.VSplitLeft(40.0f, &Icon, nullptr);
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.7f);
		Ui()->DoLabel(&Icon, pIcon, 13.0f, TEXTALIGN_MC);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		TextRender()->SetRenderFlags(0);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
	};
	DrawStartIcon(QuitRect, FontIcon::POWER_OFF);
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_SettingsButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_SettingsButton, Localize("Settings"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_S))
		NewPage = CMenus::PAGE_SETTINGS;
	DrawStartIcon(Button, FontIcon::GEAR);

	Menu.HSplitBottom(5.0f, &Menu, nullptr); // little space
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_LocalServerButton;

	const bool LocalServerRunning = GameClient()->m_LocalServer.IsServerRunning();
	if(GameClient()->m_Menus.DoButton_Menu(&s_LocalServerButton, LocalServerRunning ? Localize("Stop server") : Localize("Run server"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, LocalServerRunning ? ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || (CheckHotKey(KEY_R) && Input()->KeyPress(KEY_R)))
	{
		if(LocalServerRunning)
		{
			GameClient()->m_LocalServer.KillServer();
		}
		else
		{
			GameClient()->m_LocalServer.RunServer({});
		}
	}
	DrawStartIcon(Button, LocalServerRunning ? FontIcon::STOP : FontIcon::NETWORK_WIRED);

	Menu.HSplitBottom(5.0f, &Menu, nullptr); // little space
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_MapEditorButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_MapEditorButton, Localize("Editor"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, GameClient()->Editor()->HasUnsavedData() ? ColorRGBA(0.0f, 1.0f, 0.0f, 0.25f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_E))
	{
		g_Config.m_ClEditor = 1;
		Input()->MouseModeRelative();
	}
	DrawStartIcon(Button, FontIcon::PEN_TO_SQUARE);

	Menu.HSplitBottom(5.0f, &Menu, nullptr); // little space
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_DemoButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_DemoButton, Localize("Demos"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || CheckHotKey(KEY_D))
	{
		NewPage = CMenus::PAGE_DEMOS;
	}
	DrawStartIcon(Button, FontIcon::CLAPPERBOARD);

	Menu.HSplitBottom(5.0f, &Menu, nullptr); // little space
	Menu.HSplitBottom(40.0f, &Menu, &Button);
	static CButtonContainer s_PlayButton;
	if(GameClient()->m_Menus.DoButton_Menu(&s_PlayButton, Localize("Play", "Start menu"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, Rounding, 0.5f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) || Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) || CheckHotKey(KEY_P))
	{
		NewPage = g_Config.m_UiPage >= CMenus::PAGE_INTERNET && g_Config.m_UiPage <= CMenus::PAGE_FAVORITE_COMMUNITY_5 ? g_Config.m_UiPage : CMenus::PAGE_INTERNET;
	}
	DrawStartIcon(Button, FontIcon::PLAY);

#if defined(CONF_AUTOUPDATE)
	CUIRect UpdateToDateText;
	MainView.HSplitTop(15.0f, &UpdateToDateText, nullptr);
	UpdateToDateText.VSplitRight(40.0f, &UpdateToDateText, nullptr);
	if(!GameClient()->m_TClient.NeedUpdate() && GameClient()->m_TClient.m_FetchedTClientInfo)
	{
		Ui()->DoLabel(&UpdateToDateText, TCLocalize("(On Latest)"), 14.0f, TEXTALIGN_MR);
	}
	else
	{
		Ui()->DoLabel(&UpdateToDateText, TCLocalize("(Fetching Update Info)"), 14.0f, TEXTALIGN_MR);
	}
#endif

	CUIRect VersionUpdate;
	MainView.HSplitBottom(20.0f, nullptr, &VersionUpdate);
	VersionUpdate.VMargin(VMargin, &VersionUpdate);
#if defined(CONF_AUTOUPDATE)
	CUIRect UpdateButton;
	VersionUpdate.VSplitRight(100.0f, &VersionUpdate, &UpdateButton);
	VersionUpdate.VSplitRight(10.0f, &VersionUpdate, nullptr);

	char aBuf[128];
	const IUpdater::EUpdaterState State = Updater()->GetCurrentState();
	const bool NeedUpdate = GameClient()->m_TClient.NeedUpdate();

	if(State == IUpdater::CLEAN && NeedUpdate)
	{
		static CButtonContainer s_VersionUpdate;
		if(GameClient()->m_Menus.DoButton_Menu(&s_VersionUpdate, Localize("Update now"), 0, &UpdateButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
		{
			Updater()->InitiateUpdate();
		}
	}
	else if(State == IUpdater::NEED_RESTART)
	{
		static CButtonContainer s_VersionUpdate;
		if(GameClient()->m_Menus.DoButton_Menu(&s_VersionUpdate, Localize("Restart"), 0, &UpdateButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
		{
			Client()->Restart();
		}
	}
	else if(State >= IUpdater::GETTING_MANIFEST && State < IUpdater::NEED_RESTART)
	{
		Ui()->RenderProgressBar(UpdateButton, Updater()->GetCurrentPercent() / 100.0f);
	}

	if(State == IUpdater::CLEAN && NeedUpdate)
	{
		str_format(aBuf, sizeof(aBuf), Localize("TClient %s is out!"), GameClient()->m_TClient.m_aVersionStr);
		TextRender()->TextColor(1.0f, 0.4f, 0.4f, 1.0f);
	}
	else if(State == IUpdater::CLEAN)
	{
		aBuf[0] = '\0';
	}
	else if(State >= IUpdater::GETTING_MANIFEST && State < IUpdater::NEED_RESTART)
	{
		char aCurrentFile[64];
		Updater()->GetCurrentFile(aCurrentFile, sizeof(aCurrentFile));
		str_format(aBuf, sizeof(aBuf), Localize("Downloading %s:"), aCurrentFile);
	}
	else if(State == IUpdater::FAIL)
	{
		str_copy(aBuf, Localize("Update failed! Check log…"));
		TextRender()->TextColor(1.0f, 0.4f, 0.4f, 1.0f);
	}
	else if(State == IUpdater::NEED_RESTART)
	{
		str_copy(aBuf, Localize("DDNet Client updated!"));
		TextRender()->TextColor(1.0f, 0.4f, 0.4f, 1.0f);
	}
	Ui()->DoLabel(&VersionUpdate, aBuf, 14.0f, TEXTALIGN_ML);
	TextRender()->TextColor(TextRender()->DefaultTextColor());
#elif defined(CONF_INFORM_UPDATE)
	if(str_comp(Client()->LatestVersion(), "0") != 0 && false)
	{
		CUIRect DownloadButton;
		VersionUpdate.VSplitRight(100.0f, &VersionUpdate, &DownloadButton);
		VersionUpdate.VSplitRight(10.0f, &VersionUpdate, nullptr);

		static CButtonContainer s_DownloadButton;
		if(GameClient()->m_Menus.DoButton_Menu(&s_DownloadButton, Localize("Download"), 0, &DownloadButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)))
		{
			Client()->ViewLink("https://ddnet.org/downloads/");
		}

		char aBuf[64];
		str_format(aBuf, sizeof(aBuf), Localize("DDNet %s is out!"), Client()->LatestVersion());
		SLabelProperties UpdateLabelProps;
		UpdateLabelProps.SetColor(ColorRGBA(1.0f, 0.4f, 0.4f, 1.0f));
		Ui()->DoLabel(&VersionUpdate, aBuf, 14.0f, TEXTALIGN_ML, UpdateLabelProps);
	}
#endif


	if(NewPage != -1)
	{
		GameClient()->m_Menus.SetShowStart(false);
		GameClient()->m_Menus.SetMenuPage(NewPage);
	}
}

bool CMenusStart::CheckHotKey(int Key) const
{
	return !Input()->ShiftIsPressed() && !Input()->ModifierIsPressed() && !Input()->AltIsPressed() && // no modifier
	       Input()->KeyPress(Key) &&
	       !GameClient()->m_GameConsole.IsActive();
}

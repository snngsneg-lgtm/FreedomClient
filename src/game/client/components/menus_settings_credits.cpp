#include "menus.h"

#include <base/str.h>
#include <base/time.h>
#include <engine/font_icons.h>
#include <engine/shared/config.h>
#include <engine/storage.h>
#include <game/client/ui.h>
#include <game/client/ui_scrollregion.h>
#include <game/client/gameclient.h>
#include <game/client/components/bestclient/ui_theme/ui_font.h>
#include <game/client/components/freedomclient/menu_theme.h>
#include <game/client/components/hud_layout.h>
#include <game/client/components/tclient/inputs.h>
#include <game/localization.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <array>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
enum EFreedomClientTab
{
	FREEDOM_TAB_GAMEPLAY,
	FREEDOM_TAB_VISUALS,
	FREEDOM_TAB_TOOLS,
	FREEDOM_TAB_ABOUT,
	FREEDOM_TAB_COUNT,
};

int s_FreedomClientTab = FREEDOM_TAB_GAMEPLAY;

const char *FreedomText(const char *pRussian, const char *pEnglish)
{
	return str_find_nocase(g_Config.m_ClLanguagefile, "russian") ? pRussian : pEnglish;
}

void DrawSettingsCards(std::vector<CUIRect> &vCards, float ScrollOffset = 0.0f, float PreviousScrollOffset = 0.0f)
{
	for(const CUIRect &Section : vCards)
	{
		CUIRect Card = Section;
		Card.y += ScrollOffset - PreviousScrollOffset;
		Card.x -= 8.0f;
		Card.w += 16.0f;
		Card.y -= 8.0f;
		Card.h += 16.0f;
		Card.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 10.0f);
	}
	vCards.clear();
}

// A scrollable settings column made of cards (Visuals / Tools tabs)
struct SFreedomColumn
{
	CScrollRegion m_ScrollRegion;
	std::vector<CUIRect> m_vCards;
	float m_LastContentY = 0.0f;
	SFreedomColumn *m_pScrollOwner = nullptr; // the column whose scroll region holds this one
};

// Freedom: both columns in one scroll region: the whole page scrolls at once, not each column
void BeginFreedomColumns(SFreedomColumn &Left, SFreedomColumn &Right, CUIRect View, CUIRect *pLeft, CUIRect *pRight)
{
	CScrollRegionParams Params;
	Params.m_ScrollUnit = 60.0f;
	Params.m_ScrollbarMargin = 5.0f;
	Left.m_ScrollRegion.Begin(&View, &Params);
	Right.m_pScrollOwner = &Left;
	// Cards were recorded last frame; move them by the scroll delta since then
	DrawSettingsCards(Left.m_vCards, View.y, Left.m_LastContentY);
	DrawSettingsCards(Right.m_vCards, View.y, Left.m_LastContentY);
	Left.m_LastContentY = View.y;
	View.HSplitTop(10.0f, nullptr, &View);
	View.VSplitMid(pLeft, pRight, 20.0f);
	pLeft->VMargin(10.0f, pLeft);
	pRight->VMargin(10.0f, pRight);
}

void EndFreedomSection(SFreedomColumn &Column, CUIRect &View, float StartY)
{
	const CUIRect Card = {View.x, StartY, View.w, View.y - StartY};
	Column.m_vCards.push_back(Card);
	CUIRect Extent = Card;
	Extent.h += 12.0f;
	(Column.m_pScrollOwner ? Column.m_pScrollOwner : &Column)->m_ScrollRegion.AddRect(Extent);
	View.HSplitTop(20.0f, nullptr, &View);
}
}

void CMenus::RenderSettingsFreedomClient(CUIRect MainView)
{
	// restyle buttons/dropdowns on this page only (reset on every return path)
	struct SFreedomStyleScope
	{
		SFreedomStyleScope() { CUi::ms_FreedomStyle = true; }
		~SFreedomStyleScope() { CUi::ms_FreedomStyle = false; }
	} FreedomStyleScope;

	// Rounded, translucent tab bar (BestClient look): one pill with the tabs inside,
	// the highlight of the active tab slides to the clicked one
	{
		CUIRect TabBar, TabButton;
		MainView.HSplitTop(28.0f, &TabBar, &MainView);
		static CButtonContainer s_aTabButtons[FREEDOM_TAB_COUNT];
		const char *apTabNames[FREEDOM_TAB_COUNT] = {
			FreedomText("Геймплей", "Gameplay"),
			FreedomText("Визуалы", "Visuals"),
			FreedomText("Инструменты", "Tools"),
			FreedomText("О разработчиках", "About Developers")};

		const float Rounding = TabBar.h / 2.0f;
		TabBar.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.2f), IGraphics::CORNER_ALL, Rounding);
		CUIRect Inner;
		TabBar.Margin(3.0f, &Inner);
		const float TabWidth = Inner.w / FREEDOM_TAB_COUNT;

		// sliding highlight
		static float s_HighlightX = -1.0f;
		const float TargetX = Inner.x + TabWidth * s_FreedomClientTab;
		if(s_HighlightX < 0.0f)
			s_HighlightX = TargetX;
		s_HighlightX += (TargetX - s_HighlightX) * std::clamp(Client()->RenderFrameTime() * 14.0f, 0.0f, 1.0f);
		if(absolute(TargetX - s_HighlightX) < 0.5f)
			s_HighlightX = TargetX;
		CUIRect Highlight = {s_HighlightX, Inner.y, TabWidth, Inner.h};
		Highlight.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.16f), IGraphics::CORNER_ALL, Inner.h / 2.0f);

		CUIRect Row = Inner;
		for(int i = 0; i < FREEDOM_TAB_COUNT; ++i)
		{
			Row.VSplitLeft(TabWidth, &TabButton, &Row);
			const bool Active = s_FreedomClientTab == i;
			if(!Active && Ui()->HotItem() == &s_aTabButtons[i])
				TabButton.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.07f), IGraphics::CORNER_ALL, TabButton.h / 2.0f);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, Active ? 1.0f : 0.65f);
			Ui()->DoLabel(&TabButton, apTabNames[i], 13.0f, TEXTALIGN_MC);
			TextRender()->TextColor(TextRender()->DefaultTextColor());
			if(Ui()->DoButtonLogic(&s_aTabButtons[i], Active, &TabButton, BUTTONFLAG_LEFT))
				s_FreedomClientTab = i;
		}
	}
	MainView.HSplitTop(10.0f, nullptr, &MainView);

	if(s_FreedomClientTab == FREEDOM_TAB_ABOUT)
	{
		CUIRect Left, Right, Label, Row, ButtonLeft, ButtonRight;
		MainView.VSplitMid(&Left, &Right, 20.0f);

		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Ссылки Freedom Client", "Freedom Client Links"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(8.0f, nullptr, &Left);
		Left.HSplitTop(36.0f, &Row, &Left);
		Row.VSplitMid(&ButtonLeft, &ButtonRight, 5.0f);
		static CButtonContainer s_DiscordButton, s_WebsiteButton;
		if(DoButton_Menu(&s_DiscordButton, "Discord", 0, &ButtonLeft))
			Client()->ViewLink("https://discord.gg/y7MUF7q5Tu");
		if(DoButton_Menu(&s_WebsiteButton, FreedomText("Сайт", "Website"), 0, &ButtonRight))
			Client()->ViewLink("https://freedom.teeworlds.xyz");

		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Разработчики Freedom Client", "Freedom Client Developers"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(8.0f, nullptr, &Right);

		// Developer cards like in BestClient: the tee looks at the cursor,
		// clicking it plays a random emote for a moment
		struct SDevEmoteState
		{
			CButtonContainer m_Button;
			int m_Emote = EMOTE_NORMAL;
			float m_EndTime = 0.0f;
		};
		const auto DoDevCard = [&](SDevEmoteState &State, const char *pName, const char *pSkin, const char *pBackupSkin, CButtonContainer *pLinkButton, const char *pLink) {
			const float TeeSize = 64.0f;
			const float NameFontSize = 24.0f;
			const float CardSize = TeeSize + 10.0f;
			CUIRect Card, TeeRect, NameRect, LinkRect;
			Right.HSplitTop(CardSize, &Card, &Right);
			Card.VSplitLeft(CardSize, &TeeRect, &NameRect);
			NameRect.VSplitLeft(TextRender()->TextWidth(NameFontSize, pName), &NameRect, &LinkRect);
			Ui()->DoLabel(&NameRect, pName, NameFontSize, TEXTALIGN_ML);
			if(pLinkButton)
			{
				// small translucent "GitHub ↗" pill
				const char *pLinkLabel = "GitHub";
				const float LinkFontSize = 11.0f;
				const float IconSize = 9.0f;
				const float PillH = 20.0f;
				const float PillW = TextRender()->TextWidth(LinkFontSize, pLinkLabel) + IconSize + 4.0f + 16.0f;
				LinkRect.VSplitLeft(10.0f, nullptr, &LinkRect);
				LinkRect.w = PillW;
				LinkRect.h = PillH;
				LinkRect.y = NameRect.y + (NameRect.h - PillH) / 2.0f;
				const bool Hot = Ui()->HotItem() == pLinkButton;
				LinkRect.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, Hot ? 0.22f : 0.12f), IGraphics::CORNER_ALL, PillH / 2.0f);
				CUIRect PillContent, PillText, PillIcon;
				LinkRect.VMargin(8.0f, &PillContent);
				PillContent.VSplitRight(IconSize, &PillText, &PillIcon);
				PillText.VSplitRight(4.0f, &PillText, nullptr);
				TextRender()->TextColor(1.0f, 1.0f, 1.0f, Hot ? 1.0f : 0.8f);
				Ui()->DoLabel(&PillText, pLinkLabel, LinkFontSize, TEXTALIGN_ML);
				TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
				Ui()->DoLabel(&PillIcon, FontIcon::ARROW_UP_RIGHT_FROM_SQUARE, IconSize, TEXTALIGN_MC);
				TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
				TextRender()->TextColor(TextRender()->DefaultTextColor());
				if(Ui()->DoButtonLogic(pLinkButton, 0, &LinkRect, BUTTONFLAG_LEFT))
					Client()->ViewLink(pLink);
			}

			const float Now = Client()->GlobalTime();
			if(Ui()->DoButtonLogic(&State.m_Button, 0, &TeeRect, BUTTONFLAG_LEFT))
			{
				// a random emote other than normal and different from the current one
				int NewEmote = State.m_Emote;
				while(NewEmote == State.m_Emote)
					NewEmote = 1 + std::rand() % (NUM_EMOTES - 1);
				State.m_Emote = NewEmote;
				State.m_EndTime = Now + 1.5f;
			}
			if(State.m_Emote != EMOTE_NORMAL && Now >= State.m_EndTime)
				State.m_Emote = EMOTE_NORMAL;
			const bool EmoteActive = State.m_Emote != EMOTE_NORMAL;
			RenderDevSkin(TeeRect.Center(), TeeSize, pSkin, pBackupSkin, false, 0, 0, State.m_Emote, false, true,
				ColorRGBA(0, 0, 0, 0), ColorRGBA(0, 0, 0, 0), !EmoteActive);
		};

		static SDevEmoteState s_StrawTee;
		static CButtonContainer s_GithubButton;
		DoDevCard(s_StrawTee, "king страв", "ahl_blackbop", "default", &s_GithubButton, "https://github.com/snngsneg-lgtm");
		return;
	}

	if(s_FreedomClientTab == FREEDOM_TAB_VISUALS)
	{
		RenderFreedomVisualsTab(MainView);
		return;
	}
	if(s_FreedomClientTab == FREEDOM_TAB_TOOLS)
	{
		RenderFreedomToolsTab(MainView);
		return;
	}

	const float LineSize = 20.0f;
	const float MarginSmall = 5.0f;
	CUIRect Row, Label, Button;
	CUIRect LeftView, RightView;
	MainView.VSplitMid(&LeftView, &RightView, 20.0f);
	LeftView.Margin(16.0f, &MainView);
	RightView.Margin(16.0f, &RightView);

	static CScrollRegion s_ScrollRegion;
	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollUnit = 60.0f;
	ScrollParams.m_ScrollbarMargin = 5.0f;
	static std::vector<CUIRect> s_LeftSectionCards;
	static float s_PrevLeftScrollOffset = 0.0f;
	const float LeftScrollOffset = MainView.y;
	DrawSettingsCards(s_LeftSectionCards, LeftScrollOffset, s_PrevLeftScrollOffset);
	s_PrevLeftScrollOffset = LeftScrollOffset;
	s_ScrollRegion.Begin(&MainView, &ScrollParams);
	MainView.HSplitTop(8.0f, nullptr, &MainView);
	float LeftSectionStartY = MainView.y;

	MainView.HSplitTop(LineSize, &Label, &MainView);
	Ui()->DoLabel(&Label, FreedomText("Режим Fast Input", "Fast Input Mode"), 20.0f, TEXTALIGN_ML);
	s_ScrollRegion.AddRect(Label);

	MainView.HSplitTop(MarginSmall, nullptr, &MainView);
	MainView.HSplitTop(LineSize, &Row, &MainView);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_TcFastInput, FreedomText("Включить Fast Input", "Enable Fast Input"), &g_Config.m_TcFastInput, &Row, LineSize);
	s_ScrollRegion.AddRect(Row);

	if(g_Config.m_TcFastInput)
	{
		static constexpr std::array<int, 12> s_aInputModes = {
			TC_INPUT_MODE_FREEDOM,
			TC_INPUT_MODE_FAST,
			TC_INPUT_MODE_OLD_FAST,
			TC_INPUT_MODE_BEST,
			TC_INPUT_MODE_SAIKO,
			TC_INPUT_MODE_SAIKO_PLUS,
			TC_INPUT_MODE_DELTA,
			TC_INPUT_MODE_F,
			TC_INPUT_MODE_MEOW,
			TC_INPUT_MODE_CLOUD,
			TC_INPUT_MODE_NEXT,
			TC_INPUT_MODE_SNOW};
		std::array<const char *, 12> aInputModeNames = {
			"Freedom",
			"Fast",
			"Old Fast",
			"Best",
			"Saiko",
			"Saiko+",
			"Delta",
			"F",
			"Meow Input",
			"Cloud Input",
			"Next Input",
			"Snow Input"};

		MainView.HSplitTop(MarginSmall, nullptr, &MainView);
		MainView.HSplitTop(LineSize, &Row, &MainView);
		Row.VSplitLeft(110.0f, &Label, &Button);
		Ui()->DoLabel(&Label, FreedomText("Режим", "Input"), 12.0f, TEXTALIGN_ML);

		int SelectedMode = 0;
		for(size_t i = 0; i < s_aInputModes.size(); ++i)
			if(s_aInputModes[i] == g_Config.m_TcFastInputMode)
				SelectedMode = i;
		static CUi::SDropDownState s_InputModeDropDownState;
		static CScrollRegion s_InputModeDropDownScrollRegion;
		s_InputModeDropDownState.m_SelectionPopupContext.m_pScrollRegion = &s_InputModeDropDownScrollRegion;
		const int NewSelectedMode = Ui()->DoDropDown(&Button, SelectedMode, aInputModeNames.data(), aInputModeNames.size(), s_InputModeDropDownState);
		if(NewSelectedMode >= 0 && NewSelectedMode < (int)s_aInputModes.size())
			g_Config.m_TcFastInputMode = s_aInputModes[NewSelectedMode];
		s_ScrollRegion.AddRect(Row);

		const auto DoTickAmountSlider = [&](int *pValue, const char *pLabel, int Max, int Scale) {
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Row, &MainView);
			char aBuf[128];
			str_format(aBuf, sizeof(aBuf), "%s: %.2f %s", pLabel, *pValue / (float)Scale, FreedomText("тика", "ticks"));
			Row.VSplitMid(&Label, &Button, 10.0f);
			Ui()->DoLabel(&Label, aBuf, Label.h * CUi::ms_FontmodHeight * 0.8f, TEXTALIGN_ML);
			const float RelativeValue = *pValue / (float)Max;
			const float NewRelativeValue = Ui()->DoScrollbarH(pValue, &Button, RelativeValue);
			*pValue = std::clamp((int)(NewRelativeValue * Max + 0.5f), 0, Max);
			s_ScrollRegion.AddRect(Row);
		};
		const auto DoInputCheckbox = [&](int *pValue, const char *pLabel) {
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Row, &MainView);
			DoButton_CheckBoxAutoVMarginAndSet(pValue, pLabel, pValue, &Row, LineSize);
			s_ScrollRegion.AddRect(Row);
		};

		switch(g_Config.m_TcFastInputMode)
		{
		case TC_INPUT_MODE_FREEDOM:
			DoTickAmountSlider(&g_Config.m_FcFreedomInputTicks, FreedomText("Смещение предсказания", "Prediction offset"), 500, 100);
			DoInputCheckbox(&g_Config.m_FcFreedomInputOthers, FreedomText("Применять Freedom к другим игрокам", "Apply Freedom to other players"));
			break;
		case TC_INPUT_MODE_FAST:
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Row, &MainView);
			Button = Row;
			DoSliderWithScaledValue(&g_Config.m_TcFastInputAmount, &g_Config.m_TcFastInputAmount, &Button, FreedomText("Смещение предсказания", "Prediction offset"), 1, 40, 1, &CUi::ms_LinearScrollbarScale, CUi::SCROLLBAR_OPTION_NOCLAMPVALUE, "мс");
			s_ScrollRegion.AddRect(Button);
			DoInputCheckbox(&g_Config.m_TcFastInputOthers, FreedomText("Применять Fast Input к другим игрокам", "Apply Fast Input to other players"));
			break;
		case TC_INPUT_MODE_OLD_FAST:
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Row, &MainView);
			Button = Row;
			DoSliderWithScaledValue(&g_Config.m_TcOldFastInputAmount, &g_Config.m_TcOldFastInputAmount, &Button, FreedomText("Смещение предсказания", "Prediction offset"), 1, 50, 1, &CUi::ms_LinearScrollbarScale, CUi::SCROLLBAR_OPTION_NOCLAMPVALUE, "мс");
			s_ScrollRegion.AddRect(Button);
			DoInputCheckbox(&g_Config.m_TcOldFastInputOthers, FreedomText("Применять Old Fast к другим игрокам", "Apply Old Fast to other players"));
			break;
		case TC_INPUT_MODE_BEST:
			DoTickAmountSlider(&g_Config.m_TcBestInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 1000, 100);
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Button, &MainView);
			Ui()->DoScrollbarOption(&g_Config.m_TcBestInputSmoothing, &g_Config.m_TcBestInputSmoothing, &Button, FreedomText("Сглаживание", "Smoothing"), 0, 100, &CUi::ms_LinearScrollbarScale, 0, "%");
			s_ScrollRegion.AddRect(Button);
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Button, &MainView);
			Ui()->DoScrollbarOption(&g_Config.m_TcBestInputLatencyComp, &g_Config.m_TcBestInputLatencyComp, &Button, FreedomText("Компенсация задержки", "Latency compensation"), 0, 50, &CUi::ms_LinearScrollbarScale, 0, "%");
			s_ScrollRegion.AddRect(Button);
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Label, &MainView);
			Ui()->DoLabel(&Label, FreedomText("Интерполяция", "Interpolation"), Label.h * CUi::ms_FontmodHeight * 0.8f, TEXTALIGN_ML);
			s_ScrollRegion.AddRect(Label);
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Row, &MainView);
			Button = Row;
			{
				static CButtonContainer s_aInterpolationButtons[3];
				const char *apInterpolationNames[] = {
					FreedomText("Линейная", "Linear"),
					FreedomText("Кубическая", "Cubic"),
					FreedomText("Плавная", "Smooth")};
				constexpr int aInterpolationValues[] = {1, 2, 3};
				const float Spacing = 2.0f;
				const float ButtonWidth = (Button.w - Spacing * 2.0f) / 3.0f;
				for(int i = 0; i < 3; ++i)
				{
					CUIRect InterpolationButton;
					if(i < 2)
					{
						Button.VSplitLeft(ButtonWidth, &InterpolationButton, &Button);
						Button.VSplitLeft(Spacing, nullptr, &Button);
					}
					else
						InterpolationButton = Button;
					InterpolationButton.HMargin(2.0f, &InterpolationButton);
					const int Corners = i == 0 ? IGraphics::CORNER_L : i == 2 ? IGraphics::CORNER_R : IGraphics::CORNER_NONE;
					if(DoButton_Menu(&s_aInterpolationButtons[i], apInterpolationNames[i], g_Config.m_TcBestInputInterpolation == aInterpolationValues[i], &InterpolationButton, BUTTONFLAG_LEFT, nullptr, Corners))
						g_Config.m_TcBestInputInterpolation = aInterpolationValues[i];
				}
			}
			s_ScrollRegion.AddRect(Row);
			DoInputCheckbox(&g_Config.m_TcBestInputOthers, FreedomText("Применять Best Input к другим игрокам", "Apply Best Input to other players"));
			break;
		case TC_INPUT_MODE_SAIKO:
			DoTickAmountSlider(&g_Config.m_TcSaikoInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 500, 100);
			DoInputCheckbox(&g_Config.m_TcSaikoInputOthers, FreedomText("Применять Saiko к другим игрокам", "Apply Saiko to other players"));
			break;
		case TC_INPUT_MODE_SAIKO_PLUS:
			DoTickAmountSlider(&g_Config.m_TcSaikoPlusInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 500, 100);
			DoInputCheckbox(&g_Config.m_TcSaikoPlusInputOthers, FreedomText("Применять Saiko+ к другим игрокам", "Apply Saiko+ to other players"));
			break;
		case TC_INPUT_MODE_DELTA:
			DoTickAmountSlider(&g_Config.m_TcDeltaInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 500, 100);
			DoInputCheckbox(&g_Config.m_TcDeltaInputOthers, FreedomText("Применять Delta к другим игрокам", "Apply Delta to other players"));
			break;
		case TC_INPUT_MODE_F:
			DoTickAmountSlider(&g_Config.m_TcFInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 5000, 1000);
			DoInputCheckbox(&g_Config.m_TcFInputOthers, FreedomText("Применять F к другим игрокам", "Apply F to other players"));
			break;
		case TC_INPUT_MODE_MEOW:
			DoTickAmountSlider(&g_Config.m_TcMeowInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 500, 100);
			DoInputCheckbox(&g_Config.m_TcMeowInputOthers, FreedomText("Применять Meow Input к другим игрокам", "Apply Meow Input to other players"));
			break;
		case TC_INPUT_MODE_CLOUD:
			DoTickAmountSlider(&g_Config.m_TcCloudInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 500, 100);
			DoInputCheckbox(&g_Config.m_TcCloudInputOthers, FreedomText("Применять Cloud Input к другим игрокам", "Apply Cloud Input to other players"));
			break;
		case TC_INPUT_MODE_NEXT:
			DoTickAmountSlider(&g_Config.m_TcNextInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 500, 100);
			DoInputCheckbox(&g_Config.m_TcNextInputOthers, FreedomText("Применять Next Input к другим игрокам", "Apply Next Input to other players"));
			break;
		case TC_INPUT_MODE_SNOW:
			DoTickAmountSlider(&g_Config.m_TcSnowInputAmount, FreedomText("Смещение предсказания", "Prediction offset"), 500, 100);
			DoInputCheckbox(&g_Config.m_TcSnowInputOthers, FreedomText("Применять Snow Input к другим игрокам", "Apply Snow Input to other players"));
			DoInputCheckbox(&g_Config.m_TcSnowInputHookAmountEnabled, FreedomText("Отдельное смещение при хуке", "Separate offset while hooking"));
			if(g_Config.m_TcSnowInputHookAmountEnabled)
			{
				MainView.HSplitTop(MarginSmall, nullptr, &MainView);
				MainView.HSplitTop(LineSize, &Button, &MainView);
				Ui()->DoScrollbarOption(&g_Config.m_TcSnowInputHookAmount, &g_Config.m_TcSnowInputHookAmount, &Button, FreedomText("Смещение при хуке", "Hook offset"), 1, 100, &CUi::ms_LinearScrollbarScale, 0, "мс");
				s_ScrollRegion.AddRect(Button);
			}
			break;
		}
	}

	MainView.HSplitTop(MarginSmall, nullptr, &MainView);
	MainView.HSplitTop(LineSize, &Row, &MainView);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_ClSubTickAiming, FreedomText("Прицеливание Sub-Tick", "Sub-Tick aiming"), &g_Config.m_ClSubTickAiming, &Row, LineSize);
	s_ScrollRegion.AddRect(Row);
	MainView.HSplitTop(MarginSmall, nullptr, &MainView);
	MainView.HSplitTop(LineSize, &Row, &MainView);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcInputDebounce, FreedomText("Инпут дебаунс", "Input Debounce"), &g_Config.m_BcInputDebounce, &Row, LineSize);
	s_ScrollRegion.AddRect(Row);
	MainView.HSplitTop(MarginSmall, nullptr, &MainView);
	MainView.HSplitTop(LineSize, &Row, &MainView);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcZeroDelay, "Zero Delay", &g_Config.m_FcZeroDelay, &Row, LineSize);
	s_ScrollRegion.AddRect(Row);
	if(g_Config.m_TcFastInput && g_Config.m_TcFastInputMode == TC_INPUT_MODE_FAST && !g_Config.m_ClSubTickAiming)
	{
		MainView.HSplitTop(LineSize, &Row, &MainView);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_TcFastInputRepredictHook, FreedomText("Повторно предсказывать при изменении направления крюка между тиками (может вызвать задержку)", "Repredict on mid-tick hook direction change (may lag)"), &g_Config.m_TcFastInputRepredictHook, &Row, LineSize);
		s_ScrollRegion.AddRect(Row);
	}

	CUIRect FastInputCard = MainView;
	FastInputCard.y = LeftSectionStartY;
	FastInputCard.h = std::max(MainView.y - LeftSectionStartY, LineSize);
	s_LeftSectionCards.push_back(FastInputCard);

	// a section of the left column: a title, its rows, a card behind it
	const auto LeftSection = [&](const char *pTitle, auto &&Rows) {
		MainView.HSplitTop(18.0f, nullptr, &MainView);
		const float StartY = MainView.y;
		MainView.HSplitTop(LineSize, &Label, &MainView);
		Ui()->DoLabel(&Label, pTitle, 20.0f, TEXTALIGN_ML);
		s_ScrollRegion.AddRect(Label);
		Rows();
		CUIRect Card = MainView;
		Card.y = StartY;
		Card.h = std::max(MainView.y - StartY, LineSize);
		s_LeftSectionCards.push_back(Card);
	};

	// Focus mode: hides what distracts
	LeftSection(FreedomText("Фокус-режим", "Focus Mode"), [&]() {
		const auto DoFocusCheckbox = [&](int *pValue, const char *pLabel) {
			MainView.HSplitTop(MarginSmall, nullptr, &MainView);
			MainView.HSplitTop(LineSize, &Row, &MainView);
			DoButton_CheckBoxAutoVMarginAndSet(pValue, pLabel, pValue, &Row, LineSize);
			s_ScrollRegion.AddRect(Row);
		};
		DoFocusCheckbox(&g_Config.m_ClFocusMode, FreedomText("Включить", "Enable"));
		if(g_Config.m_ClFocusMode)
		{
			DoFocusCheckbox(&g_Config.m_ClFocusModeHideHud, FreedomText("Скрывать HUD", "Hide the HUD"));
			DoFocusCheckbox(&g_Config.m_ClFocusModeHideNames, FreedomText("Скрывать ники", "Hide names"));
			DoFocusCheckbox(&g_Config.m_ClFocusModeHideChat, FreedomText("Скрывать чат", "Hide the chat"));
			DoFocusCheckbox(&g_Config.m_ClFocusModeHideEmotes, FreedomText("Скрывать эмоции", "Hide emoticons"));
		}
		MainView.HSplitTop(MarginSmall, nullptr, &MainView);
		CUIRect KeyRow = MainView;
		static CButtonContainer s_FocusReader, s_FocusClear;
		DoLine_KeyReader(MainView, s_FocusReader, s_FocusClear, FreedomText("Клавиша", "Key"), "toggle p_focus_mode 0 1");
		KeyRow.h = MainView.y - KeyRow.y;
		s_ScrollRegion.AddRect(KeyRow);
	});

	// Hammer radius
	LeftSection(FreedomText("Радиус хаммера", "Hammer Radius"), [&]() {
		static CButtonContainer s_HammerRadiusColor;
		MainView.HSplitTop(MarginSmall, nullptr, &MainView);
		MainView.HSplitTop(LineSize, &Row, &MainView);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcHammerRadius, FreedomText("Показывать область удара", "Show hammer hit area"), &g_Config.m_FcHammerRadius, &Row, LineSize);
		s_ScrollRegion.AddRect(Row);
		MainView.HSplitTop(MarginSmall, nullptr, &MainView);
		MainView.HSplitTop(25.0f, &Row, &MainView);
		DoLine_ColorPicker(&s_HammerRadiusColor, 25.0f, 13.0f, 0.0f, &Row, FreedomText("Цвет", "Color"), &g_Config.m_FcHammerRadiusColor, ColorRGBA(1.0f, 0.35f, 0.25f, 1.0f), false, nullptr, true);
		s_ScrollRegion.AddRect(Row);
		MainView.HSplitTop(LineSize, &Row, &MainView);
		Ui()->DoScrollbarOption(&g_Config.m_FcHammerRadiusAlpha, &g_Config.m_FcHammerRadiusAlpha, &Row, FreedomText("Прозрачность", "Opacity"), 0, 100, &CUi::ms_LinearScrollbarScale, 0, "%");
		s_ScrollRegion.AddRect(Row);
	});

	s_ScrollRegion.End();

	static CScrollRegion s_RightScrollRegion;
	CScrollRegionParams RightScrollParams;
	RightScrollParams.m_ScrollUnit = 60.0f;
	RightScrollParams.m_ScrollbarMargin = 5.0f;
	static std::vector<CUIRect> s_RightSectionCards;
	static float s_PrevRightScrollOffset = 0.0f;
	const float RightScrollOffset = RightView.y;
	DrawSettingsCards(s_RightSectionCards, RightScrollOffset, s_PrevRightScrollOffset);
	s_PrevRightScrollOffset = RightScrollOffset;
	s_RightScrollRegion.Begin(&RightView, &RightScrollParams);
	RightView.HSplitTop(8.0f, nullptr, &RightView);
	const float OptimizerStartY = RightView.y;

	RightView.HSplitTop(LineSize, &Label, &RightView);
	Ui()->DoLabel(&Label, FreedomText("Оптимизатор", "Optimizer"), 20.0f, TEXTALIGN_ML);
	s_RightScrollRegion.AddRect(Label);
	RightView.HSplitTop(MarginSmall, nullptr, &RightView);
	RightView.HSplitTop(LineSize, &Row, &RightView);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcOptimizer, FreedomText("Включить оптимизатор", "Enable optimizer"), &g_Config.m_FcOptimizer, &Row, LineSize);
	s_RightScrollRegion.AddRect(Row);

	// Optimizer options unfold / fold smoothly when the optimizer is toggled
	static float s_OptimizerAnim = g_Config.m_FcOptimizer ? 1.0f : 0.0f;
	{
		const float Target = g_Config.m_FcOptimizer ? 1.0f : 0.0f;
		const float Step = Client()->RenderFrameTime() / 0.2f;
		s_OptimizerAnim = Target > s_OptimizerAnim ? std::min(s_OptimizerAnim + Step, Target) : std::max(s_OptimizerAnim - Step, Target);
	}
	if(s_OptimizerAnim > 0.0f)
	{
		const float Eased = 1.0f - (1.0f - s_OptimizerAnim) * (1.0f - s_OptimizerAnim) * (1.0f - s_OptimizerAnim);
		const float FullHeight = 3.0f * (MarginSmall + LineSize);
		CUIRect Reveal;
		RightView.HSplitTop(FullHeight * Eased, &Reveal, &RightView);
		s_RightScrollRegion.AddRect(Reveal);

		const bool Animating = s_OptimizerAnim < 1.0f;
		if(Animating)
			Ui()->ClipEnable(&Reveal);
		CUIRect Options = Reveal;
		Options.h = FullHeight;
		const auto DoOptimizerCheckbox = [&](int *pValue, const char *pLabel) {
			Options.HSplitTop(MarginSmall, nullptr, &Options);
			Options.HSplitTop(LineSize, &Row, &Options);
			DoButton_CheckBoxAutoVMarginAndSet(pValue, pLabel, pValue, &Row, LineSize);
		};
		DoOptimizerCheckbox(&g_Config.m_FcOptimizerDisableParticles, FreedomText("Отключить частицы", "Disable particles"));
		DoOptimizerCheckbox(&g_Config.m_FcOptimizerDisableQuads, FreedomText("Отключить quad-слои карты", "Disable map quad layers"));
		DoOptimizerCheckbox(&g_Config.m_FcOptimizerDisableHighDetail, FreedomText("Отключить высокую детализацию", "Disable high detail"));
		if(Animating)
			Ui()->ClipDisable();
	}

	CUIRect OptimizerCard = RightView;
	OptimizerCard.y = OptimizerStartY;
	OptimizerCard.h = std::max(RightView.y - OptimizerStartY, LineSize);
	s_RightSectionCards.push_back(OptimizerCard);

#if !defined(CONF_PLATFORM_ANDROID)
	RightView.HSplitTop(18.0f, nullptr, &RightView);
	const float ProcessPriorityStartY = RightView.y;
	RightView.HSplitTop(LineSize, &Label, &RightView);
	Ui()->DoLabel(&Label, FreedomText("Приоритет процессов", "Process Priority"), 20.0f, TEXTALIGN_ML);
	s_RightScrollRegion.AddRect(Label);
	RightView.HSplitTop(MarginSmall, nullptr, &RightView);
	RightView.HSplitTop(LineSize, &Row, &RightView);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcHighProcessPriority, FreedomText("Высокий приоритет Freedom Client", "High Freedom Client priority"), &g_Config.m_FcHighProcessPriority, &Row, LineSize);
	s_RightScrollRegion.AddRect(Row);
	RightView.HSplitTop(MarginSmall, nullptr, &RightView);
	RightView.HSplitTop(LineSize, &Row, &RightView);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcDiscordNormalProcessPriority, FreedomText("Обычный приоритет Discord", "Normal Discord priority"), &g_Config.m_FcDiscordNormalProcessPriority, &Row, LineSize);
	s_RightScrollRegion.AddRect(Row);

	CUIRect ProcessPriorityCard = RightView;
	ProcessPriorityCard.y = ProcessPriorityStartY;
	ProcessPriorityCard.h = std::max(RightView.y - ProcessPriorityStartY, LineSize);
	s_RightSectionCards.push_back(ProcessPriorityCard);
#endif

	// Tee hitbox (BestClient): a dot at the center of your tee
	{
		static CButtonContainer s_HitboxColor;
		RightView.HSplitTop(18.0f, nullptr, &RightView);
		const float HitboxStartY = RightView.y;
		RightView.HSplitTop(LineSize, &Label, &RightView);
		Ui()->DoLabel(&Label, FreedomText("Хитбокс тии", "Tee Hitbox"), 20.0f, TEXTALIGN_ML);
		s_RightScrollRegion.AddRect(Label);
		RightView.HSplitTop(MarginSmall, nullptr, &RightView);
		RightView.HSplitTop(LineSize, &Row, &RightView);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcShowRealHitbox, FreedomText("Точка в центре хитбокса своего тии", "Dot at the center of your hitbox"), &g_Config.m_BcShowRealHitbox, &Row, LineSize);
		s_RightScrollRegion.AddRect(Row);
		RightView.HSplitTop(MarginSmall, nullptr, &RightView);
		RightView.HSplitTop(25.0f, &Row, &RightView);
		DoLine_ColorPicker(&s_HitboxColor, 25.0f, 13.0f, 0.0f, &Row, FreedomText("Цвет", "Color"), &g_Config.m_BcShowRealHitboxColor, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), false, nullptr, true);
		s_RightScrollRegion.AddRect(Row);
		CUIRect HitboxCard = RightView;
		HitboxCard.y = HitboxStartY;
		HitboxCard.h = std::max(RightView.y - HitboxStartY, LineSize);
		s_RightSectionCards.push_back(HitboxCard);
	}
	s_RightScrollRegion.End();
}

/*****************
 * Visuals tab   *
 *****************/
void CMenus::RenderFreedomVisualsTab(CUIRect MainView)
{
	static SFreedomColumn s_LeftColumn, s_RightColumn;
	CUIRect LeftColumn, RightColumn, Label, Row, Button;

	// HUD editor (BestClient): closes the menu and lets you drag, resize and hide HUD elements
	{
		CUIRect HudEditorButton;
		MainView.HSplitTop(34.0f, &HudEditorButton, &MainView);
		MainView.HSplitTop(8.0f, nullptr, &MainView);

		static CButtonContainer s_HudEditorButton;
		const bool CanOpen = Client()->State() == IClient::STATE_ONLINE || Client()->State() == IClient::STATE_DEMOPLAYBACK;

		// smooth hover glow
		static float s_HudHover = 0.0f;
		const bool Hot = Ui()->HotItem() == &s_HudEditorButton;
		const float HoverTarget = Hot && CanOpen ? 1.0f : 0.0f;
		const float Step = Client()->RenderFrameTime() / 0.15f;
		s_HudHover = HoverTarget > s_HudHover ? std::min(s_HudHover + Step, HoverTarget) : std::max(s_HudHover - Step, HoverTarget);
		const bool Pressed = Ui()->CheckActiveItem(&s_HudEditorButton);
		const float Fade = CanOpen ? 1.0f : 0.5f;

		const float Rounding = HudEditorButton.h / 2.0f;
		HudEditorButton.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, (0.12f + 0.08f * s_HudHover - (Pressed ? 0.04f : 0.0f)) * Fade), IGraphics::CORNER_ALL, Rounding);
		const CUIRect Inner = HudEditorButton;

		// centered icon + label
		const char *pLabel = FreedomText("HUD редактор", "HUD editor");
		const float FontSize = 15.0f;
		const float IconSize = 14.0f;
		const float Gap = 8.0f;
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		const float IconW = TextRender()->TextWidth(IconSize, FontIcon::PEN_TO_SQUARE);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		const float LabelW = TextRender()->TextWidth(FontSize, pLabel);
		const float TotalW = IconW + Gap + LabelW;
		CUIRect Content = {Inner.x + (Inner.w - TotalW) / 2.0f, Inner.y, TotalW, Inner.h};
		CUIRect IconRect, LabelRect;
		Content.VSplitLeft(IconW, &IconRect, &LabelRect);
		LabelRect.VSplitLeft(Gap, nullptr, &LabelRect);
		const float TextAlpha = (0.85f + 0.15f * s_HudHover) * Fade;
		TextRender()->TextColor(1.0f, 1.0f, 1.0f, TextAlpha);
		TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
		Ui()->DoLabel(&IconRect, FontIcon::PEN_TO_SQUARE, IconSize, TEXTALIGN_MC);
		TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
		Ui()->DoLabel(&LabelRect, pLabel, FontSize, TEXTALIGN_ML);
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		if(Ui()->DoButtonLogic(&s_HudEditorButton, 0, &HudEditorButton, BUTTONFLAG_LEFT) && CanOpen)
		{
			SetActive(false);
			GameClient()->m_HudEditor.Activate();
		}
	}

	const float LineSize = 24.0f;
	CUIRect Left, Right;
	BeginFreedomColumns(s_LeftColumn, s_RightColumn, MainView, &Left, &Right);
	(void)LeftColumn;
	(void)RightColumn;

	// ---------------- Left column ----------------

	// Aspect ratio
	{
		const float StartY = Left.y;
		const int AspectMode = std::clamp(g_Config.m_FcAspectRatioMode, 0, 4);
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Соотношение сторон", "Aspect Ratio"), 20.0f, TEXTALIGN_ML);

		const char *apAspectPresets[] = {
			FreedomText("Выкл.", "Off"),
			"5:4",
			"4:3",
			"3:2",
			FreedomText("Свое", "Custom")};
		const char *apAspectApplyModes[] = {
			FreedomText("В игре", "In game"),
			FreedomText("Везде", "Everywhere")};
		static CUi::SDropDownState s_AspectPresetState;
		static CScrollRegion s_AspectPresetScrollRegion;
		static CUi::SDropDownState s_AspectApplyState;
		static CScrollRegion s_AspectApplyScrollRegion;
		s_AspectPresetState.m_SelectionPopupContext.m_pScrollRegion = &s_AspectPresetScrollRegion;
		s_AspectApplyState.m_SelectionPopupContext.m_pScrollRegion = &s_AspectApplyScrollRegion;

		Left.HSplitTop(8.0f, nullptr, &Left);
		Left.HSplitTop(24.0f, &Row, &Left);
		Row.VSplitLeft(110.0f, &Label, &Button);
		Ui()->DoLabel(&Label, FreedomText("Формат", "Preset"), 14.0f, TEXTALIGN_ML);
		const int NewAspectMode = Ui()->DoDropDown(&Button, AspectMode, apAspectPresets, std::size(apAspectPresets), s_AspectPresetState);
		if(NewAspectMode >= 0 && NewAspectMode < (int)std::size(apAspectPresets) && NewAspectMode != AspectMode)
		{
			g_Config.m_FcAspectRatioMode = NewAspectMode;
			GameClient()->m_TClient.SetForcedAspect();
		}

		Left.HSplitTop(5.0f, nullptr, &Left);
		Left.HSplitTop(24.0f, &Row, &Left);
		Row.VSplitLeft(110.0f, &Label, &Button);
		Ui()->DoLabel(&Label, FreedomText("Применять", "Apply"), 14.0f, TEXTALIGN_ML);
		const int ApplyMode = g_Config.m_FcAspectRatioApplyMode == 1 ? 1 : 0;
		const int NewApplyMode = Ui()->DoDropDown(&Button, ApplyMode, apAspectApplyModes, std::size(apAspectApplyModes), s_AspectApplyState);
		if(NewApplyMode >= 0 && NewApplyMode < (int)std::size(apAspectApplyModes) && NewApplyMode != ApplyMode)
		{
			g_Config.m_FcAspectRatioApplyMode = NewApplyMode;
			GameClient()->m_TClient.SetForcedAspect();
		}

		if(AspectMode == 4)
		{
			static CLineInputNumber s_AspectNumeratorInput;
			static CLineInputNumber s_AspectDenominatorInput;
			static bool s_AspectInputsInitialized = false;
			static int s_LastAspectNumerator = -1;
			static int s_LastAspectDenominator = -1;
			const int ConfigNumerator = std::max(g_Config.m_FcAspectRatioNum, 1);
			const int ConfigDenominator = std::max(g_Config.m_FcAspectRatioDen, 1);
			if(!s_AspectNumeratorInput.IsActive() && !s_AspectDenominatorInput.IsActive() &&
				(!s_AspectInputsInitialized || s_LastAspectNumerator != ConfigNumerator || s_LastAspectDenominator != ConfigDenominator))
			{
				s_AspectNumeratorInput.SetInteger(ConfigNumerator);
				s_AspectDenominatorInput.SetInteger(ConfigDenominator);
				s_LastAspectNumerator = ConfigNumerator;
				s_LastAspectDenominator = ConfigDenominator;
				s_AspectInputsInitialized = true;
			}

			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(24.0f, &Row, &Left);
			Row.VSplitLeft(110.0f, &Label, &Button);
			Ui()->DoLabel(&Label, FreedomText("Размер", "Custom size"), 14.0f, TEXTALIGN_ML);
			CUIRect Numerator, Separator, Denominator;
			const float FieldWidth = (Button.w - 28.0f) * 0.5f;
			Button.VSplitLeft(FieldWidth, &Numerator, &Button);
			Button.VSplitLeft(8.0f, nullptr, &Button);
			Button.VSplitLeft(12.0f, &Separator, &Button);
			Button.VSplitLeft(8.0f, nullptr, &Button);
			Denominator = Button;
			Ui()->DoEditBox(&s_AspectNumeratorInput, &Numerator, 14.0f);
			Ui()->DoLabel(&Separator, ":", 14.0f, TEXTALIGN_MC);
			Ui()->DoEditBox(&s_AspectDenominatorInput, &Denominator, 14.0f);

			const int InputNumerator = std::clamp(s_AspectNumeratorInput.GetInteger(), 1, 100000);
			const int InputDenominator = std::clamp(s_AspectDenominatorInput.GetInteger(), 1, 100000);
			const bool HasPendingAspectChange = InputNumerator != ConfigNumerator || InputDenominator != ConfigDenominator;
			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(20.0f, &Row, &Left);
			Row.VSplitLeft(110.0f, nullptr, &Button);
			static CButtonContainer s_ApplyAspectButton;
			if(DoButton_Menu(&s_ApplyAspectButton, FreedomText("Применить", "Apply"), HasPendingAspectChange, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f) && HasPendingAspectChange)
			{
				g_Config.m_FcAspectRatioNum = InputNumerator;
				g_Config.m_FcAspectRatioDen = InputDenominator;
				s_LastAspectNumerator = InputNumerator;
				s_LastAspectDenominator = InputDenominator;
				GameClient()->m_TClient.SetForcedAspect();
			}
		}
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Eye comfort: a warm filter like the eye comfort of phones
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Комфорт для глаз", "Eye Comfort"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcEyeComfort, FreedomText("Включить", "Enable"), &g_Config.m_FcEyeComfort, &Row, LineSize);
		if(g_Config.m_FcEyeComfort)
		{
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_FcEyeComfortStrength, &g_Config.m_FcEyeComfortStrength, &Row, FreedomText("Сила", "Strength"), 0, 100, &CUi::ms_LinearScrollbarScale, 0, "%");
		}
		Left.HSplitTop(18.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Тёплый фильтр: меньше синего света, глаза меньше устают", "A warm filter: less blue light, the eyes get less tired"), 11.0f, TEXTALIGN_ML);
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Tile rounding: freeze and teleporters
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Закругление тайлов", "Tile Rounding"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(24.0f, &Row, &Left);
		Ui()->DoScrollbarOption(&g_Config.m_FcFreezeRounding, &g_Config.m_FcFreezeRounding, &Row, FreedomText("Фриз", "Freeze"), 0, 150, &CUi::ms_LinearScrollbarScale, 0, "%");
		Left.HSplitTop(24.0f, &Row, &Left);
		Ui()->DoScrollbarOption(&g_Config.m_FcTeleRounding, &g_Config.m_FcTeleRounding, &Row, FreedomText("Телепорты", "Teleporters"), 0, 150, &CUi::ms_LinearScrollbarScale, 0, "%");
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Master servers
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Мастер серверов", "Master Servers"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(24.0f, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcUseShortKogServerName, FreedomText("Короткие названия EGO и KoG", "Short EGO and KoG names"), &g_Config.m_BcUseShortKogServerName, &Row, 24.0f);
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Cursor trail (BestClient, by sneznyyy)
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		CUIRect Title, ResetButton, Badge;
		static CButtonContainer s_CursorTrailResetButton;
		bool ResetPressed;
		if(CUi::MenuRedesign())
		{
			// menu redesign: a small glass pill "↺ Reset" instead of a stretched square icon
			const char *pResetLabel = FreedomText("Сбросить", "Reset");
			constexpr float ResetFont = 10.5f;
			constexpr float IconSize = 9.5f;
			constexpr float Gap = 4.0f;
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
			const float IconW = TextRender()->TextWidth(IconSize, FontIcon::ARROW_ROTATE_LEFT);
			TextRender()->SetRenderFlags(0);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			const float TextW = TextRender()->TextWidth(ResetFont, pResetLabel);
			Label.VSplitRight(IconW + Gap + TextW + 20.0f, &Title, &ResetButton);
			ResetButton.HMargin((ResetButton.h - 20.0f) / 2.0f, &ResetButton);

			const bool Hot = Ui()->HotItem() == &s_CursorTrailResetButton;
			const bool Pressed = Ui()->CheckActiveItem(&s_CursorTrailResetButton);
			const float Anim = Ui()->HoverAnimation(&s_CursorTrailResetButton, Hot || Pressed);
			ResetButton.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.07f + 0.11f * Anim - (Pressed ? 0.04f : 0.0f)), IGraphics::CORNER_ALL, ResetButton.h / 2.0f);

			CUIRect Content = {ResetButton.x + (ResetButton.w - (IconW + Gap + TextW)) / 2.0f, ResetButton.y, IconW + Gap + TextW, ResetButton.h};
			CUIRect IconRect, TextRect;
			Content.VSplitLeft(IconW, &IconRect, &TextRect);
			TextRect.VSplitLeft(Gap, nullptr, &TextRect);
			TextRender()->TextColor(1.0f, 1.0f, 1.0f, 0.68f + 0.32f * Anim);
			TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
			TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_PIXEL_ALIGNMENT | ETextRenderFlags::TEXT_RENDER_FLAG_NO_OVERSIZE);
			Ui()->DoLabel(&IconRect, FontIcon::ARROW_ROTATE_LEFT, IconSize, TEXTALIGN_MC);
			TextRender()->SetRenderFlags(0);
			TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);
			Ui()->DoLabel(&TextRect, pResetLabel, ResetFont, TEXTALIGN_ML);
			TextRender()->TextColor(TextRender()->DefaultTextColor());

			ResetPressed = Ui()->DoButtonLogic(&s_CursorTrailResetButton, 0, &ResetButton, BUTTONFLAG_LEFT);
			GameClient()->m_Tooltips.DoToolTip(&s_CursorTrailResetButton, &ResetButton, FreedomText("Вернуть настройки следа курсора по умолчанию", "Reset the cursor trail settings to default"));
		}
		else
		{
			Label.VSplitRight(LineSize, &Title, &ResetButton);
			ResetPressed = Ui()->DoButton_FontIcon(&s_CursorTrailResetButton, FontIcon::ARROW_ROTATE_LEFT, 0, &ResetButton, BUTTONFLAG_LEFT);
		}
		if(ResetPressed)
		{
			g_Config.m_BcCursorTrailMode = DefaultConfig::BcCursorTrailMode;
			g_Config.m_BcCursorTrailTrailImage[0] = '\0';
			g_Config.m_BcCursorTrailTrailSize = DefaultConfig::BcCursorTrailTrailSize;
			g_Config.m_BcCursorTrailNumberOfFrames = DefaultConfig::BcCursorTrailNumberOfFrames;
			g_Config.m_BcCursorTrailOpacity = DefaultConfig::BcCursorTrailOpacity;
			g_Config.m_BcCursorTrailSamplingFps = DefaultConfig::BcCursorTrailSamplingFps;
			g_Config.m_BcCursorTrailDisableMovement = DefaultConfig::BcCursorTrailDisableMovement;
			GameClient()->m_CursorTrail.Reload();
		}
		const char *pTitle = FreedomText("След курсора", "Cursor Trail");
		const float TitleWidth = TextRender()->TextWidth(20.0f, pTitle);
		Title.VSplitLeft(TitleWidth + 8.0f, &Label, &Title);
		Ui()->DoLabel(&Label, pTitle, 20.0f, TEXTALIGN_ML);
		// "By" author badge with the author in a tooltip, like in BestClient
		const char *pBy = "By";
		Title.VSplitLeft(TextRender()->TextWidth(12.0f, pBy) + 10.0f, &Badge, nullptr);
		Badge.HMargin(5.0f, &Badge);
		Graphics()->DrawRect4(Badge.x, Badge.y, Badge.w, Badge.h,
			ColorRGBA(0.58f, 0.42f, 0.95f, 1.0f), ColorRGBA(0.38f, 0.20f, 0.78f, 1.0f),
			ColorRGBA(0.58f, 0.42f, 0.95f, 1.0f), ColorRGBA(0.38f, 0.20f, 0.78f, 1.0f),
			IGraphics::CORNER_ALL, 5.0f);
		Ui()->DoLabel(&Badge, pBy, 12.0f, TEXTALIGN_MC);
		static CButtonContainer s_CursorTrailAuthorBadge;
		Ui()->DoButtonLogic(&s_CursorTrailAuthorBadge, 0, &Badge, BUTTONFLAG_NONE);
		GameClient()->m_Tooltips.DoToolTip(&s_CursorTrailAuthorBadge, &Badge, "sneznyyy");
		GameClient()->m_Tooltips.SetFadeTime(&s_CursorTrailAuthorBadge, 0.0f);

		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcCursorTrail, FreedomText("Включить", "Enable"), &g_Config.m_BcCursorTrail, &Row, LineSize);
		if(g_Config.m_BcCursorTrail)
		{
			static CUi::SDropDownState s_CursorTrailModeState;
			static CScrollRegion s_CursorTrailModeScrollRegion;
			s_CursorTrailModeState.m_SelectionPopupContext.m_pScrollRegion = &s_CursorTrailModeScrollRegion;
			const char *apModes[] = {FreedomText("Курсор", "Cursor"), FreedomText("Своя картинка", "Custom")};
			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(LineSize, &Row, &Left);
			Row.VSplitLeft(110.0f, &Label, &Button);
			Ui()->DoLabel(&Label, FreedomText("Режим", "Mode"), 14.0f, TEXTALIGN_ML);
			g_Config.m_BcCursorTrailMode = std::clamp(Ui()->DoDropDown(&Button, g_Config.m_BcCursorTrailMode, apModes, std::size(apModes), s_CursorTrailModeState), 0, 1);

			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcCursorTrailTrailSize, &g_Config.m_BcCursorTrailTrailSize, &Row, FreedomText("Размер", "Trail size"), 10, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcCursorTrailNumberOfFrames, &g_Config.m_BcCursorTrailNumberOfFrames, &Row, FreedomText("Кадров", "Number of frames"), 1, 10);
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcCursorTrailOpacity, &g_Config.m_BcCursorTrailOpacity, &Row, FreedomText("Прозрачность", "Opacity"), 0, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcCursorTrailSamplingFps, &g_Config.m_BcCursorTrailSamplingFps, &Row, FreedomText("Частота (FPS)", "Sampling FPS"), 24, 120);
			Left.HSplitTop(LineSize, &Row, &Left);
			DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcCursorTrailDisableMovement, FreedomText("Не двигать след вместе с ти", "Keep trail stable when moving"), &g_Config.m_BcCursorTrailDisableMovement, &Row, LineSize);

			if(g_Config.m_BcCursorTrailMode == 1)
			{
				// Custom images are taken from <config dir>/BestClient/CTrails, as in BestClient
				Storage()->CreateFolder("BestClient", IStorage::TYPE_SAVE);
				Storage()->CreateFolder("BestClient/CTrails", IStorage::TYPE_SAVE);
				static std::vector<std::string> s_vTrailFiles;
				static std::vector<const char *> s_vTrailFilePtrs;
				s_vTrailFiles.clear();
				s_vTrailFilePtrs.clear();
				Storage()->ListDirectory(IStorage::TYPE_SAVE, "BestClient/CTrails", [](const char *pName, int IsDir, int StorageType, void *pUser) {
					(void)StorageType;
					if(!IsDir && str_endswith_nocase(pName, ".png"))
						static_cast<std::vector<std::string> *>(pUser)->emplace_back(pName);
					return 0;
				}, &s_vTrailFiles);
				std::sort(s_vTrailFiles.begin(), s_vTrailFiles.end(), [](const std::string &A, const std::string &B) { return str_comp_nocase(A.c_str(), B.c_str()) < 0; });
				int Selected = -1;
				for(size_t i = 0; i < s_vTrailFiles.size(); ++i)
				{
					s_vTrailFilePtrs.push_back(s_vTrailFiles[i].c_str());
					char aPath[IO_MAX_PATH_LENGTH];
					str_format(aPath, sizeof(aPath), "BestClient/CTrails/%s", s_vTrailFiles[i].c_str());
					if(str_comp(aPath, g_Config.m_BcCursorTrailTrailImage) == 0)
						Selected = (int)i;
				}

				Left.HSplitTop(5.0f, nullptr, &Left);
				Left.HSplitTop(LineSize, &Row, &Left);
				CUIRect FolderButton;
				Row.VSplitRight(LineSize, &Row, &FolderButton);
				Row.VSplitRight(5.0f, &Row, nullptr);
				Row.VSplitLeft(110.0f, &Label, &Button);
				Ui()->DoLabel(&Label, FreedomText("Картинка", "Image"), 14.0f, TEXTALIGN_ML);
				if(s_vTrailFilePtrs.empty())
				{
					Ui()->DoLabel(&Button, FreedomText("Положите .png в папку", "Put .png files in the folder"), 12.0f, TEXTALIGN_ML);
				}
				else
				{
					static CUi::SDropDownState s_TrailFileState;
					static CScrollRegion s_TrailFileScrollRegion;
					s_TrailFileState.m_SelectionPopupContext.m_pScrollRegion = &s_TrailFileScrollRegion;
					const int NewSelected = Ui()->DoDropDown(&Button, std::max(Selected, 0), s_vTrailFilePtrs.data(), s_vTrailFilePtrs.size(), s_TrailFileState);
					if(NewSelected >= 0 && NewSelected < (int)s_vTrailFiles.size() && (NewSelected != Selected || Selected < 0))
					{
						str_format(g_Config.m_BcCursorTrailTrailImage, sizeof(g_Config.m_BcCursorTrailTrailImage), "BestClient/CTrails/%s", s_vTrailFiles[NewSelected].c_str());
						GameClient()->m_CursorTrail.Reload();
					}
				}
				static CButtonContainer s_TrailFolderButton;
				if(Ui()->DoButton_FontIcon(&s_TrailFolderButton, FontIcon::FOLDER, 0, &FolderButton, BUTTONFLAG_LEFT))
				{
					char aBuf[IO_MAX_PATH_LENGTH];
					Storage()->GetCompletePath(IStorage::TYPE_SAVE, "BestClient/CTrails", aBuf, sizeof(aBuf));
					Client()->ViewFile(aBuf);
				}
			}
		}
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Keystrokes: keyboard and mouse (BestClient), position/size in the HUD editor
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, "Keystrokes", 20.0f, TEXTALIGN_ML);

		// Segmented button row, returns the clicked index or -1
		const auto DoSegmented = [&](CButtonContainer *pButtons, const char **ppLabels, int Num, int Selected) {
			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(LineSize, &Row, &Left);
			const float Spacing = 2.0f;
			const float ButtonWidth = (Row.w - Spacing * (Num - 1)) / Num;
			int Clicked = -1;
			for(int i = 0; i < Num; ++i)
			{
				CUIRect Segment;
				Row.VSplitLeft(ButtonWidth, &Segment, &Row);
				Row.VSplitLeft(Spacing, nullptr, &Row);
				Segment.HMargin(2.0f, &Segment);
				const int Corners = Num == 1 ? IGraphics::CORNER_ALL : i == 0 ? IGraphics::CORNER_L : i == Num - 1 ? IGraphics::CORNER_R : IGraphics::CORNER_NONE;
				if(DoButton_Menu(&pButtons[i], ppLabels[i], Selected == i, &Segment, BUTTONFLAG_LEFT, nullptr, Corners))
					Clicked = i;
			}
			return Clicked;
		};

		static CButtonContainer s_aStyleButtons[2];
		const char *apStyles[] = {FreedomText("Классика", "Classic"), "Minecraft"};
		const int NewStyle = DoSegmented(s_aStyleButtons, apStyles, 2, g_Config.m_BcKeystrokesStyle);
		if(NewStyle >= 0)
			g_Config.m_BcKeystrokesStyle = NewStyle;
		const bool Minecraft = g_Config.m_BcKeystrokesStyle == 1;

		Left.HSplitTop(5.0f, nullptr, &Left);
		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcKeystrokesKeyboard, FreedomText("Показывать клавиатуру", "Show keyboard"), &g_Config.m_BcKeystrokesKeyboard, &Row, LineSize);
		if(g_Config.m_BcKeystrokesKeyboard && !HudLayout::IsEnabled(HudLayout::MODULE_KEYSTROKES_KEYBOARD))
			HudLayout::SetEnabled(HudLayout::MODULE_KEYSTROKES_KEYBOARD, true);

		if(g_Config.m_BcKeystrokesKeyboard && !Minecraft)
		{
			// Keyboard presets: 1 = full, 0 = minimal, 2 = micro
			static CButtonContainer s_aKeyboardPresetButtons[3];
			const char *apPresets[] = {FreedomText("Полная", "Full"), FreedomText("Минимальная", "Minimal"), FreedomText("Микро", "Micro")};
			constexpr int aPresetValues[] = {1, 0, 2};
			int Selected = 0;
			for(int i = 0; i < 3; ++i)
				if(aPresetValues[i] == g_Config.m_BcKeystrokesKeyboardPreset)
					Selected = i;
			const int Clicked = DoSegmented(s_aKeyboardPresetButtons, apPresets, 3, Selected);
			if(Clicked >= 0)
			{
				g_Config.m_BcKeystrokesKeyboardPreset = aPresetValues[Clicked];
				// the mouse follows the keyboard width
				HudLayout::ResetPosition(HudLayout::MODULE_KEYSTROKES_MOUSE);
			}
		}

		if(g_Config.m_BcKeystrokesKeyboard && Minecraft)
		{
			static CButtonContainer s_aMcLayoutButtons[2];
			const char *apMcLayouts[] = {FreedomText("Полная", "Full"), FreedomText("Только A/D", "Only A/D")};
			const int NewLayout = DoSegmented(s_aMcLayoutButtons, apMcLayouts, 2, g_Config.m_BcKeystrokesMcLayout);
			if(NewLayout >= 0)
				g_Config.m_BcKeystrokesMcLayout = NewLayout;
			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcKeystrokesMcPressedOpacity, &g_Config.m_BcKeystrokesMcPressedOpacity, &Row, FreedomText("Прозрачность нажатия", "Pressed opacity"), 0, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
			if(g_Config.m_BcKeystrokesMcLayout == 1)
			{
				Left.HSplitTop(LineSize, &Row, &Left);
				DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcKeystrokesMcShowLmb, FreedomText("Показывать ЛКМ", "Show LMB"), &g_Config.m_BcKeystrokesMcShowLmb, &Row, LineSize);
				Left.HSplitTop(LineSize, &Row, &Left);
				DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcKeystrokesMcShowRmb, FreedomText("Показывать ПКМ", "Show RMB"), &g_Config.m_BcKeystrokesMcShowRmb, &Row, LineSize);
				Left.HSplitTop(LineSize, &Row, &Left);
				DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcKeystrokesMcShowSpace, FreedomText("Показывать пробел", "Show Space"), &g_Config.m_BcKeystrokesMcShowSpace, &Row, LineSize);
			}
		}

		if(!Minecraft)
		{
			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(LineSize, &Row, &Left);
			DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcKeystrokesMouse, FreedomText("Показывать мышку", "Show mouse"), &g_Config.m_BcKeystrokesMouse, &Row, LineSize);
			if(g_Config.m_BcKeystrokesMouse && !HudLayout::IsEnabled(HudLayout::MODULE_KEYSTROKES_MOUSE))
				HudLayout::SetEnabled(HudLayout::MODULE_KEYSTROKES_MOUSE, true);
			if(g_Config.m_BcKeystrokesMouse)
			{
				// Mouse presets: 1 = arrow, 2 = dots, 3 = nothing
				static CButtonContainer s_aMousePresetButtons[3];
				const char *apMousePresets[] = {FreedomText("Стрелка", "Arrow"), FreedomText("Точки", "Dots"), FreedomText("Без указателя", "None")};
				const int Clicked = DoSegmented(s_aMousePresetButtons, apMousePresets, 3, std::clamp(g_Config.m_BcKeystrokesMousePreset, 1, 3) - 1);
				if(Clicked >= 0)
					g_Config.m_BcKeystrokesMousePreset = Clicked + 1;
			}
		}
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Minimap (BestClient Light): HUD minimap, map peek and full map; position/size in the HUD editor
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Миникарта", "Minimap"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMinimap, FreedomText("Включить миникарту", "Enable minimap"), &g_Config.m_BcMinimap, &Row, LineSize);
		if(g_Config.m_BcMinimap)
		{
			// two checkboxes in one row
			const auto DoCheckPair = [&](int *pA, const char *pLabelA, int *pB, const char *pLabelB) {
				CUIRect ColA, ColB;
				Left.HSplitTop(LineSize, &Row, &Left);
				Row.VSplitMid(&ColA, &ColB, 10.0f);
				DoButton_CheckBoxAutoVMarginAndSet(pA, pLabelA, pA, &ColA, LineSize);
				if(pB)
					DoButton_CheckBoxAutoVMarginAndSet(pB, pLabelB, pB, &ColB, LineSize);
			};

			DoCheckPair(&g_Config.m_BcMinimapHud, FreedomText("Показывать в HUD", "Show in HUD"),
				&g_Config.m_BcMinimapSyncZoom, FreedomText("Зум как в игре", "Sync zoom with game"));
			if(g_Config.m_BcMinimapHud && !HudLayout::IsEnabled(HudLayout::MODULE_MINIMAP))
				HudLayout::SetEnabled(HudLayout::MODULE_MINIMAP, true);

			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcMinimapZoom, &g_Config.m_BcMinimapZoom, &Row, FreedomText("Зум", "Zoom"), 300, 2400, &CUi::ms_LinearScrollbarScale, 0u, "%");
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcMinimapAlpha, &g_Config.m_BcMinimapAlpha, &Row, FreedomText("Непрозрачность", "Opacity"), 10, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcMinimapTeeSize, &g_Config.m_BcMinimapTeeSize, &Row, FreedomText("Размер ти", "Tee size"), 1, 6);
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcLargeMinimapAlpha, &g_Config.m_BcLargeMinimapAlpha, &Row, FreedomText("Непрозрачность полной карты", "Full map opacity"), 0, 100, &CUi::ms_LinearScrollbarScale, 0u, "%");

			Left.HSplitTop(5.0f, nullptr, &Left);
			DoCheckPair(&g_Config.m_BcMinimapPlayers, FreedomText("Игроки", "Players"),
				&g_Config.m_BcMinimapShowOthers, FreedomText("Другие команды", "Other teams"));
			if(g_Config.m_BcMinimapPlayers)
			{
				DoCheckPair(&g_Config.m_BcMinimapShowAlive, FreedomText("Живые тиммейты", "Alive teammates"),
					&g_Config.m_BcMinimapShowFrozen, FreedomText("Замороженные", "Frozen teammates"));
				DoCheckPair(&g_Config.m_BcMinimapShowCritical, FreedomText("Когда ты последний", "When you are last alive"),
					&g_Config.m_BcLargeMinimapProgress, FreedomText("Прогресс карты", "Map progress"));
			}
			else
				DoCheckPair(&g_Config.m_BcLargeMinimapProgress, FreedomText("Прогресс карты", "Map progress"), nullptr, nullptr);
			DoCheckPair(&g_Config.m_BcMinimapPlatforms, FreedomText("Платформы маршрута", "Route platforms"),
				&g_Config.m_BcMinimapMarksInGame, FreedomText("Метки в игре", "Marks in game"));

			// activity markers
			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(18.0f, &Label, &Left);
			Ui()->DoLabel(&Label, FreedomText("Метки", "Markers"), 14.0f, TEXTALIGN_ML);
			DoCheckPair(&g_Config.m_BcMinimapShowJumps, FreedomText("Прыжки", "Jumps"),
				&g_Config.m_BcMinimapShowHits, FreedomText("Удары", "Hits"));
			DoCheckPair(&g_Config.m_BcMinimapShowSaves, FreedomText("Спасения", "Saves"),
				&g_Config.m_BcMinimapShowFreezes, FreedomText("Фризы", "Freezes"));

			// binds: hold to peek, press to toggle the full map
			Left.HSplitTop(5.0f, nullptr, &Left);
			static CButtonContainer s_MinimapPeekReader, s_MinimapPeekClear, s_MinimapFullReader, s_MinimapFullClear;
			DoLine_KeyReader(Left, s_MinimapPeekReader, s_MinimapPeekClear, FreedomText("Обзор карты (удерж.)", "Map peek (hold)"), "+bc_large_minimap");
			DoLine_KeyReader(Left, s_MinimapFullReader, s_MinimapFullClear, FreedomText("Полная карта", "Full map"), "+bc_large_minimap_full");

			Left.HSplitTop(5.0f, nullptr, &Left);
			Left.HSplitTop(LineSize, &Row, &Left);
			static CButtonContainer s_OpenFullMapButton;
			const bool CanOpenFullMap = Client()->State() == IClient::STATE_ONLINE || Client()->State() == IClient::STATE_DEMOPLAYBACK;
			if(DoButton_Menu(&s_OpenFullMapButton, FreedomText("Открыть полную карту", "Open full map"), CanOpenFullMap ? 0 : -1, &Row) && CanOpenFullMap)
			{
				SetActive(false);
				GameClient()->m_Minimap.OpenFullMap();
			}
		}
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Music player (BestClient)
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Музыкальный плеер", "Music Player"), 20.0f, TEXTALIGN_ML);
		RenderFreedomMusicPlayerSettings(Left, LineSize);
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// ---------------- Right column ----------------

	// Menu look
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Вид меню", "Menu look"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcMenuRedesign, FreedomText("Редизайн меню", "Menu redesign"), &g_Config.m_FcMenuRedesign, &Row, LineSize);
		if(g_Config.m_FcMenuRedesign)
		{
			// the styles as little pictures
			static CButtonContainer s_aStyleButtons[MenuTheme::NUM_STYLES];
			const char *apStyles[MenuTheme::NUM_STYLES] = {FreedomText("Стекло", "Glass"), FreedomText("Плоский", "Flat"), FreedomText("Контур", "Frames"), FreedomText("Линия", "Lines")};
			Right.HSplitTop(4.0f, nullptr, &Right);
			Right.HSplitTop(62.0f, &Row, &Right);
			const float StyleW = (Row.w - (MenuTheme::NUM_STYLES - 1) * 6.0f) / MenuTheme::NUM_STYLES;
			for(int i = 0; i < MenuTheme::NUM_STYLES; ++i)
			{
				CUIRect StyleButton, Preview, Name;
				Row.VSplitLeft(StyleW, &StyleButton, &Row);
				Row.VSplitLeft(6.0f, nullptr, &Row);
				StyleButton.HSplitBottom(15.0f, &Preview, &Name);
				const bool Selected = g_Config.m_FcMenuStyle == i;
				const float Hover = Ui()->HoverAnimation(&s_aStyleButtons[i], Ui()->HotItem() == &s_aStyleButtons[i]);
				MenuTheme::DrawPreview(Preview, i);
				Preview.DrawFrame(MenuTheme::Map(ColorRGBA(1.0f, 1.0f, 1.0f, Selected ? 0.95f : 0.18f + 0.3f * Hover)), 5.0f);
				TextRender()->TextColor(1.0f, 1.0f, 1.0f, Selected ? 1.0f : 0.6f + 0.3f * Hover);
				Ui()->DoLabel(&Name, apStyles[i], 11.0f, TEXTALIGN_MC);
				TextRender()->TextColor(TextRender()->DefaultTextColor());
				if(Ui()->DoButtonLogic(&s_aStyleButtons[i], Selected, &StyleButton, BUTTONFLAG_LEFT))
					g_Config.m_FcMenuStyle = i;
			}
			Right.HSplitTop(6.0f, nullptr, &Right);
			static CButtonContainer s_aColorResets[4];
			const auto MenuColor = [&](int Index, const char *pLabel, unsigned *pColor, unsigned Default) {
				DoLine_ColorPicker(&s_aColorResets[Index], 25.0f, 13.0f, 2.0f, &Right, pLabel, pColor, color_cast<ColorRGBA>(ColorHSLA(Default)), false);
			};
			MenuColor(0, FreedomText("Фон", "Background"), &g_Config.m_FcMenuColorBackground, DefaultConfig::FcMenuColorBackground);
			MenuColor(1, FreedomText("Панели", "Panels"), &g_Config.m_FcMenuColorPanel, DefaultConfig::FcMenuColorPanel);
			MenuColor(2, FreedomText("Кнопки", "Buttons"), &g_Config.m_FcMenuColorAccent, DefaultConfig::FcMenuColorAccent);
			MenuColor(3, FreedomText("Текст", "Text"), &g_Config.m_FcMenuColorText, DefaultConfig::FcMenuColorText);
			if(!MenuTheme::HasUsualColors())
			{
				static CButtonContainer s_UsualColors;
				Right.HSplitTop(4.0f, nullptr, &Right);
				Right.HSplitTop(22.0f, &Row, &Right);
				if(DoButton_Menu(&s_UsualColors, FreedomText("Вернуть чёрно-белые", "Back to black and white"), 0, &Row, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
					MenuTheme::SetUsualColors();
			}
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}

	// Interface: UI scale (BestClient)
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Интерфейс", "Interface"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		Ui()->DoScrollbarOption(&g_Config.m_UiScale, &g_Config.m_UiScale, &Row, FreedomText("Масштаб UI", "UI scale"), 50, 110, &CUi::ms_LinearScrollbarScale, CUi::SCROLLBAR_OPTION_DELAYUPDATE, "%");
		RenderFreedomUiStyleSettings(Right, LineSize);
		EndFreedomSection(s_RightColumn, Right, StartY);
	}

	// Scoreboard (BestClient)
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Таб", "Scoreboard"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcShowPointsInTab, FreedomText("Показывать поинты в табе (DDNet, EGO, Legit)", "Show points in tab (DDNet, EGO, Legit)"), &g_Config.m_BcShowPointsInTab, &Row, LineSize);
		RenderFreedomScoreboardSettings(Right, LineSize);
		EndFreedomSection(s_RightColumn, Right, StartY);
	}

	// Chat bubbles (BestClient): chat messages shown above the players
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Чат над игроками", "Chat Bubbles"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcChatBubbles, FreedomText("Показывать сообщения над игроками", "Show chat messages above players"), &g_Config.m_BcChatBubbles, &Row, LineSize);
		if(g_Config.m_BcChatBubbles)
		{
			const auto DoCheckPair = [&](int *pA, const char *pLabelA, int *pB, const char *pLabelB) {
				CUIRect ColA, ColB;
				Right.HSplitTop(LineSize, &Row, &Right);
				Row.VSplitMid(&ColA, &ColB, 10.0f);
				DoButton_CheckBoxAutoVMarginAndSet(pA, pLabelA, pA, &ColA, LineSize);
				DoButton_CheckBoxAutoVMarginAndSet(pB, pLabelB, pB, &ColB, LineSize);
			};
			// time sliders are stored in centiseconds, shown in seconds
			const auto DoSecondsSlider = [&](int *pValue, const char *pLabel, int Min, int Max) {
				Right.HSplitTop(LineSize, &Row, &Right);
				char aBuf[128];
				str_format(aBuf, sizeof(aBuf), "%s: %.2f %s", pLabel, *pValue / 100.0f, FreedomText("сек", "s"));
				Row.VSplitMid(&Label, &Button, 10.0f);
				Ui()->DoLabel(&Label, aBuf, Label.h * CUi::ms_FontmodHeight * 0.8f, TEXTALIGN_ML);
				const float RelativeValue = (*pValue - Min) / (float)(Max - Min);
				const float NewRelativeValue = Ui()->DoScrollbarH(pValue, &Button, std::clamp(RelativeValue, 0.0f, 1.0f));
				*pValue = std::clamp(Min + (int)(NewRelativeValue * (Max - Min) + 0.5f), Min, Max);
			};

			DoCheckPair(&g_Config.m_BcChatBubblesSelf, FreedomText("Над собой", "Above yourself"),
				&g_Config.m_BcChatBubblesDemo, FreedomText("В демках", "In demos"));
			DoCheckPair(&g_Config.m_BcChatBubbleAnimation, FreedomText("Анимация", "Stack animation"),
				&g_Config.m_BcChatBubbleCustomColors, FreedomText("Свои цвета", "Custom colors"));

			Right.HSplitTop(5.0f, nullptr, &Right);
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_BcChatBubbleSize, &g_Config.m_BcChatBubbleSize, &Row, FreedomText("Размер", "Size"), 20, 30);
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_BcChatBubbleRounding, &g_Config.m_BcChatBubbleRounding, &Row, FreedomText("Закругление (0 = авто)", "Rounding (0 = auto)"), 0, 30);
			DoSecondsSlider(&g_Config.m_BcChatBubbleShowTime, FreedomText("Время показа", "Show for"), 100, 1000);
			DoSecondsSlider(&g_Config.m_BcChatBubbleFadeIn, FreedomText("Появление", "Fade in"), 15, 100);
			DoSecondsSlider(&g_Config.m_BcChatBubbleFadeOut, FreedomText("Исчезание", "Fade out"), 15, 100);

			if(g_Config.m_BcChatBubbleCustomColors)
			{
				static CButtonContainer s_ChatBubbleBgColor, s_ChatBubbleTextColor, s_ChatBubbleOutlineColor;
				Right.HSplitTop(5.0f, nullptr, &Right);
				DoLine_ColorPicker(&s_ChatBubbleBgColor, 25.0f, 13.0f, 0.0f, &Right, FreedomText("Фон", "Background"), &g_Config.m_BcChatBubbleBgColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::BcChatBubbleBgColor, true)), false, nullptr, true);
				DoLine_ColorPicker(&s_ChatBubbleTextColor, 25.0f, 13.0f, 0.0f, &Right, FreedomText("Текст", "Text"), &g_Config.m_BcChatBubbleTextColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::BcChatBubbleTextColor, true)), false, nullptr, true);
				DoLine_ColorPicker(&s_ChatBubbleOutlineColor, 25.0f, 13.0f, 0.0f, &Right, FreedomText("Обводка", "Outline"), &g_Config.m_BcChatBubbleOutlineColor, color_cast<ColorRGBA>(ColorHSLA(DefaultConfig::BcChatBubbleOutlineColor, true)), false, nullptr, true);
			}
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}

	// Weapon drawing animation
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Анимация оружия", "Weapon Animation"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcWeaponDrawAnim, FreedomText("Доставание оружия при смене", "Draw the weapon when switching"), &g_Config.m_FcWeaponDrawAnim, &Row, LineSize);
		if(g_Config.m_FcWeaponDrawAnim)
		{
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcWeaponDrawAnimTime, &g_Config.m_FcWeaponDrawAnimTime, &Row, FreedomText("Длительность", "Duration"), 50, 600, &CUi::ms_LinearScrollbarScale, 0, FreedomText(" мс", "ms"));
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcWeaponDrawAnimAngle, &g_Config.m_FcWeaponDrawAnimAngle, &Row, FreedomText("Начальный угол", "Start angle"), -180, 180, &CUi::ms_LinearScrollbarScale, 0, "°");
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcWeaponDrawAnimSize, &g_Config.m_FcWeaponDrawAnimSize, &Row, FreedomText("Начальный размер", "Start size"), 0, 100, &CUi::ms_LinearScrollbarScale, 0, "%");
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}
	// Anti-ignore: a red "!" above your tee when someone mentions you in the chat
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Анти-игнор", "Anti-Ignore"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcAntiIgnore, FreedomText("Красный «!» над тобой, когда тебя отмечают в чате", "A red \"!\" above you when you are mentioned in the chat"), &g_Config.m_FcAntiIgnore, &Row, LineSize);
		if(g_Config.m_FcAntiIgnore)
		{
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcAntiIgnoreTime, &g_Config.m_FcAntiIgnoreTime, &Row, FreedomText("Время", "Time"), 1, 15, &CUi::ms_LinearScrollbarScale, 0, FreedomText(" сек", "s"));
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}

	// Motion blur: of the game and of the background alone, the strength can be typed in
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Моушн блюр", "Motion Blur"), 20.0f, TEXTALIGN_ML);
		static CLineInputNumber s_BlurInput, s_SmoothInput;
		const auto StrengthRow = [&](int *pOption, CLineInputNumber &NumberInput) {
			CUIRect Edit;
			Right.HSplitTop(LineSize, &Row, &Right);
			Row.VSplitRight(46.0f, &Row, &Edit);
			Row.VSplitRight(6.0f, &Row, nullptr);
			Edit.HMargin(2.0f, &Edit);
			Ui()->DoScrollbarOption(pOption, pOption, &Row, FreedomText("Сила", "Strength"), 0, 100, &CUi::ms_LinearScrollbarScale, 0, "%");
			if(!NumberInput.IsActive() && (NumberInput.IsEmpty() || NumberInput.GetInteger() != *pOption))
				NumberInput.SetInteger(*pOption);
			if(Ui()->DoEditBox(&NumberInput, &Edit, 13.0f))
				*pOption = std::clamp(NumberInput.GetInteger(), 0, 100);
			Right.HSplitTop(4.0f, nullptr, &Right);
		};
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcMotionBlur, FreedomText("Моушн блюр в игре", "Motion blur of the game"), &g_Config.m_FcMotionBlur, &Row, LineSize);
		if(g_Config.m_FcMotionBlur)
			StrengthRow(&g_Config.m_FcMotionBlurStrength, s_BlurInput);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcBgSmooth, FreedomText("Плавность фона", "Smooth background"), &g_Config.m_FcBgSmooth, &Row, LineSize);
		if(g_Config.m_FcBgSmooth)
			StrengthRow(&g_Config.m_FcBgSmoothStrength, s_SmoothInput);
		EndFreedomSection(s_RightColumn, Right, StartY);
	}

	// Falling stuff: snow, leaves, bottles that land on the blocks
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Осадки", "Falling Stuff"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcFx, FreedomText("Включить осадки", "Enable falling stuff"), &g_Config.m_FcFx, &Row, LineSize);
		if(g_Config.m_FcFx)
		{
			Right.HSplitTop(4.0f, nullptr, &Right);
			Right.HSplitTop(22.0f, &Row, &Right);
			// shown in this order: snow, leaves, bottles, rain, all (fc_fx_type 0, 1, 2, 4, 3)
			static CButtonContainer s_aFxTypeButtons[5];
			static const int s_aTypeOrder[5] = {0, 1, 2, 4, 3};
			const char *apTypes[5] = {FreedomText("Снег", "Snow"), FreedomText("Листья", "Leaves"), "Absolut", FreedomText("Всё", "All"), FreedomText("Дождь", "Rain")};
			const float TypeW = (Row.w - 4 * 4.0f) / 5.0f;
			for(int Button = 0; Button < 5; ++Button)
			{
				const int i = s_aTypeOrder[Button];
				CUIRect TypeButton;
				Row.VSplitLeft(TypeW, &TypeButton, &Row);
				Row.VSplitLeft(4.0f, nullptr, &Row);
				if(DoButton_Menu(&s_aFxTypeButtons[i], apTypes[i], g_Config.m_FcFxType == i, &TypeButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
					g_Config.m_FcFxType = i;
			}
			// on whom it lands: everybody, the others but not you, nobody
			Right.HSplitTop(4.0f, nullptr, &Right);
			Right.HSplitTop(LineSize, &Row, &Right);
			{
				CUIRect OnTeesLabel;
				Row.VSplitLeft(Row.w * 0.4f, &OnTeesLabel, &Row);
				Ui()->DoLabel(&OnTeesLabel, FreedomText("Падает на игроков", "Lands on players"), 13.0f, TEXTALIGN_ML);
				static CButtonContainer s_aOnTeesButtons[3];
				static const int s_aOnTeesOrder[3] = {1, 2, 0};
				const char *apOnTees[3] = {FreedomText("Нет", "No"), FreedomText("На всех", "Everybody"), FreedomText("Кроме меня", "Not on me")};
				const float OnTeesW = (Row.w - 2 * 4.0f) / 3.0f;
				for(int Button = 0; Button < 3; ++Button)
				{
					const int i = s_aOnTeesOrder[Button];
					CUIRect OnTeesButton;
					Row.VSplitLeft(OnTeesW, &OnTeesButton, &Row);
					Row.VSplitLeft(4.0f, nullptr, &Row);
					if(DoButton_Menu(&s_aOnTeesButtons[i], apOnTees[i], g_Config.m_FcFxOnTees == i, &OnTeesButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
						g_Config.m_FcFxOnTees = i;
				}
			}
			if(g_Config.m_FcFxType == 0 || g_Config.m_FcFxType == 3)
			{
				Right.HSplitTop(4.0f, nullptr, &Right);
				Right.HSplitTop(LineSize, &Row, &Right);
				DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcFxBetterSnow, FreedomText("Better snowflakes (мягкие светящиеся снежинки)", "Better snowflakes"), &g_Config.m_FcFxBetterSnow, &Row, LineSize);
			}
			Right.HSplitTop(4.0f, nullptr, &Right);
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcFxAmount, &g_Config.m_FcFxAmount, &Row, FreedomText("Количество", "Amount"), 10, 300, &CUi::ms_LinearScrollbarScale, 0, "%");
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcFxSize, &g_Config.m_FcFxSize, &Row, FreedomText("Размер", "Size"), 25, 300, &CUi::ms_LinearScrollbarScale, 0, "%");
			Right.HSplitTop(LineSize, &Row, &Right);
			// rain does not lie anywhere: its speed instead
			if(g_Config.m_FcFxType == 4)
				Ui()->DoScrollbarOption(&g_Config.m_FcFxRainSpeed, &g_Config.m_FcFxRainSpeed, &Row, FreedomText("Скорость дождя", "Rain speed"), 25, 300, &CUi::ms_LinearScrollbarScale, 0, "%");
			else
				Ui()->DoScrollbarOption(&g_Config.m_FcFxLieTime, &g_Config.m_FcFxLieTime, &Row, FreedomText("Лежат на блоках", "Lie on the blocks"), 1, 20, &CUi::ms_LinearScrollbarScale, 0, FreedomText(" сек", "s"));
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}
	s_LeftColumn.m_ScrollRegion.End(); // the one scroll region of both columns
}

/*****************
 * Tools tab     *
 *****************/
// Freedom: the runs of the run statistics: search (map or player) and sort by date
void CMenus::RenderFreedomRunsHistory(CUIRect MainView)
{
	const std::vector<CRunStats::SRun> &vRuns = GameClient()->m_RunStats.History();
	static CLineInputBuffered<64> s_SearchInput;
	static int64_t s_ClearArmedTime = 0; // "clear all" asks for a second press

	CUIRect TopBar, Back, Search, Clear, List;
	MainView.HSplitTop(26.0f, &TopBar, &List);
	List.HSplitTop(8.0f, nullptr, &List);
	TopBar.VSplitLeft(110.0f, &Back, &TopBar);
	TopBar.VSplitLeft(10.0f, nullptr, &TopBar);
	TopBar.VSplitRight(170.0f, &Search, &Clear);
	Search.VSplitRight(10.0f, &Search, nullptr);
	static CButtonContainer s_BackButton;
	if(DoButton_Menu(&s_BackButton, FreedomText("← Назад", "← Back"), 0, &Back, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f) || Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		m_FreedomRunsView = false;
	s_SearchInput.SetEmptyText(FreedomText("Поиск: карта или ник", "Search: map or name"));
	Ui()->DoEditBox(&s_SearchInput, &Search, 13.0f);
	const bool ClearArmed = s_ClearArmedTime != 0 && time_get() - s_ClearArmedTime < time_freq() * 3;
	static CButtonContainer s_ClearButton;
	if(DoButton_Menu(&s_ClearButton, ClearArmed ? FreedomText("Точно очистить?", "Really clear?") : FreedomText("Очистить все", "Clear all"), 0, &Clear, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f, ClearArmed ? ColorRGBA(0.8f, 0.2f, 0.2f, 0.6f) : ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f)) && !vRuns.empty())
	{
		if(ClearArmed)
		{
			GameClient()->m_RunStats.ClearHistory();
			s_ClearArmedTime = 0;
			return;
		}
		s_ClearArmedTime = time_get();
	}

	// the runs that match, the newest first
	std::vector<size_t> vShown;
	const char *pSearch = s_SearchInput.GetString();
	for(size_t i = 0; i < vRuns.size(); ++i)
	{
		const CRunStats::SRun &Run = vRuns[i];
		bool Match = pSearch[0] == '\0' || str_find_nocase(Run.m_Map.c_str(), pSearch);
		for(const CRunStats::SPlayer &Player : Run.m_vPlayers)
			Match = Match || str_find_nocase(Player.m_Name.c_str(), pSearch);
		if(Match)
			vShown.push_back(i);
	}
	std::stable_sort(vShown.begin(), vShown.end(), [&](size_t A, size_t B) { return vRuns[A].m_StartTime > vRuns[B].m_StartTime; });

	if(vShown.empty())
	{
		Ui()->DoLabel(&List, vRuns.empty() ? FreedomText("Забегов пока нет: они записываются, пока включена статистика забега", "No runs yet: they are kept while the run statistics are on") : FreedomText("Ничего не найдено", "Nothing found"), 14.0f, TEXTALIGN_MC);
		return;
	}

	static CScrollRegion s_ScrollRegion;
	CScrollRegionParams ScrollParams;
	ScrollParams.m_ScrollUnit = 60.0f;
	s_ScrollRegion.Begin(&List, &ScrollParams);
	char aBuf[512];
	static std::vector<CButtonContainer> s_vDeleteButtons;
	if(s_vDeleteButtons.size() < vRuns.size())
		s_vDeleteButtons.resize(vRuns.size() + 64);
	size_t DeleteIndex = (size_t)-1;
	for(size_t RunIndex : vShown)
	{
		const CRunStats::SRun *pRun = &vRuns[RunIndex];
		const float CardH = 26.0f + 18.0f * (float)std::max<size_t>(1, pRun->m_vPlayers.size());
		CUIRect Card;
		List.HSplitTop(CardH, &Card, &List);
		List.HSplitTop(6.0f, nullptr, &List);
		if(!s_ScrollRegion.AddRect(Card))
			continue;
		Card.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.25f), IGraphics::CORNER_ALL, 8.0f);
		Card.Margin(6.0f, &Card);
		// the cross deletes this run
		CUIRect Cross = {Card.x + Card.w - 20.0f, Card.y, 20.0f, 20.0f};
		Card.w -= 24.0f;
		if(Ui()->DoButton_FontIcon(&s_vDeleteButtons[RunIndex], FontIcon::XMARK, 0, &Cross, BUTTONFLAG_LEFT))
			DeleteIndex = RunIndex;

		// date, map, length, how it ended
		char aDate[64] = "";
		const time_t Time = (time_t)pRun->m_StartTime;
		if(const std::tm *pTime = std::localtime(&Time))
			std::strftime(aDate, sizeof(aDate), "%d.%m.%Y %H:%M", pTime);
		const int Seconds = pRun->m_DurationMs / 1000;
		str_format(aBuf, sizeof(aBuf), "%s  ·  %s  ·  %02d:%02d  ·  %s", aDate, pRun->m_Map.c_str(), Seconds / 60, Seconds % 60, pRun->m_Finished ? FreedomText("финиш", "finish") : FreedomText("ресет", "reset"));
		CUIRect Line;
		Card.HSplitTop(20.0f, &Line, &Card);
		TextRender()->TextColor(pRun->m_Finished ? ColorRGBA(0.55f, 1.0f, 0.6f, 1.0f) : TextRender()->DefaultTextColor());
		Ui()->DoLabel(&Line, aBuf, 13.0f, TEXTALIGN_ML, {.m_MaxWidth = Line.w, .m_EllipsisAtEnd = true});
		TextRender()->TextColor(TextRender()->DefaultTextColor());

		// every player: saves, aleds, freezes
		for(const CRunStats::SPlayer &Player : pRun->m_vPlayers)
		{
			Card.HSplitTop(18.0f, &Line, &Card);
			CUIRect Name, Values;
			Line.VSplitLeft(Line.w * 0.45f, &Name, &Values);
			Ui()->DoLabel(&Name, Player.m_Name.c_str(), 12.0f, TEXTALIGN_ML, {.m_MaxWidth = Name.w, .m_EllipsisAtEnd = true});
			str_format(aBuf, sizeof(aBuf), FreedomText("сейвы %d   аледы %d   фризы %d", "saves %d   aleds %d   freezes %d"), Player.m_Saves, Player.m_Aleds, Player.m_Freezes);
			Ui()->DoLabel(&Values, aBuf, 12.0f, TEXTALIGN_ML);
		}
	}
	s_ScrollRegion.End();
	if(DeleteIndex != (size_t)-1)
		GameClient()->m_RunStats.DeleteRun(DeleteIndex);
}

void CMenus::RenderFreedomToolsTab(CUIRect MainView)
{
	if(m_FreedomRunsView)
	{
		RenderFreedomRunsHistory(MainView);
		return;
	}
	static SFreedomColumn s_LeftColumn, s_RightColumn;
	CUIRect LeftColumn, RightColumn, Label, Row, Button;
	const float LineSize = 24.0f;
	CUIRect Left, Right;
	BeginFreedomColumns(s_LeftColumn, s_RightColumn, MainView, &Left, &Right);
	(void)LeftColumn;
	(void)RightColumn;

	// ---------------- Left column ----------------

	// Run statistics: saves, aleds and freezes of every player of the team, the runs
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Статистика забега", "Run Statistics"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcRunStats, FreedomText("Считать сейвы, аледы и фризы команды", "Count the team's saves, aleds and freezes"), &g_Config.m_FcRunStats, &Row, LineSize);
		Left.HSplitTop(6.0f, nullptr, &Left);
		Left.HSplitTop(22.0f, &Row, &Left);
		char aRuns[64];
		str_format(aRuns, sizeof(aRuns), FreedomText("История забегов (%d)", "Run history (%d)"), (int)GameClient()->m_RunStats.History().size());
		static CButtonContainer s_RunsButton;
		if(DoButton_Menu(&s_RunsButton, aRuns, 0, &Row, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f))
			m_FreedomRunsView = true;
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Titles above the players: from the run statistics of each Freedom Client player
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Титулы", "Titles"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcTitles, FreedomText("Титулы над игроками", "Titles above the players"), &g_Config.m_FcTitles, &Row, LineSize);
		if(g_Config.m_FcTitles)
		{
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_FcTitlesSize, &g_Config.m_FcTitlesSize, &Row, FreedomText("Размер", "Size"), 40, 200, &CUi::ms_LinearScrollbarScale, 0, "%");
		}
		const bool Russian = str_find_nocase(g_Config.m_ClLanguagefile, "russian") != nullptr;
		char aOwn[256];
		str_format(aOwn, sizeof(aOwn), FreedomText("Твой титул: %s (сейвы %d, аледы %d, забеги %d)", "Your title: %s (saves %d, aleds %d, runs %d)"), CRunStats::TitleName(GameClient()->m_RunStats.OwnTitle(), Russian), g_Config.m_FcStatsSaves, g_Config.m_FcStatsAleds, g_Config.m_FcStatsRuns);
		Left.HSplitTop(18.0f, &Label, &Left);
		TextRender()->TextColor(CRunStats::TitleColor(GameClient()->m_RunStats.OwnTitle()));
		Ui()->DoLabel(&Label, aOwn, 11.0f, TEXTALIGN_ML, {.m_MaxWidth = Label.w});
		TextRender()->TextColor(TextRender()->DefaultTextColor());
		Left.HSplitTop(16.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Нуб → Новичок → Игрок → Опытный → Про → Мастер → Хакер", "Noob → Rookie → Player → Skilled → Pro → Master → Hacker"), 10.0f, TEXTALIGN_ML, {.m_MaxWidth = Label.w});

		// the account on the site: the key protects the nickname, the statistics go to the leaderboard
		Left.HSplitTop(8.0f, nullptr, &Left);
		Left.HSplitTop(20.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Ключ защиты ника (с сайта):", "Nickname key (from the site):"), 14.0f, TEXTALIGN_ML);
		Left.HSplitTop(4.0f, nullptr, &Left);
		Left.HSplitTop(26.0f, &Row, &Left);
		CUIRect KeyBox, SiteButton;
		Row.VSplitRight(90.0f, &KeyBox, &SiteButton);
		KeyBox.VSplitRight(6.0f, &KeyBox, nullptr);
		static CLineInput s_AccountKey(g_Config.m_FcAccountKey, sizeof(g_Config.m_FcAccountKey));
		s_AccountKey.SetHidden(!s_AccountKey.IsActive());
		s_AccountKey.SetEmptyText("fc_...");
		Ui()->DoClearableEditBox(&s_AccountKey, &KeyBox, 12.0f);
		static CButtonContainer s_SiteButton;
		if(DoButton_Menu(&s_SiteButton, FreedomText("Сайт", "Site"), 0, &SiteButton))
		{
			char aSite[256];
			if(GameClient()->m_FreedomService.Url("/", aSite, sizeof(aSite)))
				Client()->ViewLink(aSite);
		}
		char aAccount[128];
		const CFreedomService &Service = GameClient()->m_FreedomService;
		if(!g_Config.m_FcPresence || !Service.Enabled())
			str_copy(aAccount, FreedomText("Включи присутствие, чтобы считалось на сайте", "Turn on presence to count on the site"));
		else if(!Service.AccountKnown())
			str_copy(aAccount, FreedomText("Аккаунт: проверится, когда зайдёшь на сервер", "Account: checked once you join a server"));
		else if(Service.AccountNick()[0] != '\0')
			str_format(aAccount, sizeof(aAccount), FreedomText("Аккаунт: %s, статистика идёт в лидерборд", "Account: %s, statistics go to the leaderboard"), Service.AccountNick());
		else if(g_Config.m_FcAccountKey[0] != '\0')
			str_copy(aAccount, FreedomText("Ключ не подошёл: создай новый на сайте", "The key did not fit: make a new one on the site"));
		else
			str_copy(aAccount, FreedomText("Ник не зарегистрирован на сайте", "The nickname is not registered on the site"));
		Left.HSplitTop(18.0f, &Label, &Left);
		Ui()->DoLabel(&Label, aAccount, 11.0f, TEXTALIGN_ML, {.m_MaxWidth = Label.w});
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Twitch chat
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Twitch чат", "Twitch Chat"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(5.0f, nullptr, &Left);
		Left.HSplitTop(20.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Имя канала Twitch:", "Twitch Channel:"), 14.0f, TEXTALIGN_ML);
		Left.HSplitTop(4.0f, nullptr, &Left);
		Left.HSplitTop(30.0f, &Button, &Left);
		static CLineInput s_TwitchChannel(g_Config.m_FcTwitchChatNick, sizeof(g_Config.m_FcTwitchChatNick));
		Ui()->DoEditBox(&s_TwitchChannel, &Button, 14.0f);

		Left.HSplitTop(6.0f, nullptr, &Left);
		Left.HSplitTop(20.0f, &Row, &Left);
		Button.w = Row.w * 0.5f;
		Button.h = Row.h;
		Button.x = Row.x + (Row.w - Button.w) * 0.5f;
		Button.y = Row.y;
		static CButtonContainer s_TwitchChatButton;
		const bool TwitchActive = GameClient()->m_TwitchChat.IsActive();
		if(DoButton_Menu(&s_TwitchChatButton, TwitchActive ? FreedomText("Отключить Twitch чат", "Disconnect Twitch Chat") : FreedomText("Подключить Twitch чат", "Connect Twitch Chat"), 0, &Button, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 5.0f, 0.0f))
		{
			if(TwitchActive)
				GameClient()->m_TwitchChat.Stop();
			else
				GameClient()->m_TwitchChat.Start();
		}

		Left.HSplitTop(6.0f, nullptr, &Left);
		Left.HSplitTop(20.0f, &Label, &Left);
		char aTwitchStatus[128];
		GameClient()->m_TwitchChat.GetStatusText(aTwitchStatus, sizeof(aTwitchStatus));
		Ui()->DoLabel(&Label, aTwitchStatus, 12.0f, TEXTALIGN_ML);
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Team: auto lock with a configurable delay (BestClient)
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Команда", "Team"), 20.0f, TEXTALIGN_ML);
		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcAutoTeamLock, FreedomText("Автолок после захода в тиму (через N сек)", "Lock team automatically after joining"), &g_Config.m_BcAutoTeamLock, &Row, LineSize);
		if(g_Config.m_BcAutoTeamLock)
		{
			Left.HSplitTop(LineSize, &Row, &Left);
			Ui()->DoScrollbarOption(&g_Config.m_BcAutoTeamLockDelay, &g_Config.m_BcAutoTeamLockDelay, &Row, FreedomText("Задержка (КД)", "Lock delay"), 0, 30, &CUi::ms_LinearScrollbarScale, 0, FreedomText(" сек", "s"));
		}
		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcAutoLockStart, FreedomText("Автолок при старте", "Lock team when the race starts"), &g_Config.m_FcAutoLockStart, &Row, LineSize);
		Left.HSplitTop(LineSize, &Row, &Left);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcAutoLockKill, FreedomText("Автолок перед ресетом (килл ждёт лока)", "Lock team before a reset (the kill waits)"), &g_Config.m_FcAutoLockKill, &Row, LineSize);
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// Finish prediction (BestClient)
	{
		const float StartY = Left.y;
		Left.HSplitTop(28.0f, &Label, &Left);
		Ui()->DoLabel(&Label, FreedomText("Предсказание финиша", "Finish Prediction"), 20.0f, TEXTALIGN_ML);
		RenderFreedomFinishPredictionSettings(Left, LineSize);
		EndFreedomSection(s_LeftColumn, Left, StartY);
	}

	// ---------------- Right column ----------------

	// Kill hold: the kill key resets as usual, held for a while it sends /kill (past the kill protection)
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Килл", "Kill"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcKillHold, FreedomText("Удержание бинда килла: /kill", "Hold the kill bind: /kill"), &g_Config.m_FcKillHold, &Row, LineSize);
		if(g_Config.m_FcKillHold)
		{
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcKillHoldTime, &g_Config.m_FcKillHoldTime, &Row, FreedomText("Держать", "Hold"), 1, 30, &CUi::ms_LinearScrollbarScale, 0, FreedomText(" сек", "s"));
		}
		Right.HSplitTop(18.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Работает с любой клавишей, на которой стоит kill", "Works with any key bound to kill"), 11.0f, TEXTALIGN_ML);
		EndFreedomSection(s_RightColumn, Right, StartY);
	}

	// Snap Tap (BestClient)
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, "Snap Tap", 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcSnapTap, FreedomText("Включить", "Enable"), &g_Config.m_BcSnapTap, &Row, LineSize);
		if(g_Config.m_BcSnapTap)
		{
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_BcSnapTapDelay, &g_Config.m_BcSnapTapDelay, &Row, FreedomText("Задержка смены", "Switch delay"), 0, 200, &CUi::ms_LinearScrollbarScale, 0, FreedomText(" мс", "ms"));
			Right.HSplitTop(20.0f, &Label, &Right);
			Ui()->DoLabel(&Label, FreedomText("Зажаты обе стороны: идёт в последнюю нажатую", "Both sides held: moves to the last pressed one"), 11.0f, TEXTALIGN_ML);
			if(GameClient()->m_SnapTap.IsBlockedByCommunity())
			{
				Right.HSplitTop(20.0f, &Label, &Right);
				TextRender()->TextColor(1.0f, 0.55f, 0.4f, 1.0f);
				Ui()->DoLabel(&Label, FreedomText("Отключено на этом сервере (DDNet)", "Disabled on this server (DDNet)"), 11.0f, TEXTALIGN_ML);
				TextRender()->TextColor(TextRender()->DefaultTextColor());
			}
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}

	// Gores mode (BestClient)
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Гор мод", "Gores Mode"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcGoresMode, FreedomText("Включить гор мод", "Enable gores mode"), &g_Config.m_BcGoresMode, &Row, LineSize);
		if(g_Config.m_BcGoresMode)
		{
			Right.HSplitTop(LineSize, &Row, &Right);
			DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcGoresModeDisableIfWeapons, FreedomText("Выключать с дробовиком, гранатой и лазером", "Disable with shotgun, grenade or laser"), &g_Config.m_BcGoresModeDisableIfWeapons, &Row, LineSize);
			Right.HSplitTop(20.0f, &Label, &Right);
			Ui()->DoLabel(&Label, FreedomText("Пистолет в руках, выстрел бьёт молотом", "Holds the gun, fire hits with the hammer"), 11.0f, TEXTALIGN_ML);
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}
	// Rollback (BestClient): the game is recorded all the time, a key saves the last seconds as a demo (like Medal)
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Роллбек", "Rollback"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		{
			// through the console: the recording starts (or stops) right away, not only on the next join
			static CButtonContainer s_ReplaysCheckbox;
			if(DoButton_CheckBox(&s_ReplaysCheckbox, FreedomText("Записывать последние секунды игры", "Keep recording the last seconds of the game"), g_Config.m_ClReplays, &Row))
				Console()->ExecuteLine(g_Config.m_ClReplays ? "cl_replays 0" : "cl_replays 1", IConsole::CLIENT_ID_UNSPECIFIED);
		}
		if(g_Config.m_ClReplays)
		{
			// the length of a rollback, 10 s .. 5 min
			if(g_Config.m_ClReplayLength < 10 || g_Config.m_ClReplayLength > 300)
				g_Config.m_ClReplayLength = std::clamp(g_Config.m_ClReplayLength, 10, 300);
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_ClReplayLength, &g_Config.m_ClReplayLength, &Row, FreedomText("Сохранять последние", "Save the last"), 10, 300, &CUi::ms_LinearScrollbarScale, 0, FreedomText(" сек", "s"));
			Right.HSplitTop(4.0f, nullptr, &Right);
			static CButtonContainer s_RollbackReader, s_RollbackClear;
			DoLine_KeyReader(Right, s_RollbackReader, s_RollbackClear, FreedomText("Клавиша сохранения", "Save key"), "fc_save_rollback");

			Right.HSplitTop(4.0f, nullptr, &Right);
			Right.HSplitTop(22.0f, &Row, &Right);
			CUIRect SaveButton, FolderButton;
			Row.VSplitMid(&SaveButton, &FolderButton, 6.0f);
			static CButtonContainer s_RollbackSave, s_RollbackFolder;
			if(DoButton_Menu(&s_RollbackSave, FreedomText("Сохранить сейчас", "Save now"), 0, &SaveButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
				GameClient()->m_RollbackDemo.SaveRollback();
			if(DoButton_Menu(&s_RollbackFolder, FreedomText("Открыть папку", "Open folder"), 0, &FolderButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
			{
				Storage()->CreateFolder("demos", IStorage::TYPE_SAVE);
				Storage()->CreateFolder("demos/replays", IStorage::TYPE_SAVE);
				Storage()->CreateFolder(CRollbackDemo::FOLDER, IStorage::TYPE_SAVE);
				char aPath[IO_MAX_PATH_LENGTH];
				Storage()->GetCompletePath(IStorage::TYPE_SAVE, CRollbackDemo::FOLDER, aPath, sizeof(aPath));
				Client()->ViewFile(aPath);
			}
			Right.HSplitTop(20.0f, &Label, &Right);
			Ui()->DoLabel(&Label, FreedomText("Сохраняется демкой: смотреть в Демо", "Saved as a demo: watch it in Demos"), 11.0f, TEXTALIGN_ML);
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}
	// Clips: the last seconds as a video with sound (like Medal)
	if(CClipRecorder::IsSupported())
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Клипы", "Clips"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(LineSize, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcClips, FreedomText("Записывать клипы (mp4)", "Record clips (mp4)"), &g_Config.m_FcClips, &Row, LineSize);
		if(g_Config.m_FcClips)
		{
			const CClipRecorder::CSettings Clip = GameClient()->m_Clips.WantedSettings();
			Right.HSplitTop(LineSize, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcClipsLength, &g_Config.m_FcClipsLength, &Row, FreedomText("Последние", "The last"), 5, 300, &CUi::ms_LinearScrollbarScale, 0, FreedomText(" сек", "s"));
			Right.HSplitTop(4.0f, nullptr, &Right);
			static CButtonContainer s_ClipReader, s_ClipClear;
			DoLine_KeyReader(Right, s_ClipReader, s_ClipClear, FreedomText("Клавиша сохранения", "Save key"), "fc_clip_save");

			// a row of buttons, one of them is chosen
			const auto Choice = [&](const char *pLabel, CButtonContainer *pButtons, const char *const *ppNames, const int *pValues, int Num, int *pOption, const char *pLastTooltip = nullptr) {
				Right.HSplitTop(4.0f, nullptr, &Right);
				Right.HSplitTop(22.0f, &Row, &Right);
				CUIRect ChoiceLabel;
				Row.VSplitLeft(Row.w * 0.3f, &ChoiceLabel, &Row);
				Ui()->DoLabel(&ChoiceLabel, pLabel, 13.0f, TEXTALIGN_ML);
				const float ButtonW = (Row.w - (Num - 1) * 4.0f) / Num;
				for(int i = 0; i < Num; ++i)
				{
					CUIRect ChoiceButton;
					Row.VSplitLeft(ButtonW, &ChoiceButton, &Row);
					Row.VSplitLeft(4.0f, nullptr, &Row);
					if(DoButton_Menu(&pButtons[i], ppNames[i], *pOption == pValues[i], &ChoiceButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
						*pOption = pValues[i];
					if(pLastTooltip && i == Num - 1)
						GameClient()->m_Tooltips.DoToolTip(&pButtons[i], &ChoiceButton, pLastTooltip);
				}
			};
			static CButtonContainer s_aHeightButtons[4], s_aFpsButtons[2], s_aQualityButtons[3], s_aFormatButtons[2];
			static const int s_aHeights[4] = {720, 1080, 1440, 2160}, s_aFps[2] = {30, 60}, s_aQualities[3] = {0, 1, 2}, s_aFormats[2] = {0, 1};
			const char *apHeights[4] = {"720p", "1080p", "1440p", "4K"}, *apFps[2] = {"30 FPS", "60 FPS"}, *apFormats[2] = {"H.264", "AV1"};
			const char *apQualities[3] = {FreedomText("Лёгкий", "Small"), FreedomText("Средний", "Medium"), FreedomText("Высокий", "High")};
			Choice(FreedomText("Разрешение", "Resolution"), s_aHeightButtons, apHeights, s_aHeights, 4, &g_Config.m_FcClipsHeight);
			Choice(FreedomText("Кадры", "Frames"), s_aFpsButtons, apFps, s_aFps, 2, &g_Config.m_FcClipsFps);
			Choice(FreedomText("Качество", "Quality"), s_aQualityButtons, apQualities, s_aQualities, 3, &g_Config.m_FcClipsQuality);
			if(CClipRecorder::CanAv1())
				Choice(FreedomText("Формат", "Format"), s_aFormatButtons, apFormats, s_aFormats, 2, &g_Config.m_FcClipsAv1, FreedomText("Файлы на треть меньше. Видны в Discord и браузере, но открываются не в каждом видеоредакторе", "Files are a third smaller. Discord and browsers show them, but not every video editor opens them"));
			char aSize[64];
			str_format(aSize, sizeof(aSize), FreedomText("Размер файла: около %d МБ", "File size: about %d MB"), (int)std::ceil(CClipRecorder::FileSize(Clip, g_Config.m_FcClipsLength)));
			Right.HSplitTop(20.0f, &Label, &Right);
			Ui()->DoLabel(&Label, aSize, 11.0f, TEXTALIGN_ML);

			// the sound: what is recorded and how loud it is
			const auto SoundRow = [&](const char *pLabel, int *pEnabled, int *pVolume, int Max) {
				Right.HSplitTop(LineSize, &Row, &Right);
				CUIRect CheckBox, Slider, Value;
				Row.VSplitLeft(Row.w * 0.5f, &CheckBox, &Slider);
				DoButton_CheckBoxAutoVMarginAndSet(pEnabled, pLabel, pEnabled, &CheckBox, LineSize);
				if(!*pEnabled)
					return;
				Slider.VSplitRight(42.0f, &Slider, &Value);
				*pVolume = CUi::ms_LinearScrollbarScale.ToAbsolute(Ui()->DoScrollbarH(pVolume, &Slider, CUi::ms_LinearScrollbarScale.ToRelative(*pVolume, 0, Max)), 0, Max);
				char aValue[16];
				str_format(aValue, sizeof(aValue), "%d%%", *pVolume);
				Ui()->DoLabel(&Value, aValue, 12.0f, TEXTALIGN_MR);
			};
			SoundRow(FreedomText("Звук игры", "Game"), &g_Config.m_FcClipsGame, &g_Config.m_FcClipsGameVolume, 200);
#if defined(CONF_FAMILY_WINDOWS)
			SoundRow(FreedomText("Рабочий стол", "Desktop"), &g_Config.m_FcClipsDesktop, &g_Config.m_FcClipsDesktopVolume, 200);
#endif
			SoundRow(FreedomText("Микрофон", "Microphone"), &g_Config.m_FcClipsMic, &g_Config.m_FcClipsMicVolume, 300);
			if(g_Config.m_FcClipsMic)
			{
				static std::vector<std::string> s_vMics;
				static int64_t s_MicsTime = 0;
				if(s_MicsTime == 0 || time_get() - s_MicsTime > 5 * time_freq())
				{
					s_vMics = CClipRecorder::Microphones();
					s_MicsTime = time_get();
				}
				static std::vector<const char *> s_vpMicNames;
				s_vpMicNames.assign(1, FreedomText("Микрофон по умолчанию", "Default microphone"));
				int Selected = g_Config.m_FcClipsMicDevice[0] == '\0' ? 0 : -1;
				for(const std::string &Mic : s_vMics)
				{
					if(str_comp(Mic.c_str(), g_Config.m_FcClipsMicDevice) == 0)
						Selected = (int)s_vpMicNames.size();
					s_vpMicNames.push_back(Mic.c_str());
				}
				if(Selected < 0) // unplugged at the moment
				{
					Selected = (int)s_vpMicNames.size();
					s_vpMicNames.push_back(g_Config.m_FcClipsMicDevice);
				}
				Right.HSplitTop(2.0f, nullptr, &Right);
				Right.HSplitTop(22.0f, &Row, &Right);
				static CUi::SDropDownState s_MicState;
				static CScrollRegion s_MicScrollRegion;
				s_MicState.m_SelectionPopupContext.m_pScrollRegion = &s_MicScrollRegion;
				const int NewSelected = Ui()->DoDropDown(&Row, Selected, s_vpMicNames.data(), s_vpMicNames.size(), s_MicState);
				if(NewSelected != Selected && NewSelected == 0)
					g_Config.m_FcClipsMicDevice[0] = '\0';
				else if(NewSelected != Selected && NewSelected > 0 && NewSelected <= (int)s_vMics.size())
					str_copy(g_Config.m_FcClipsMicDevice, s_vMics[NewSelected - 1].c_str());

				// how loud it is right now
				static float s_MicLevel = 0.0f;
				s_MicLevel = std::max(CClipRecorder::Get().Peak(CClipRecorder::SOURCE_MIC), s_MicLevel - Client()->RenderFrameTime() * 1.5f);
				Right.HSplitTop(5.0f, nullptr, &Right);
				Right.HSplitTop(4.0f, &Row, &Right);
				Row.Draw(ColorRGBA(1.0f, 1.0f, 1.0f, 0.12f), IGraphics::CORNER_ALL, 2.0f);
				Row.w *= std::sqrt(std::clamp(s_MicLevel, 0.0f, 1.0f));
				if(Row.w > 4.0f)
					Row.Draw(s_MicLevel > 0.95f ? ColorRGBA(1.0f, 0.4f, 0.35f, 0.9f) : ColorRGBA(0.45f, 0.9f, 0.55f, 0.9f), IGraphics::CORNER_ALL, 2.0f);
			}

			Right.HSplitTop(8.0f, nullptr, &Right);
			Right.HSplitTop(22.0f, &Row, &Right);
			CUIRect SaveButton, FolderButton;
			Row.VSplitMid(&SaveButton, &FolderButton, 6.0f);
			static CButtonContainer s_ClipSave, s_ClipFolder;
			if(DoButton_Menu(&s_ClipSave, FreedomText("Сохранить сейчас", "Save now"), 0, &SaveButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
				GameClient()->m_Clips.Save();
			if(DoButton_Menu(&s_ClipFolder, FreedomText("Открыть папку", "Open folder"), 0, &FolderButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
			{
				Storage()->CreateFolder(CClips::FOLDER, IStorage::TYPE_SAVE);
				char aPath[IO_MAX_PATH_LENGTH];
				Storage()->GetCompletePath(IStorage::TYPE_SAVE, CClips::FOLDER, aPath, sizeof(aPath));
				Client()->ViewFile(aPath);
			}
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}
	// Spectator zoom: its own zoom while spectating, the game zoom comes back when you leave
	{
		const float StartY = Right.y;
		Right.HSplitTop(28.0f, &Label, &Right);
		Ui()->DoLabel(&Label, FreedomText("Зум наблюдателя", "Spectator Zoom"), 20.0f, TEXTALIGN_ML);
		Right.HSplitTop(24.0f, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcSpecZoom, FreedomText("Свой зум в режиме наблюдателя", "Own zoom while spectating"), &g_Config.m_FcSpecZoom, &Row, 24.0f);
		if(g_Config.m_FcSpecZoom)
		{
			Right.HSplitTop(24.0f, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcSpecZoomLevel, &g_Config.m_FcSpecZoomLevel, &Row, FreedomText("Зум (меньше: видно больше карты)", "Zoom (lower: more of the map)"), 0, 20);
		}

		// own view: a square in a corner with your own tee while spectating
		Right.HSplitTop(24.0f, &Row, &Right);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcSpecSelfView, FreedomText("Окно с обзором на себя", "Window with a view of yourself"), &g_Config.m_FcSpecSelfView, &Row, 24.0f);
		if(g_Config.m_FcSpecSelfView)
		{
			Right.HSplitTop(24.0f, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcSpecSelfViewSize, &g_Config.m_FcSpecSelfViewSize, &Row, FreedomText("Размер окна", "Window size"), 15, 50, &CUi::ms_LinearScrollbarScale, 0, "%");
			Right.HSplitTop(24.0f, &Row, &Right);
			Ui()->DoScrollbarOption(&g_Config.m_FcSpecSelfViewZoom, &g_Config.m_FcSpecSelfViewZoom, &Row, FreedomText("Обзор (больше: видно больше)", "View (higher: more around)"), 40, 250, &CUi::ms_LinearScrollbarScale, 0, "%");
			Right.HSplitTop(4.0f, nullptr, &Right);
			Right.HSplitTop(22.0f, &Row, &Right);
			static CButtonContainer s_aCornerButtons[4];
			const char *apCorners[] = {FreedomText("Слева сверху", "Top left"), FreedomText("Справа сверху", "Top right"), FreedomText("Слева снизу", "Bottom left"), FreedomText("Справа снизу", "Bottom right")};
			const float CornerW = (Row.w - 3 * 4.0f) / 4.0f;
			for(int i = 0; i < 4; ++i)
			{
				CUIRect CornerButton;
				Row.VSplitLeft(CornerW, &CornerButton, &Row);
				Row.VSplitLeft(4.0f, nullptr, &Row);
				if(DoButton_Menu(&s_aCornerButtons[i], apCorners[i], g_Config.m_FcSpecSelfViewCorner == i, &CornerButton, BUTTONFLAG_LEFT, nullptr, IGraphics::CORNER_ALL, 4.0f, 0.0f))
					g_Config.m_FcSpecSelfViewCorner = i;
			}
			Right.HSplitTop(4.0f, nullptr, &Right);
			Right.HSplitTop(24.0f, &Row, &Right);
			DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcSpecSelfViewShowAll, FreedomText("Видеть игроков рядом с собой (/showall)", "See players near you (/showall)"), &g_Config.m_FcSpecSelfViewShowAll, &Row, 24.0f);
		}
		EndFreedomSection(s_RightColumn, Right, StartY);
	}
	s_LeftColumn.m_ScrollRegion.End(); // the one scroll region of both columns
}

// Filled in by the next porting steps
void CMenus::RenderFreedomUiStyleSettings(CUIRect &View, float LineSize)
{
	// BestClient "Better UI" style, with the Cyrene font
	CUIRect Row;
	View.HSplitTop(LineSize, &Row, &View);
	if(DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMenuUiStyle, FreedomText("Новый стиль интерфейса (Better UI)", "Better UI style"), &g_Config.m_BcMenuUiStyle, &Row, LineSize))
		FreedomUiFont::Refresh(GameClient());
	if(!g_Config.m_BcMenuUiStyle)
		return;

	View.HSplitTop(LineSize, &Row, &View);
	Row.VSplitLeft(LineSize, nullptr, &Row);
	if(DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMenuUiBetterFont, FreedomText("Шрифт Cyrene", "Cyrene font"), &g_Config.m_BcMenuUiBetterFont, &Row, LineSize))
		FreedomUiFont::Refresh(GameClient());
	if(g_Config.m_BcMenuUiBetterFont && !FreedomUiFont::BetterFontFace(TextRender()))
	{
		View.HSplitTop(18.0f, &Row, &View);
		Row.VSplitLeft(LineSize, nullptr, &Row);
		TextRender()->TextColor(1.0f, 0.55f, 0.4f, 1.0f);
		Ui()->DoLabel(&Row, FreedomText("Шрифт не найден в data/tclient/fonts", "Font not found in data/tclient/fonts"), 11.0f, TEXTALIGN_ML);
		TextRender()->TextColor(TextRender()->DefaultTextColor());
	}
	View.HSplitTop(LineSize, &Row, &View);
	Row.VSplitLeft(LineSize, nullptr, &Row);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMenuUiNewCheckbox, FreedomText("Новые чекбоксы", "Better checkboxes"), &g_Config.m_BcMenuUiNewCheckbox, &Row, LineSize);
	View.HSplitTop(LineSize, &Row, &View);
	Row.VSplitLeft(LineSize, nullptr, &Row);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMenuUiNewScrollbar, FreedomText("Новые ползунки", "Better sliders"), &g_Config.m_BcMenuUiNewScrollbar, &Row, LineSize);
	View.HSplitTop(LineSize, &Row, &View);
	Row.VSplitLeft(LineSize, nullptr, &Row);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMenuUiNewColorPicker, FreedomText("Новая палитра цвета", "Better color picker"), &g_Config.m_BcMenuUiNewColorPicker, &Row, LineSize);
}

void CMenus::RenderFreedomScoreboardSettings(CUIRect &View, float LineSize)
{
	// BestClient friend list mark and player actions in the scoreboard
	CUIRect Row;
	View.HSplitTop(LineSize, &Row, &View);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcScoreboardFriendMark, FreedomText("Сердечко у друзей в табе", "Friend heart in scoreboard"), &g_Config.m_BcScoreboardFriendMark, &Row, LineSize);
	View.HSplitTop(34.0f, &Row, &View);
	Ui()->DoLabel(&Row, FreedomText("Курсор в табе: бинд toggle_scoreboard_cursor, клик по игроку открывает действия", "Scoreboard cursor: bind toggle_scoreboard_cursor, click a player for actions"), 11.0f, TEXTALIGN_ML, {.m_MaxWidth = Row.w});
}

void CMenus::RenderFreedomMusicPlayerSettings(CUIRect &View, float LineSize)
{
	// BestClient music player: shows the track playing in Windows (Spotify, browser, ...)
	CUIRect Row, Label, Button;
	View.HSplitTop(LineSize, &Row, &View);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMusicPlayer, FreedomText("Включить музыкальный плеер", "Enable music player"), &g_Config.m_BcMusicPlayer, &Row, LineSize);
	View.HSplitTop(18.0f, &Row, &View);
#if defined(CONF_PLATFORM_ANDROID)
	Ui()->DoLabel(&Row, FreedomText("На телефоне показывает только плашку со временем", "On the phone it only shows a pill with the time"), 11.0f, TEXTALIGN_ML);
#else
	Ui()->DoLabel(&Row, FreedomText("Показывает трек, который играет в Windows (Spotify, браузер и т.д.)", "Shows the track playing in Windows (Spotify, browser, ...)"), 11.0f, TEXTALIGN_ML);
#endif
	if(!g_Config.m_BcMusicPlayer)
		return;

	// Freedom: idle pill (no track) - what time it shows
	{
		View.HSplitTop(5.0f, nullptr, &View);
#if !defined(CONF_PLATFORM_ANDROID)
		View.HSplitTop(LineSize, &Row, &View);
		DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_FcMusicIdleSimple, FreedomText("Без трека — только плашка со временем", "No track: only a pill with the time"), &g_Config.m_FcMusicIdleSimple, &Row, LineSize);
#endif
		View.HSplitTop(LineSize, &Row, &View);
		Row.VSplitLeft(110.0f, &Label, &Button);
		Ui()->DoLabel(&Label, FreedomText("Время", "Time"), 14.0f, TEXTALIGN_ML);
		static CButtonContainer s_aIdleTimeButtons[2];
		const char *apIdleTime[] = {FreedomText("Часы", "Clock"), FreedomText("Таймер карты", "Map timer")};
		for(int i = 0; i < 2; i++)
		{
			CUIRect Btn;
			Button.VSplitLeft(Button.w / (2 - i), &Btn, &Button);
			if(DoButton_Menu(&s_aIdleTimeButtons[i], apIdleTime[i], g_Config.m_FcMusicIdleTime == i, &Btn, BUTTONFLAG_LEFT, nullptr, i == 0 ? IGraphics::CORNER_L : IGraphics::CORNER_R))
				g_Config.m_FcMusicIdleTime = i;
		}
	}
#if defined(CONF_PLATFORM_ANDROID)
	// no media session on Android: visualizer, colors and lyrics have nothing to show
	return;
#endif

	// Freedom: keys to skip tracks
	View.HSplitTop(5.0f, nullptr, &View);
	static CButtonContainer s_MusicNextReader, s_MusicNextClear, s_MusicPrevReader, s_MusicPrevClear;
	DoLine_KeyReader(View, s_MusicNextReader, s_MusicNextClear, FreedomText("Следующий трек", "Next track"), "fc_music_next");
	DoLine_KeyReader(View, s_MusicPrevReader, s_MusicPrevClear, FreedomText("Предыдущий трек", "Previous track"), "fc_music_prev");

	static CUi::SDropDownState s_VisualizerModeState, s_ColorModeState;
	static CScrollRegion s_VisualizerModeScrollRegion, s_ColorModeScrollRegion;
	s_VisualizerModeState.m_SelectionPopupContext.m_pScrollRegion = &s_VisualizerModeScrollRegion;
	s_ColorModeState.m_SelectionPopupContext.m_pScrollRegion = &s_ColorModeScrollRegion;

	const char *apVisualizerModes[] = {FreedomText("Снизу", "Bottom"), FreedomText("По центру", "Center"), FreedomText("Сверху", "Up")};
	View.HSplitTop(5.0f, nullptr, &View);
	View.HSplitTop(LineSize, &Row, &View);
	Row.VSplitLeft(110.0f, &Label, &Button);
	Ui()->DoLabel(&Label, FreedomText("Визуализатор", "Visualizer"), 14.0f, TEXTALIGN_ML);
	g_Config.m_BcMusicPlayerVisualizerMode = std::clamp(Ui()->DoDropDown(&Button, g_Config.m_BcMusicPlayerVisualizerMode, apVisualizerModes, std::size(apVisualizerModes), s_VisualizerModeState), 0, 2);

	const char *apColorModes[] = {FreedomText("Свой цвет", "Static color"), FreedomText("Цвет обложки", "Cover color")};
	View.HSplitTop(5.0f, nullptr, &View);
	View.HSplitTop(LineSize, &Row, &View);
	Row.VSplitLeft(110.0f, &Label, &Button);
	Ui()->DoLabel(&Label, FreedomText("Цвет", "Color"), 14.0f, TEXTALIGN_ML);
	g_Config.m_BcMusicPlayerColorMode = std::clamp(Ui()->DoDropDown(&Button, g_Config.m_BcMusicPlayerColorMode, apColorModes, std::size(apColorModes), s_ColorModeState), 0, 1);
	if(g_Config.m_BcMusicPlayerColorMode == 0)
	{
		static CButtonContainer s_StaticColorButton;
		View.HSplitTop(5.0f, nullptr, &View);
		DoLine_ColorPicker(&s_StaticColorButton, 25.0f, 13.0f, 0.0f, &View, FreedomText("Цвет визуализатора", "Visualizer color"), &g_Config.m_BcMusicPlayerStaticColor, ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f), false);
	}

	View.HSplitTop(LineSize, &Row, &View);
	Ui()->DoScrollbarOption(&g_Config.m_BcMusicPlayerVisualizerColumns, &g_Config.m_BcMusicPlayerVisualizerColumns, &Row, FreedomText("Полосок", "Bars"), 5, 10);
	View.HSplitTop(LineSize, &Row, &View);
	Ui()->DoScrollbarOption(&g_Config.m_BcMusicPlayerVisualizerRounding, &g_Config.m_BcMusicPlayerVisualizerRounding, &Row, FreedomText("Скругление полосок", "Bar rounding"), 0, 200);
	View.HSplitTop(LineSize, &Row, &View);
	Ui()->DoScrollbarOption(&g_Config.m_BcMusicPlayerTextScale, &g_Config.m_BcMusicPlayerTextScale, &Row, FreedomText("Размер текста", "Text scale"), 70, 150, &CUi::ms_LinearScrollbarScale, 0, "%");
	View.HSplitTop(LineSize, &Row, &View);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMusicPlayerShowLyrics, FreedomText("Показывать текст песни", "Show lyrics"), &g_Config.m_BcMusicPlayerShowLyrics, &Row, LineSize);
	if(g_Config.m_BcMusicPlayerShowLyrics)
	{
	}
	View.HSplitTop(LineSize, &Row, &View);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcMusicPlayerShowCurrentTime, FreedomText("Показывать время трека", "Show current time"), &g_Config.m_BcMusicPlayerShowCurrentTime, &Row, LineSize);
}

void CMenus::RenderFreedomFinishPredictionSettings(CUIRect &View, float LineSize)
{
	// BestClient finish prediction
	CUIRect Row, Label, Button;
	View.HSplitTop(LineSize, &Row, &View);
	if(DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcFinishPrediction, FreedomText("Включить предсказание финиша", "Enable finish prediction"), &g_Config.m_BcFinishPrediction, &Row, LineSize))
		GameClient()->m_FinishPrediction.RequestPathRebuild();
	if(!g_Config.m_BcFinishPrediction)
		return;

	static CUi::SDropDownState s_TimeModeState;
	static CScrollRegion s_TimeModeScrollRegion;
	s_TimeModeState.m_SelectionPopupContext.m_pScrollRegion = &s_TimeModeScrollRegion;
	const char *apTimeModes[] = {FreedomText("Сколько осталось", "Time left"), FreedomText("Итоговое время", "Predicted finish time")};
	View.HSplitTop(5.0f, nullptr, &View);
	View.HSplitTop(LineSize, &Row, &View);
	Row.VSplitLeft(110.0f, &Label, &Button);
	Ui()->DoLabel(&Label, FreedomText("Время", "Time"), 14.0f, TEXTALIGN_ML);
	g_Config.m_BcFinishPredictionTimeMode = std::clamp(Ui()->DoDropDown(&Button, g_Config.m_BcFinishPredictionTimeMode, apTimeModes, std::size(apTimeModes), s_TimeModeState), 0, 1);

	View.HSplitTop(LineSize, &Row, &View);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcFinishPredictionShowTime, FreedomText("Показывать время", "Show time"), &g_Config.m_BcFinishPredictionShowTime, &Row, LineSize);
	View.HSplitTop(LineSize, &Row, &View);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcFinishPredictionShowMillis, FreedomText("Показывать миллисекунды", "Show milliseconds"), &g_Config.m_BcFinishPredictionShowMillis, &Row, LineSize);
	View.HSplitTop(LineSize, &Row, &View);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcFinishPredictionShowPercentage, FreedomText("Показывать процент пути", "Show progress percentage"), &g_Config.m_BcFinishPredictionShowPercentage, &Row, LineSize);
	View.HSplitTop(LineSize, &Row, &View);
	DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcFinishPredictionShowAlways, FreedomText("Показывать до старта", "Show before race start"), &g_Config.m_BcFinishPredictionShowAlways, &Row, LineSize);
	View.HSplitTop(LineSize, &Row, &View);
	if(DoButton_CheckBoxAutoVMarginAndSet(&g_Config.m_BcFinishPredictionConsiderFreezeWalls, FreedomText("Учитывать перепрыгиваемый фриз (эксп.)", "Treat jumpable freeze as passable (exp.)"), &g_Config.m_BcFinishPredictionConsiderFreezeWalls, &Row, LineSize))
		GameClient()->m_FinishPrediction.RequestPathRebuild();
}

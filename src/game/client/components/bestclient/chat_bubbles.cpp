/* Copyright © 2026 BestProject Team */
#include "chat_bubbles.h"

#include <base/color.h>
#include <base/str.h>
#include <base/time.h>
#include <base/vmath.h>

#include <engine/client.h>
#include <engine/graphics.h>
#include <engine/shared/config.h>
#include <engine/shared/protocol.h>
#include <engine/textrender.h>

#include <generated/protocol.h>

#include <game/client/components/chat.h>
#include <game/client/gameclient.h>

#include <algorithm>

CChat *CChatBubbles::Chat() const
{
	return &GameClient()->m_Chat;
}

float CChatBubbles::BubbleRounding() const
{
	if(g_Config.m_BcChatBubbleRounding > 0)
		return (float)g_Config.m_BcChatBubbleRounding;
	return g_Config.m_BcChatBubbleSize / 4.5f;
}

bool CChatBubbles::LineHighlighted(int ClientId, const char *pLine) const
{
	bool Highlighted = false;
	if(Client()->State() != IClient::STATE_DEMOPLAYBACK)
	{
		if(ClientId >= 0 && ClientId != GameClient()->m_aLocalIds[0] && ClientId != GameClient()->m_aLocalIds[1])
		{
			for(int LocalId : GameClient()->m_aLocalIds)
				Highlighted |= LocalId >= 0 && Chat()->LineShouldHighlight(pLine, GameClient()->m_aClients[LocalId].m_aName);
		}
	}
	else if(GameClient()->m_Snap.m_LocalClientId >= 0)
	{
		Highlighted |= Chat()->LineShouldHighlight(pLine, GameClient()->m_aClients[GameClient()->m_Snap.m_LocalClientId].m_aName);
	}
	return Highlighted;
}

float CChatBubbles::GetOffset(int ClientId) const
{
	float Offset = GameClient()->m_NamePlates.GetNamePlateOffset(ClientId) + BcChatBubbleNameplateOffset;
	if(Offset < BcChatBubbleCharacterMinOffset)
		Offset = BcChatBubbleCharacterMinOffset;
	return Offset;
}

void CChatBubbles::DeleteInputPreview()
{
	if(m_InputTextContainer.Valid())
		TextRender()->DeleteTextContainer(m_InputTextContainer);
	m_aInputText[0] = '\0';
	m_InputFontSize = 0;
	m_InputTextW = 0.0f;
	m_InputTextH = 0.0f;
	m_InputBubbleHeight = 0.0f;
}

bool CChatBubbles::EnsureInputPreview(const char *pText, int FontSize)
{
	if(m_InputTextContainer.Valid() && m_InputFontSize == FontSize && str_comp(m_aInputText, pText) == 0)
		return true;

	CTextCursor Cursor;
	Cursor.SetPosition(vec2(0, 0));
	Cursor.m_FontSize = FontSize;
	Cursor.m_Flags = TEXTFLAG_RENDER;
	Cursor.m_LineWidth = 500.0f - FontSize * 2.0f;

	const CScreenRect ScreenRect = Graphics()->GetScreen();
	Graphics()->MapScreenToInterface(GameClient()->m_Camera.m_Center.x, GameClient()->m_Camera.m_Center.y);
	if(m_InputTextContainer.Valid())
		TextRender()->RecreateTextContainerSoft(m_InputTextContainer, &Cursor, pText);
	else
		TextRender()->CreateTextContainer(m_InputTextContainer, &Cursor, pText);
	Graphics()->MapScreen(ScreenRect);

	if(!m_InputTextContainer.Valid())
	{
		m_aInputText[0] = '\0';
		m_InputFontSize = 0;
		m_InputTextW = 0.0f;
		m_InputTextH = 0.0f;
		return false;
	}

	const STextBoundingBox BoundingBox = TextRender()->GetBoundingBoxTextContainer(m_InputTextContainer);
	m_InputTextW = BoundingBox.m_W;
	m_InputTextH = BoundingBox.m_H;
	str_copy(m_aInputText, pText, sizeof(m_aInputText));
	m_InputFontSize = FontSize;
	return true;
}

void CChatBubbles::ReleaseUnvisitedInputPreview()
{
	if(!m_InputTextContainer.Valid() && m_InputBubbleHeight <= 0.0f)
		return;

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	DeleteInputPreview();
	if(LocalId >= 0 && LocalId < MAX_CLIENTS)
		UpdateBubbleOffsets(LocalId);
}

void CChatBubbles::EnsureBubbleText(CBcChatBubble &Bubble, int FontSize)
{
	if(Bubble.m_TextContainerIndex.Valid() && Bubble.m_FontSize == FontSize)
		return;

	if(Bubble.m_TextContainerIndex.Valid())
		TextRender()->DeleteTextContainer(Bubble.m_TextContainerIndex);

	CTextCursor Cursor;
	Cursor.SetPosition(vec2(0, 0));
	Cursor.m_FontSize = FontSize;
	Cursor.m_Flags = TEXTFLAG_RENDER;
	Cursor.m_LineWidth = 500.0f - FontSize * 2.0f;
	if(Bubble.m_aText[0] != '\0')
		TextRender()->CreateOrAppendTextContainer(Bubble.m_TextContainerIndex, &Cursor, Bubble.m_aText);
	Bubble.m_FontSize = FontSize;
}

void CChatBubbles::UpdateBubbleOffsets(int ClientId)
{
	float Offset = 0.0f;
	if(ClientId == GameClient()->m_Snap.m_LocalClientId && m_InputBubbleHeight > 0.0f)
		Offset += m_InputBubbleHeight + BcChatBubbleMarginBetween;

	const int FontSize = g_Config.m_BcChatBubbleSize;
	for(CBcChatBubble &Bubble : m_aChatBubbles[ClientId])
	{
		EnsureBubbleText(Bubble, FontSize);

		float TextH = 0.0f;
		if(Bubble.m_TextContainerIndex.Valid())
			TextH = TextRender()->GetBoundingBoxTextContainer(Bubble.m_TextContainerIndex).m_H;
		Bubble.m_TargetOffsetY = Offset;
		Offset += TextH + FontSize + BcChatBubbleMarginBetween;
	}
}

void CChatBubbles::AddChatMessage(int ClientId, int Team, const char *pText)
{
	if(GameClient()->m_SuppressEvents)
		return;
	if(!g_Config.m_BcChatBubbles)
		return;
	if(Client()->State() == IClient::STATE_DEMOPLAYBACK && !g_Config.m_BcChatBubblesDemo)
		return;
	if(ClientId < 0 || ClientId >= MAX_CLIENTS || !pText)
		return;
	if(*pText == 0)
		return;
	if(GameClient()->m_aClients[ClientId].m_aName[0] == '\0')
		return;
	if(GameClient()->m_aClients[ClientId].m_ChatIgnore)
		return;
	if(GameClient()->m_Snap.m_LocalClientId != ClientId)
	{
		if(g_Config.m_ClShowChatFriends && !GameClient()->m_aClients[ClientId].m_Friend)
			return;
		if(g_Config.m_ClShowChatTeamMembersOnly && GameClient()->IsOtherTeam(ClientId) && GameClient()->m_Teams.Team(GameClient()->m_Snap.m_LocalClientId) != TEAM_FLOCK)
			return;
		if(GameClient()->m_aClients[ClientId].m_Foe)
			return;
	}
	// TClient: regex chat ignore applies to the bubbles too
	if(ClientId != GameClient()->m_aLocalIds[0] && ClientId != GameClient()->m_aLocalIds[1])
	{
		auto &Re = GameClient()->m_TClient.m_RegexChatIgnore;
		if(Re.error().empty() && Re.test(pText))
			return;
	}

	const bool Highlighted = LineHighlighted(ClientId, pText);
	if(g_Config.m_BcChatOnlyTagsAndWhispers && !Highlighted && Team < 2)
		return;

	ColorRGBA Color = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);
	if(Highlighted)
		Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageHighlightColor));
	else if(Team == 1)
		Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageTeamColor));
	else if(Team == TEAM_WHISPER_RECV)
		Color = ColorRGBA(1.0f, 0.5f, 0.5f, 1.0f);
	else if(Team == TEAM_WHISPER_SEND)
	{
		// the message is shown above the sender, which is us
		Color = ColorRGBA(0.7f, 0.7f, 1.0f, 1.0f);
		ClientId = GameClient()->m_Snap.m_LocalClientId;
		if(ClientId < 0 || ClientId >= MAX_CLIENTS)
			return;
	}
	else
		Color = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_ClMessageColor));

	if(!g_Config.m_BcChatBubblesSelf && ClientId == GameClient()->m_Snap.m_LocalClientId)
		return;

	const CScreenRect ScreenRect = Graphics()->GetScreen();
	Graphics()->MapScreenToInterface(GameClient()->m_Camera.m_Center.x, GameClient()->m_Camera.m_Center.y);

	// the text container is created by UpdateBubbleOffsets (font size 0 = not created yet)
	m_aChatBubbles[ClientId].insert(m_aChatBubbles[ClientId].begin(), CBcChatBubble(pText, 0, time_get(), Color));
	UpdateBubbleOffsets(ClientId);
	Graphics()->MapScreen(ScreenRect);
}

void CChatBubbles::RenderCurInput(float Y)
{
	m_InputPreviewVisited = true;

	const int LocalId = GameClient()->m_Snap.m_LocalClientId;
	const bool LocalOk = LocalId >= 0 && LocalId < MAX_CLIENTS;
	if(!Chat()->IsActive() || !LocalOk)
	{
		if(m_InputTextContainer.Valid() || m_InputBubbleHeight > 0.0f)
		{
			DeleteInputPreview();
			if(LocalOk)
				UpdateBubbleOffsets(LocalId);
		}
		return;
	}

	const char *pText = Chat()->m_Input.GetString();
	if(!pText || pText[0] == '\0')
	{
		if(m_InputTextContainer.Valid() || m_InputBubbleHeight > 0.0f)
		{
			DeleteInputPreview();
			UpdateBubbleOffsets(LocalId);
		}
		return;
	}

	const int FontSize = g_Config.m_BcChatBubbleSize;
	if(!EnsureInputPreview(pText, FontSize))
	{
		if(m_InputBubbleHeight > 0.0f)
		{
			m_InputBubbleHeight = 0.0f;
			UpdateBubbleOffsets(LocalId);
		}
		return;
	}

	vec2 Position = GameClient()->m_aClients[LocalId].m_RenderPos;
	Position.x -= m_InputTextW / 2.0f + FontSize / 15.0f;
	const float InputBubbleHeight = m_InputTextH + FontSize;
	const float TargetY = Y - InputBubbleHeight;
	const float Rounding = BubbleRounding();

	ColorRGBA BgColor(0.0f, 0.0f, 0.0f, 0.15f);
	ColorRGBA TextColor(1.0f, 1.0f, 1.0f, 0.75f);
	ColorRGBA OutlineColor(0.0f, 0.0f, 0.0f, 0.25f);
	if(g_Config.m_BcChatBubbleCustomColors)
	{
		BgColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_BcChatBubbleBgColor, true)).WithAlpha(0.15f);
		TextColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_BcChatBubbleTextColor, true)).WithAlpha(0.75f);
		OutlineColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_BcChatBubbleOutlineColor, true)).WithAlpha(0.25f);
	}

	Graphics()->DrawRect(Position.x - FontSize / 2.0f, TargetY - FontSize / 2.0f,
		m_InputTextW + FontSize * 1.20f, m_InputTextH + FontSize,
		BgColor, IGraphics::CORNER_ALL, Rounding);

	TextRender()->RenderTextContainer(m_InputTextContainer, TextColor, OutlineColor, Position.x, TargetY);
	if(m_InputBubbleHeight != InputBubbleHeight)
	{
		m_InputBubbleHeight = InputBubbleHeight;
		UpdateBubbleOffsets(LocalId);
	}
}

void CChatBubbles::ExpireBubbles(int ClientId)
{
	const float ShowTime = g_Config.m_BcChatBubbleShowTime / 100.0f;
	bool RemovedAny = false;
	for(auto It = m_aChatBubbles[ClientId].begin(); It != m_aChatBubbles[ClientId].end();)
	{
		CBcChatBubble &Bubble = *It;
		if(Bubble.m_Time + time_freq() * ShowTime < time_get())
		{
			if(Bubble.m_TextContainerIndex.Valid())
				TextRender()->DeleteTextContainer(Bubble.m_TextContainerIndex);
			It = m_aChatBubbles[ClientId].erase(It);
			RemovedAny = true;
			continue;
		}
		++It;
	}

	if(RemovedAny)
		UpdateBubbleOffsets(ClientId);
}

void CChatBubbles::RenderChatBubbles(int ClientId)
{
	if(!GameClient()->m_Snap.m_aCharacters[ClientId].m_Active)
		return;
	if(!g_Config.m_BcChatBubblesSelf && ClientId == GameClient()->m_Snap.m_LocalClientId)
		return;
	if(Client()->State() == IClient::STATE_DEMOPLAYBACK && !g_Config.m_BcChatBubblesDemo)
		return;

	const int FontSize = g_Config.m_BcChatBubbleSize;
	const vec2 TeePos = GameClient()->m_aClients[ClientId].m_RenderPos;
	if(!GameClient()->m_Optimizer.AllowRenderPos(TeePos))
		return;

	const vec2 Position = TeePos;
	const float BaseY = Position.y - GetOffset(ClientId) - BcChatBubbleNameplateOffset;

	if(ClientId == GameClient()->m_Snap.m_LocalClientId)
		RenderCurInput(BaseY);

	const float Rounding = BubbleRounding();
	for(CBcChatBubble &Bubble : m_aChatBubbles[ClientId])
	{
		float Alpha = 1.0f;
		if(GameClient()->IsOtherTeam(ClientId))
			Alpha = g_Config.m_ClShowOthersAlpha / 100.0f;
		Alpha *= GetAlpha(Bubble.m_Time);
		if(Alpha <= 0.01f)
			continue;

		if(g_Config.m_BcChatBubbleAnimation)
		{
			const float Factor = std::clamp(Client()->RenderFrameTime() * 10.0f, 0.0f, 1.0f);
			Bubble.m_OffsetY += (Bubble.m_TargetOffsetY - Bubble.m_OffsetY) * Factor;
		}
		else
			Bubble.m_OffsetY = Bubble.m_TargetOffsetY;

		EnsureBubbleText(Bubble, FontSize);

		ColorRGBA BgColor(0.0f, 0.0f, 0.0f, 0.25f * Alpha);
		ColorRGBA TextColor = Bubble.m_Color.WithAlpha(Alpha);
		ColorRGBA OutlineColor(0.0f, 0.0f, 0.0f, 0.5f * Alpha);
		if(g_Config.m_BcChatBubbleCustomColors)
		{
			BgColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_BcChatBubbleBgColor, true)).WithMultipliedAlpha(Alpha);
			TextColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_BcChatBubbleTextColor, true)).WithMultipliedAlpha(Alpha);
			OutlineColor = color_cast<ColorRGBA>(ColorHSLA(g_Config.m_BcChatBubbleOutlineColor, true)).WithMultipliedAlpha(Alpha);
		}

		if(Bubble.m_TextContainerIndex.Valid())
		{
			const STextBoundingBox BoundingBox = TextRender()->GetBoundingBoxTextContainer(Bubble.m_TextContainerIndex);
			const float TextW = BoundingBox.m_W;
			const float TextH = BoundingBox.m_H;
			const float X = Position.x - (TextW / 2.0f + FontSize / 15.0f);
			const float Y = BaseY - Bubble.m_OffsetY - TextH - FontSize;

			Graphics()->DrawRect(X - FontSize / 2.0f, Y - FontSize / 2.0f,
				TextW + FontSize * 1.20f, TextH + FontSize,
				BgColor, IGraphics::CORNER_ALL, Rounding);

			if(TextW > 0.0f)
				TextRender()->RenderTextContainer(Bubble.m_TextContainerIndex, TextColor, OutlineColor, X, Y);
		}
	}
}

float CChatBubbles::GetAlpha(int64_t Time) const
{
	const float FadeOutTime = g_Config.m_BcChatBubbleFadeOut / 100.0f;
	const float FadeInTime = g_Config.m_BcChatBubbleFadeIn / 100.0f;
	const float ShowTime = g_Config.m_BcChatBubbleShowTime / 100.0f;

	const int64_t Now = time_get();
	const float LineAge = (Now - Time) / (float)time_freq();
	if(LineAge < FadeInTime)
		return std::clamp(LineAge / FadeInTime, 0.0f, 1.0f);

	const float FadeOutProgress = (LineAge - (ShowTime - FadeOutTime)) / FadeOutTime;
	return std::clamp(1.0f - FadeOutProgress, 0.0f, 1.0f);
}

void CChatBubbles::OnRender()
{
	if(m_UseChatBubbles != g_Config.m_BcChatBubbles)
	{
		m_UseChatBubbles = g_Config.m_BcChatBubbles;
		Reset();
	}

	if(!g_Config.m_BcChatBubbles)
		return;
	if(Client()->State() != IClient::STATE_ONLINE && Client()->State() != IClient::STATE_DEMOPLAYBACK)
	{
		ReleaseUnvisitedInputPreview();
		return;
	}

	m_InputPreviewVisited = false;
	if(g_Config.m_ClFocusMode && g_Config.m_ClFocusModeHideChat) // Freedom
	{
		for(int ClientId = 0; ClientId < MAX_CLIENTS; ++ClientId)
			ExpireBubbles(ClientId);
		ReleaseUnvisitedInputPreview();
		return;
	}

	const CScreenRect ScreenRect = Graphics()->GetScreen();

	const CScreenRect WorldScreen = Graphics()->MapScreenToWorld(
		GameClient()->m_Camera.m_Center.x, GameClient()->m_Camera.m_Center.y,
		100.0f, 100.0f, 100.0f, 0, 0,
		Graphics()->ScreenAspect(), GameClient()->m_Camera.m_Zoom);
	Graphics()->MapScreen(WorldScreen);

	for(int ClientId = 0; ClientId < MAX_CLIENTS; ++ClientId)
	{
		ExpireBubbles(ClientId);

		if(!GameClient()->m_Snap.m_apPlayerInfos[ClientId])
			continue;
		const CGameClient::CClientData &ClientData = GameClient()->m_aClients[ClientId];
		if(!ClientData.m_Active || !ClientData.m_RenderInfo.Valid())
			continue;
		RenderChatBubbles(ClientId);
	}

	if(!m_InputPreviewVisited)
		ReleaseUnvisitedInputPreview();

	Graphics()->MapScreen(ScreenRect);
}

void CChatBubbles::Reset()
{
	DeleteInputPreview();
	for(auto &vBubbles : m_aChatBubbles)
	{
		for(CBcChatBubble &Bubble : vBubbles)
		{
			if(Bubble.m_TextContainerIndex.Valid())
				TextRender()->DeleteTextContainer(Bubble.m_TextContainerIndex);
		}
		vBubbles.clear();
	}
}

void CChatBubbles::OnStateChange(int NewState, int OldState)
{
	(void)NewState;
	if(OldState <= IClient::STATE_CONNECTING)
		Reset();
}

void CChatBubbles::OnWindowResize()
{
	Reset();
}

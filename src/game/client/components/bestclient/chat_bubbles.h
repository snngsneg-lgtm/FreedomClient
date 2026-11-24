/* Copyright © 2026 BestProject Team */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_CHAT_BUBBLES_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_CHAT_BUBBLES_H

#include <base/color.h>
#include <base/str.h>

#include <engine/shared/protocol.h>
#include <engine/textrender.h>

#include <game/client/component.h>

#include <cstdint>
#include <vector>

class CChat;

constexpr float BcChatBubbleNameplateOffset = 10.0f;
constexpr float BcChatBubbleCharacterMinOffset = 40.0f;
constexpr float BcChatBubbleMarginBetween = 1.0f;

struct CBcChatBubble
{
	char m_aText[MAX_CHAT_LENGTH] = "";
	int64_t m_Time = 0;
	ColorRGBA m_Color = ColorRGBA(1.0f, 1.0f, 1.0f, 1.0f);

	STextContainerIndex m_TextContainerIndex;
	int m_FontSize = 0;
	float m_OffsetY = 0.0f;
	float m_TargetOffsetY = 0.0f;

	CBcChatBubble(const char *pText, int FontSize, int64_t Time, ColorRGBA Color)
	{
		str_copy(m_aText, pText, sizeof(m_aText));
		m_FontSize = FontSize;
		m_Time = Time;
		m_Color = Color;
	}
};

class CChatBubbles : public CComponent
{
	CChat *Chat() const;

	std::vector<CBcChatBubble> m_aChatBubbles[MAX_CLIENTS];

	void RenderCurInput(float Y);
	void RenderChatBubbles(int ClientId);
	void ExpireBubbles(int ClientId);

	float GetOffset(int ClientId) const;
	float GetAlpha(int64_t Time) const;

	void EnsureBubbleText(CBcChatBubble &Bubble, int FontSize);
	void UpdateBubbleOffsets(int ClientId);

	void DeleteInputPreview();
	bool EnsureInputPreview(const char *pText, int FontSize);
	void ReleaseUnvisitedInputPreview();

	void Reset();
	int m_UseChatBubbles = 0;
	bool m_InputPreviewVisited = false;
	STextContainerIndex m_InputTextContainer;
	char m_aInputText[MAX_CHAT_LENGTH] = "";
	int m_InputFontSize = 0;
	float m_InputTextW = 0.0f;
	float m_InputTextH = 0.0f;
	float m_InputBubbleHeight = 0.0f;

	bool LineHighlighted(int ClientId, const char *pLine) const;
	float BubbleRounding() const;

public:
	int Sizeof() const override { return sizeof(*this); }
	void OnRender() override;
	void OnStateChange(int NewState, int OldState) override;
	void OnWindowResize() override;

	// called by CChat when a chat message from the server arrives
	void AddChatMessage(int ClientId, int Team, const char *pText);
};

#endif

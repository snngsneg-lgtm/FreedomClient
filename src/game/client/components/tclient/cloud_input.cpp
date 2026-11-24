/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
// Meow mode is ported from MeowClient Next (Author: hoshiro, (c) 2026)
#include "cloud_input.h"

#include "inputs.h"

#include <engine/shared/config.h>

#include <game/client/components/controls.h>
#include <game/client/gameclient.h>

#include <cmath>

void CCloudInput::Reset()
{
	for(auto &Input : m_aInput)
		Input = {};
}

int CCloudInput::Mode() const
{
	return g_Config.m_TcFastInputMode;
}

bool CCloudInput::IsMeowMode() const
{
	return Mode() == TC_INPUT_MODE_MEOW;
}

bool CCloudInput::IsActive() const
{
	if(!g_Config.m_TcFastInput)
		return false;
	if(Mode() != TC_INPUT_MODE_CLOUD && Mode() != TC_INPUT_MODE_MEOW)
		return false;
	return Amount() > 0.0f;
}

float CCloudInput::Amount() const
{
	if(IsMeowMode())
		return g_Config.m_TcMeowInputAmount / 100.0f;
	return g_Config.m_TcCloudInputAmount / 100.0f;
}

bool CCloudInput::OthersConfig() const
{
	if(IsMeowMode())
		return g_Config.m_TcMeowInputOthers != 0;
	return g_Config.m_TcCloudInputOthers != 0;
}

bool CCloudInput::OthersEnabled(const CGameClient &GameClient) const
{
	if(!OthersConfig())
		return false;
	// Cloud input needs pre-inputs of the other players, Meow doesn't
	if(Mode() == TC_INPUT_MODE_CLOUD)
		return GameClient.m_ReceivedPreInput;
	return true;
}

int CCloudInput::SelfTickOffset() const
{
	if(Amount() <= 0.0f)
		return 0;
	return (int)std::ceil(Amount());
}

int CCloudInput::OthersTickOffset() const
{
	return OthersConfig() && Amount() > 0.0f ? 1 : 0;
}

CNetObj_PlayerInput &CCloudInput::Input(int Dummy)
{
	return m_aInput[Dummy];
}

const CNetObj_PlayerInput &CCloudInput::Input(int Dummy) const
{
	return m_aInput[Dummy];
}

bool CCloudInput::CheckNewInput(const CControls &Controls)
{
	bool NewInput[NUM_DUMMIES] = {};
	for(int Dummy = 0; Dummy < NUM_DUMMIES; Dummy++)
	{
		CNetObj_PlayerInput NextInput = Controls.m_aInputData[Dummy];
		if(Dummy == g_Config.m_ClDummy)
			NextInput.m_Direction = Controls.MovementDirection(Dummy, false);

		if(m_aInput[Dummy].m_Direction != NextInput.m_Direction ||
			m_aInput[Dummy].m_Hook != NextInput.m_Hook ||
			m_aInput[Dummy].m_Fire != NextInput.m_Fire ||
			m_aInput[Dummy].m_Jump != NextInput.m_Jump ||
			m_aInput[Dummy].m_NextWeapon != NextInput.m_NextWeapon ||
			m_aInput[Dummy].m_PrevWeapon != NextInput.m_PrevWeapon ||
			m_aInput[Dummy].m_WantedWeapon != NextInput.m_WantedWeapon)
			NewInput[Dummy] = true;

		if(Dummy == g_Config.m_ClDummy && g_Config.m_ClSubTickAiming)
		{
			NextInput.m_TargetX = (int)Controls.m_aMousePos[Dummy].x;
			NextInput.m_TargetY = (int)Controls.m_aMousePos[Dummy].y;
		}

		m_aInput[Dummy] = NextInput;
	}

	return NewInput[0] || NewInput[1];
}

void CCloudInput::ApplyOffset(const CGameClient &GameClient, int ClientId, int &Tick, float &Intra) const
{
	if(!IsActive())
		return;
	const bool IsLocal = GameClient.IsFastInputLocalClient(ClientId);
	if(!IsLocal && !OthersEnabled(GameClient))
		return;

	// MeowClient applies the full amount to other tees too
	const float Offset = (IsLocal || IsMeowMode()) ? Amount() : (float)OthersTickOffset();
	if(Offset <= 0.0f)
		return;

	const float TotalSmoothTick = (Tick - 1) + Intra + Offset;
	Tick = (int)TotalSmoothTick + 1;
	Intra = TotalSmoothTick - (int)TotalSmoothTick;
	if(Intra < 0.0f && Tick > 0)
	{
		Tick -= 1;
		Intra += 1.0f;
	}
}

bool CCloudInput::TryGetPredPos(const CGameClient &GameClient, int ClientId, int Tick, float Intra, vec2 &OutPos) const
{
	if(!IsActive() || Tick <= 0)
		return false;

	const bool IsLocal = GameClient.IsFastInputLocalClient(ClientId);
	if(Mode() == TC_INPUT_MODE_CLOUD && !IsLocal && !OthersEnabled(GameClient))
		return false;

	const int TickOffset = (IsLocal || IsMeowMode()) ? SelfTickOffset() : OthersTickOffset();
	const int MaxTick = GameClient.Client()->PredGameTick(g_Config.m_ClDummy) + TickOffset;
	if(Tick > MaxTick ||
		GameClient.m_aClients[ClientId].m_aPredTick[(Tick - 1) % 200] != Tick - 1 ||
		GameClient.m_aClients[ClientId].m_aPredTick[Tick % 200] != Tick)
		return false;

	OutPos = mix(GameClient.m_aClients[ClientId].m_aPredPos[(Tick - 1) % 200], GameClient.m_aClients[ClientId].m_aPredPos[Tick % 200], Intra);
	return true;
}

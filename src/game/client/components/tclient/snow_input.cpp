/**
 * Snow fast input mode.
 * Ported from MeowClient Next (Author: hoshiro, Copyright (c) 2026).
 */
#include "snow_input.h"

#include "inputs.h"

#include <base/math.h>

#include <engine/shared/config.h>

#include <game/client/components/controls.h>
#include <game/client/gameclient.h>
#include <game/gamecore.h>

#include <algorithm>
#include <cmath>

bool CSnowInput::IsActive() const
{
	return g_Config.m_TcFastInput && g_Config.m_TcFastInputMode == TC_INPUT_MODE_SNOW && Amount() > 0.0f;
}

float CSnowInput::Amount() const
{
	return g_Config.m_TcSnowInputAmount / 100.0f;
}

bool CSnowInput::Others() const
{
	return IsActive() && g_Config.m_TcSnowInputOthers != 0;
}

CNetObj_PlayerInput &CSnowInput::Input(int Dummy)
{
	return m_aInput[Dummy];
}

const CNetObj_PlayerInput &CSnowInput::Input(int Dummy) const
{
	return m_aInput[Dummy];
}

bool CSnowInput::CheckNewInput(const CControls &Controls)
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

		// Keep the aim that was used when hook/fire was pressed until that input is sent,
		// so the first hook/fire tick is not mispredicted
		bool SetMousePos = false;
		if(Dummy == g_Config.m_ClDummy)
		{
			if(g_Config.m_ClSubTickAiming)
				SetMousePos = true;
			if(m_aInput[Dummy].m_Hook == 0 && NextInput.m_Hook == 1)
			{
				m_HookAction = true;
				SetMousePos = true;
			}
			if(m_aInput[Dummy].m_Fire != NextInput.m_Fire && NextInput.m_Fire % 2 == 1)
			{
				m_FireAction = true;
				SetMousePos = true;
			}
			if(!m_HookAction && !m_FireAction)
				SetMousePos = true;
		}

		if(SetMousePos)
		{
			NextInput.m_TargetX = (int)Controls.m_aMousePos[Dummy].x;
			NextInput.m_TargetY = (int)Controls.m_aMousePos[Dummy].y;
		}
		else
		{
			NextInput.m_TargetX = m_aInput[Dummy].m_TargetX;
			NextInput.m_TargetY = m_aInput[Dummy].m_TargetY;
		}

		m_aInput[Dummy] = NextInput;
	}

	return NewInput[0] || NewInput[1];
}

void CSnowInput::ResetActions()
{
	m_HookAction = false;
	m_FireAction = false;
}

int CSnowInput::PredictionTickOffset() const
{
	if(Amount() <= 0.0f)
		return 0;
	return (int)std::ceil(Amount());
}

bool CSnowInput::IsHookClient(const CGameClient &GameClient, int ClientId) const
{
	if(!IsActive() || ClientId < 0 || ClientId >= MAX_CLIENTS || !GameClient.m_Snap.m_aCharacters[ClientId].m_Active)
		return false;

	const auto HasCoreHookInteraction = [](const CCharacterCore &Core) {
		return Core.m_HookState != HOOK_IDLE && Core.m_HookState != HOOK_RETRACTED;
	};
	const auto HasSnapHookInteraction = [](const CNetObj_Character &Char) {
		return Char.m_HookState != HOOK_IDLE && Char.m_HookState != HOOK_RETRACTED;
	};

	if(HasCoreHookInteraction(GameClient.m_aClients[ClientId].m_Predicted) ||
		HasCoreHookInteraction(GameClient.m_aClients[ClientId].m_PrevPredicted) ||
		HasSnapHookInteraction(GameClient.m_Snap.m_aCharacters[ClientId].m_Cur) ||
		HasSnapHookInteraction(GameClient.m_Snap.m_aCharacters[ClientId].m_Prev) ||
		GameClient.m_aClients[ClientId].m_Predicted.HookedPlayer() >= 0 ||
		GameClient.m_aClients[ClientId].m_PrevPredicted.HookedPlayer() >= 0 ||
		GameClient.m_Snap.m_aCharacters[ClientId].m_Cur.m_HookedPlayer >= 0 ||
		GameClient.m_Snap.m_aCharacters[ClientId].m_Prev.m_HookedPlayer >= 0)
		return true;

	for(int i = 0; i < MAX_CLIENTS; i++)
	{
		if(i == ClientId || !GameClient.m_Snap.m_aCharacters[i].m_Active)
			continue;

		if(GameClient.m_aClients[i].m_Predicted.HookedPlayer() == ClientId ||
			GameClient.m_aClients[i].m_PrevPredicted.HookedPlayer() == ClientId ||
			GameClient.m_Snap.m_aCharacters[i].m_Cur.m_HookedPlayer == ClientId ||
			GameClient.m_Snap.m_aCharacters[i].m_Prev.m_HookedPlayer == ClientId)
			return true;
	}

	return false;
}

bool CSnowInput::UseHookLogic(const CGameClient &GameClient) const
{
	if(!IsActive())
		return false;
	if(IsHookClient(GameClient, GameClient.m_Snap.m_LocalClientId))
		return true;
	if(GameClient.PredictDummy())
		return IsHookClient(GameClient, GameClient.m_aLocalIds[!g_Config.m_ClDummy]);
	return false;
}

bool CSnowInput::IsHookLinkedClient(const CGameClient &GameClient, int ClientId) const
{
	if(!UseHookLogic(GameClient) || ClientId < 0 || ClientId >= MAX_CLIENTS || !GameClient.m_Snap.m_aCharacters[ClientId].m_Active)
		return false;
	if(GameClient.IsFastInputLocalClient(ClientId))
		return true;

	const auto HooksPlayer = [&](int From, int To) {
		if(From < 0 || From >= MAX_CLIENTS || To < 0 || To >= MAX_CLIENTS || !GameClient.m_Snap.m_aCharacters[From].m_Active)
			return false;

		return GameClient.m_aClients[From].m_Predicted.HookedPlayer() == To ||
		       GameClient.m_aClients[From].m_PrevPredicted.HookedPlayer() == To ||
		       GameClient.m_Snap.m_aCharacters[From].m_Cur.m_HookedPlayer == To ||
		       GameClient.m_Snap.m_aCharacters[From].m_Prev.m_HookedPlayer == To;
	};

	const int aLocalIds[] = {GameClient.m_Snap.m_LocalClientId, GameClient.PredictDummy() ? GameClient.m_aLocalIds[!g_Config.m_ClDummy] : -1};
	return std::any_of(std::begin(aLocalIds), std::end(aLocalIds), [&](int LocalId) {
		return LocalId >= 0 && LocalId < MAX_CLIENTS && GameClient.m_Snap.m_aCharacters[LocalId].m_Active &&
		       (HooksPlayer(LocalId, ClientId) || HooksPlayer(ClientId, LocalId));
	});
}

int CSnowInput::HookAmountMs() const
{
	if(g_Config.m_TcSnowInputHookAmountEnabled)
		return g_Config.m_TcSnowInputHookAmount;
	return (g_Config.m_TcSnowInputAmount + 2) / 5;
}

int CSnowInput::HookTickOffset() const
{
	return (HookAmountMs() + 19) / 20;
}

int CSnowInput::SelfTickOffset(const CGameClient &GameClient) const
{
	if(!IsActive())
		return 0;
	return UseHookLogic(GameClient) ? HookTickOffset() : PredictionTickOffset();
}

void CSnowInput::ApplyOffset(float OffsetTicks, int &Tick, float &Intra) const
{
	if(OffsetTicks <= 0.0f)
		return;

	const int WholeTicks = (int)OffsetTicks;
	const float OffsetIntra = OffsetTicks - WholeTicks;
	const float CombinedIntra = Intra + OffsetIntra;
	const int CarryOverTicks = (int)CombinedIntra;

	Tick += WholeTicks + CarryOverTicks;
	Intra = CombinedIntra - CarryOverTicks;
}

void CSnowInput::ApplyHookOffset(int &Tick, float &Intra) const
{
	const int FastInputAmount = HookAmountMs();
	const float FastInputIntra = (FastInputAmount % 20) / 20.0f;
	int FastInputTicks = FastInputAmount / 20;

	const float CombinedIntra = Intra + FastInputIntra;
	float IntraRemainder = 0.0f;
	const float FinalIntra = std::modf(CombinedIntra, &IntraRemainder);
	const int CarryOverTicks = static_cast<int>(IntraRemainder);

	FastInputTicks += CarryOverTicks;
	Tick += FastInputTicks;
	Intra = FinalIntra;
}

bool CSnowInput::ApplyClientOffset(const CGameClient &GameClient, int ClientId, int &Tick, float &Intra) const
{
	const bool HookLogic = UseHookLogic(GameClient);
	if(HookLogic && (IsHookLinkedClient(GameClient, ClientId) || Others()))
		ApplyHookOffset(Tick, Intra);
	else if(GameClient.IsFastInputLocalClient(ClientId))
		ApplyOffset(Amount(), Tick, Intra);
	else if(Others())
		Tick += HookLogic ? HookTickOffset() : PredictionTickOffset();
	else
		return false;
	return true;
}

bool CSnowInput::TryGetPredPos(const CGameClient &GameClient, int ClientId, int Tick, float Intra, int MaxTick, vec2 &OutPos) const
{
	if(!IsActive() || Tick <= 0)
		return false;
	if(GameClient.m_aClients[ClientId].m_aPredTick[(Tick - 1) % 200] < GameClient.Client()->PrevGameTick(g_Config.m_ClDummy) ||
		GameClient.m_aClients[ClientId].m_aPredTick[Tick % 200] > MaxTick)
		return false;

	OutPos = mix(GameClient.m_aClients[ClientId].m_aPredPos[(Tick - 1) % 200], GameClient.m_aClients[ClientId].m_aPredPos[Tick % 200], Intra);
	return true;
}

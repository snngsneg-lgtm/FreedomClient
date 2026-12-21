/* Copyright © 2026 BestProject Team */
#ifndef GAME_CLIENT_COMPONENTS_BESTCLIENT_ROLLBACK_DEMO_H
#define GAME_CLIENT_COMPONENTS_BESTCLIENT_ROLLBACK_DEMO_H

#include <engine/console.h>

#include <game/client/component.h>

// Rollback (from BestClient): while cl_replays is on the client keeps recording the game; fc_save_rollback
// (a key, like the clip key of Medal) saves the last cl_replay_length seconds as a demo in
// demos/replays/rollback. Freedom: the own command name, the folder, a message when it is saved.
class CRollbackDemo : public CComponent
{
	static void ConSaveRollback(IConsole::IResult *pResult, void *pUserData);

public:
	int Sizeof() const override { return sizeof(*this); }

	void OnConsoleInit() override;
	void SaveRollback();

	static constexpr const char *FOLDER = "demos/replays/rollback";
};

#endif // GAME_CLIENT_COMPONENTS_BESTCLIENT_ROLLBACK_DEMO_H

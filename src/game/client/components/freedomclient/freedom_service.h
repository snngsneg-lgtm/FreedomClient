#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_FREEDOM_SERVICE_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_FREEDOM_SERVICE_H

#include <engine/shared/protocol.h>

#include <game/client/component.h>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class IHttpRequest;

// Freedom: the Freedom Client service (fc_service_url, a Cloudflare Worker, see other/freedom-service).
// - Presence: while you play, the client tells the service the server, your names and your title
//   (from your run statistics) every 90 s (fc_presence), and gets the titles of the Freedom Client
//   players on the same server back; they are shown above the players (fc_titles).
// - Eyes presets are shared under 8 character codes (see CMenus' eyes presets).
class CFreedomService : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnUpdate() override;
	void OnShutdown() override;
	void OnStateChange(int NewState, int OldState) override;

	bool Enabled() const;
	// a service url like "https://x.workers.dev" + pPath
	bool Url(const char *pPath, char *pBuf, int BufSize) const;

	// the title of a player on the current server (CRunStats titles), -1 when unknown
	int TitleOf(int ClientId) const;

	// the account on the site this client counts for (from the last heartbeat), "" when none
	const char *AccountNick() const { return m_aAccount; }
	// a heartbeat was answered since the start (so AccountNick() is known)
	bool AccountKnown() const { return m_AccountKnown; }

private:
	char m_aSessionId[24] = "";
	std::shared_ptr<IHttpRequest> m_pHeartbeat;
	std::shared_ptr<IHttpRequest> m_pLeave;
	int64_t m_LastHeartbeat = 0;
	int64_t m_LastLook = 0;
	std::string m_HeartbeatServer;
	std::string m_HeartbeatNames;
	int m_HeartbeatTitle = -1;
	std::string m_HeartbeatKey;
	bool m_Joined = false;
	char m_aAccount[32] = "";
	bool m_AccountKnown = false;

	std::unordered_map<std::string, int> m_Titles; // name -> title of the Freedom players here

	void SendHeartbeat(const char *pServer, const std::vector<std::string> &vNames, int Title);
	void SendLeave();
	void CurrentNames(std::vector<std::string> &vNames) const;
};

#endif

#include "freedom_service.h"

#include <base/net.h>
#include <base/secure.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/http.h>
#include <engine/shared/config.h>
#include <engine/shared/json.h>
#include <engine/shared/jsonwriter.h>

#include <game/client/gameclient.h>
#include <game/version.h>

#include <algorithm>

static constexpr int HEARTBEAT_SECONDS = 90;

bool CFreedomService::Enabled() const
{
	return g_Config.m_FcServiceUrl[0] != '\0';
}

bool CFreedomService::Url(const char *pPath, char *pBuf, int BufSize) const
{
	if(!Enabled())
		return false;
	char aBase[256];
	str_copy(aBase, g_Config.m_FcServiceUrl);
	const int Length = str_length(aBase);
	if(Length > 0 && aBase[Length - 1] == '/')
		aBase[Length - 1] = '\0';
	str_format(pBuf, BufSize, "%s%s", aBase, pPath);
	return true;
}

void CFreedomService::OnInit()
{
	// a random id for this game session only: it ties heartbeats together, nothing else
	static const char s_aChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
	unsigned char aBytes[20];
	secure_random_fill(aBytes, sizeof(aBytes));
	for(int i = 0; i < 20; ++i)
		m_aSessionId[i] = s_aChars[aBytes[i] % 62];
	m_aSessionId[20] = '\0';
}

void CFreedomService::CurrentNames(std::vector<std::string> &vNames) const
{
	vNames.clear();
	for(int Dummy = 0; Dummy < NUM_DUMMIES; ++Dummy)
	{
		if(Dummy == 1 && !Client()->DummyConnected())
			continue;
		const int ClientId = GameClient()->m_aLocalIds[Dummy];
		if(ClientId < 0 || ClientId >= MAX_CLIENTS)
			continue;
		const char *pName = GameClient()->m_aClients[ClientId].m_aName;
		if(pName[0] != '\0' && std::find(vNames.begin(), vNames.end(), pName) == vNames.end())
			vNames.emplace_back(pName);
	}
}

void CFreedomService::SendHeartbeat(const char *pServer, const std::vector<std::string> &vNames, int Title)
{
	char aUrl[512];
	if(!Url("/v1/presence", aUrl, sizeof(aUrl)))
		return;
	CJsonStringWriter Writer;
	Writer.BeginObject();
	Writer.WriteAttribute("id");
	Writer.WriteStrValue(m_aSessionId);
	Writer.WriteAttribute("server");
	Writer.WriteStrValue(pServer);
	Writer.WriteAttribute("names");
	Writer.BeginArray();
	for(const std::string &Name : vNames)
		Writer.WriteStrValue(Name.c_str());
	Writer.EndArray();
	Writer.WriteAttribute("title");
	Writer.WriteIntValue(Title);
	Writer.WriteAttribute("version");
	Writer.WriteStrValue(FREEDOM_CLIENT_VERSION);
	// the key of the account on the site (Account page): only this client counts for the nickname
	if(g_Config.m_FcAccountKey[0] != '\0')
	{
		Writer.WriteAttribute("key");
		Writer.WriteStrValue(g_Config.m_FcAccountKey);
	}
	// the statistics go to the account of the nickname (the site limits how fast they can grow)
	Writer.WriteAttribute("stats");
	Writer.BeginObject();
	Writer.WriteAttribute("saves");
	Writer.WriteIntValue(g_Config.m_FcStatsSaves);
	Writer.WriteAttribute("aleds");
	Writer.WriteIntValue(g_Config.m_FcStatsAleds);
	Writer.WriteAttribute("runs");
	Writer.WriteIntValue(g_Config.m_FcStatsRuns);
	Writer.WriteAttribute("freezes");
	Writer.WriteIntValue(g_Config.m_FcStatsFreezes);
	Writer.EndObject();
	Writer.EndObject();
	const std::string Json = Writer.GetOutputString();
	m_pHeartbeat = HttpPostJson(aUrl, Json.c_str());
	m_pHeartbeat->Timeout(CTimeout{10000, 0, 500, 10});
	m_pHeartbeat->LogProgress(HTTPLOG::NONE);
	m_pHeartbeat->FailOnErrorStatus(false);
	Http()->Run(m_pHeartbeat);
	m_LastHeartbeat = time_get();
	m_Joined = true;
}

void CFreedomService::SendLeave()
{
	if(!m_Joined)
		return;
	m_Joined = false;
	m_Titles.clear();
	m_HeartbeatServer.clear();
	char aUrl[512];
	if(!Url("/v1/leave", aUrl, sizeof(aUrl)))
		return;
	char aJson[128];
	str_format(aJson, sizeof(aJson), "{\"id\":\"%s\"}", m_aSessionId);
	m_pLeave = HttpPostJson(aUrl, aJson);
	m_pLeave->Timeout(CTimeout{5000, 0, 500, 5});
	m_pLeave->LogProgress(HTTPLOG::NONE);
	m_pLeave->FailOnErrorStatus(false);
	Http()->Run(m_pLeave);
}

void CFreedomService::OnStateChange(int NewState, int OldState)
{
	if(OldState == IClient::STATE_ONLINE && NewState != IClient::STATE_ONLINE)
		SendLeave();
}

void CFreedomService::OnShutdown()
{
	SendLeave();
	if(m_pHeartbeat)
		m_pHeartbeat->Abort();
}

void CFreedomService::OnUpdate()
{
	const int64_t Now = time_get();

	// the answer to a heartbeat: the titles of the Freedom players on the same server
	if(m_pHeartbeat && m_pHeartbeat->Done())
	{
		if(m_pHeartbeat->State() == EHttpState::DONE && m_pHeartbeat->StatusCode() == 200)
		{
			if(json_value *pRoot = m_pHeartbeat->ResultJson())
			{
				const json_value *pTitles = json_object_get(pRoot, "titles");
				if(pTitles->type == json_object)
				{
					m_Titles.clear();
					for(unsigned i = 0; i < pTitles->u.object.length; ++i)
					{
						const json_value *pTitle = pTitles->u.object.values[i].value;
						if(pTitle->type == json_integer)
							m_Titles[pTitles->u.object.values[i].name] = (int)pTitle->u.integer;
					}
				}
				const json_value *pAccount = json_object_get(pRoot, "account");
				str_copy(m_aAccount, pAccount->type == json_string ? json_string_get(pAccount) : "");
				m_AccountKnown = true;
				json_value_free(pRoot);
			}
		}
		m_pHeartbeat = nullptr;
	}
	if(m_pLeave && m_pLeave->Done())
		m_pLeave = nullptr;

	// presence while playing on a server (looked at twice a second, not every frame)
	if(!Enabled() || Now - m_LastLook < time_freq() / 2)
		return;
	m_LastLook = Now;
	if(g_Config.m_FcPresence && Client()->State() == IClient::STATE_ONLINE && Client()->ServerAddress().type != 0)
	{
		char aServer[NETADDR_MAXSTRSIZE];
		net_addr_str(&Client()->ServerAddress(), aServer, sizeof(aServer), true);
		std::vector<std::string> vNames;
		CurrentNames(vNames);
		std::string Names;
		for(const std::string &Name : vNames)
			Names += Name + "\n";
		const int Title = GameClient()->m_RunStats.OwnTitle();
		const bool Changed = m_HeartbeatServer != aServer || m_HeartbeatNames != Names || m_HeartbeatTitle != Title || m_HeartbeatKey != g_Config.m_FcAccountKey;
		if(!vNames.empty() && !m_pHeartbeat && (Changed || Now - m_LastHeartbeat > time_freq() * HEARTBEAT_SECONDS))
		{
			m_HeartbeatServer = aServer;
			m_HeartbeatNames = Names;
			m_HeartbeatTitle = Title;
			m_HeartbeatKey = g_Config.m_FcAccountKey;
			SendHeartbeat(aServer, vNames, Title);
		}
	}
	else if(m_Joined)
		SendLeave();
}

int CFreedomService::TitleOf(int ClientId) const
{
	if(ClientId < 0 || ClientId >= MAX_CLIENTS)
		return -1;
	const bool Service = Enabled() && g_Config.m_FcPresence;
	auto It = Service ? m_Titles.find(GameClient()->m_aClients[ClientId].m_aName) : m_Titles.end();
	// your own title: the one of your account on the site (what others see), else from your statistics
	if(ClientId == GameClient()->m_aLocalIds[0] || (Client()->DummyConnected() && ClientId == GameClient()->m_aLocalIds[1]))
		return m_aAccount[0] != '\0' && It != m_Titles.end() ? It->second : GameClient()->m_RunStats.OwnTitle();
	return It != m_Titles.end() ? It->second : -1;
}

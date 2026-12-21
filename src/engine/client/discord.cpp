#include <base/dbg.h>
#include <base/net.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/discord.h>
#include <engine/http.h>
#include <engine/shared/json.h>
#include <engine/shared/config.h>
#include <engine/shared/jsonwriter.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cwchar>
#include <memory>
#include <string>

#if defined(CONF_FAMILY_WINDOWS)
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace
{
constexpr const char *DISCORD_APPLICATION_ID = "1569066201773244598";
// the pictures of the application (Developer Portal, Rich Presence -> Art Assets): the first one is shown
constexpr const char *DISCORD_ASSETS_URL = "https://discord.com/api/v10/oauth2/applications/1569066201773244598/assets";
constexpr const char *DISCORD_OLD_ASSET_KEY = "freedom_eagle"; // the old default of fc_discord_image: means "from the portal" too
constexpr int64_t ACTIVITY_UPDATE_INTERVAL = 5;

enum
{
	DISCORD_OPCODE_HANDSHAKE = 0,
	DISCORD_OPCODE_FRAME = 1,
};

std::string JsonHandshake()
{
	CJsonStringWriter Json;
	Json.BeginObject();
	Json.WriteAttribute("v");
	Json.WriteIntValue(1);
	Json.WriteAttribute("client_id");
	Json.WriteStrValue(DISCORD_APPLICATION_ID);
	Json.EndObject();
	return std::move(Json.GetOutputString());
}

std::string JsonActivity(int ProcessId, uint64_t Nonce, int64_t StartTimestamp, bool Online, bool InMenu, const char *pMap, int Players, int MaxPlayers, const char *pPartyId, const char *pImage)
{
	CJsonStringWriter Json;
	Json.BeginObject();
	Json.WriteAttribute("cmd");
	Json.WriteStrValue("SET_ACTIVITY");
	Json.WriteAttribute("args");
	Json.BeginObject();
	Json.WriteAttribute("pid");
	Json.WriteIntValue(ProcessId);
	Json.WriteAttribute("activity");
	Json.BeginObject();
	// no "name": Discord shows the name of the application (Developer Portal), so a rename there shows up
	// the map (or "В меню") under the name, the invite is only the "Discord" button. The player count is a
	// Discord party (not text): the people icon, the muted font and "(5 of 63)" in the viewer's language.
	(void)InMenu;
	const bool OnServer = Online && pMap[0] != '\0';
	char aState[128];
	if(!OnServer)
		str_copy(aState, "В меню", sizeof(aState));
	else if(str_length(pMap) < 2)
		str_format(aState, sizeof(aState), "Карта %s", pMap); // Discord refuses a state shorter than 2 characters
	else
		str_copy(aState, pMap, sizeof(aState));
	Json.WriteAttribute("state");
	Json.WriteStrValue(aState);
	if(OnServer && MaxPlayers > 0)
	{
		// Discord refuses an empty party (0 of N): the player is on the server, so at least 1
		const int CurrentSize = std::max(1, Players);
		Json.WriteAttribute("party");
		Json.BeginObject();
		Json.WriteAttribute("id");
		Json.WriteStrValue(pPartyId);
		Json.WriteAttribute("size");
		Json.BeginArray();
		Json.WriteIntValue(CurrentSize);
		Json.WriteIntValue(std::max(CurrentSize, MaxPlayers));
		Json.EndArray();
		Json.EndObject();
	}
	// a "Discord" button under the activity: the invite to the Freedom Client server
	Json.WriteAttribute("buttons");
	Json.BeginArray();
	Json.BeginObject();
	Json.WriteAttribute("label");
	Json.WriteStrValue("Discord");
	Json.WriteAttribute("url");
	Json.WriteStrValue("https://discord.gg/hFHsTse2SC");
	Json.EndObject();
	Json.EndArray();
	Json.WriteAttribute("timestamps");
	Json.BeginObject();
	Json.WriteAttribute("start");
	Json.WriteIntValue(static_cast<int>(StartTimestamp));
	Json.EndObject();
	if(pImage[0] != '\0')
	{
		Json.WriteAttribute("assets");
		Json.BeginObject();
		Json.WriteAttribute("large_image");
		Json.WriteStrValue(pImage);
		Json.WriteAttribute("large_text");
		Json.WriteStrValue("Freedom Client");
		Json.EndObject();
	}
	Json.EndObject();
	Json.EndObject();
	Json.WriteAttribute("nonce");
	Json.WriteStrValue(std::to_string(Nonce).c_str());
	Json.EndObject();
	return std::move(Json.GetOutputString());
}

class CDiscord : public IDiscord
{
#if defined(CONF_FAMILY_WINDOWS)
	HANDLE m_Pipe = INVALID_HANDLE_VALUE;
#else
	int m_Socket = -1;
#endif
	bool m_Enabled = false;
	bool m_Online = false;
	bool m_InMenu = true;
	bool m_UpdateActivity = true;
	int64_t m_LastActivityUpdate = 0;
	int64_t m_NextConnectionAttempt = 0;
	int64_t m_StartTimestamp = 0;
	char m_aMap[128] = "";
	char m_aPartyId[32] = "freedom";
	char m_aLastImage[256] = "";
	int m_Players = 0;
	int m_MaxPlayers = 0;
	uint64_t m_Nonce = 0;

	bool Connected() const
	{
#if defined(CONF_FAMILY_WINDOWS)
		return m_Pipe != INVALID_HANDLE_VALUE;
#else
		return m_Socket >= 0;
#endif
	}

	void Disconnect()
	{
#if defined(CONF_FAMILY_WINDOWS)
		if(m_Pipe != INVALID_HANDLE_VALUE)
		{
			CloseHandle(m_Pipe);
			m_Pipe = INVALID_HANDLE_VALUE;
		}
#else
		if(m_Socket >= 0)
		{
			close(m_Socket);
			m_Socket = -1;
		}
#endif
	}

	bool WriteAll(const void *pData, size_t Size)
	{
		const char *pBytes = static_cast<const char *>(pData);
		while(Size > 0)
		{
#if defined(CONF_FAMILY_WINDOWS)
			DWORD Written = 0;
			const DWORD ChunkSize = static_cast<DWORD>(std::min(Size, static_cast<size_t>(0x7fffffff)));
			if(!WriteFile(m_Pipe, pBytes, ChunkSize, &Written, nullptr) || Written == 0)
				return false;
			const size_t WrittenSize = Written;
#else
			const ssize_t Written = send(m_Socket, pBytes, Size, 0);
			if(Written < 0 && (errno == EINTR))
				continue;
			if(Written <= 0)
				return false;
			const size_t WrittenSize = static_cast<size_t>(Written);
#endif
			pBytes += WrittenSize;
			Size -= WrittenSize;
		}
		return true;
	}

	bool SendPacket(uint32_t Opcode, const std::string &Payload)
	{
		const uint32_t Header[2] = {Opcode, static_cast<uint32_t>(Payload.size())};
		return WriteAll(Header, sizeof(Header)) && WriteAll(Payload.data(), Payload.size());
	}

	bool DrainResponses()
	{
		char aBuffer[4096];
		for(;;)
		{
#if defined(CONF_FAMILY_WINDOWS)
			DWORD Read = 0;
			if(!ReadFile(m_Pipe, aBuffer, sizeof(aBuffer), &Read, nullptr))
			{
				const DWORD Error = GetLastError();
				return Error == ERROR_NO_DATA || Error == ERROR_PIPE_LISTENING;
			}
			if(Read == 0)
				return false;
#else
			const ssize_t Read = recv(m_Socket, aBuffer, sizeof(aBuffer), 0);
			if(Read < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
				return true;
			if(Read <= 0)
				return false;
#endif
		}
	}

	bool Connect()
	{
#if defined(CONF_FAMILY_WINDOWS)
		for(int i = 0; i < 10; ++i)
		{
			wchar_t aPipePath[64];
			swprintf(aPipePath, sizeof(aPipePath) / sizeof(aPipePath[0]), L"\\\\?\\pipe\\discord-ipc-%d", i);
			m_Pipe = CreateFileW(aPipePath, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
			if(m_Pipe == INVALID_HANDLE_VALUE)
				continue;

			DWORD Mode = PIPE_READMODE_BYTE | PIPE_NOWAIT;
			if(!SetNamedPipeHandleState(m_Pipe, &Mode, nullptr, nullptr))
			{
				Disconnect();
				continue;
			}
			break;
		}
#else
		const char *pRuntimeDir = std::getenv("XDG_RUNTIME_DIR");
		const char *pHome = std::getenv("HOME");
		std::string vPaths[3];
		if(pRuntimeDir && pRuntimeDir[0])
			vPaths[0] = std::string(pRuntimeDir) + "/discord-ipc-0";
#if defined(__APPLE__)
		if(pHome && pHome[0])
			vPaths[1] = std::string(pHome) + "/Library/Application Support/discord/discord-ipc-0";
#else
		const char *pConfigHome = std::getenv("XDG_CONFIG_HOME");
		if(pConfigHome && pConfigHome[0])
			vPaths[1] = std::string(pConfigHome) + "/discord/discord-ipc-0";
		else if(pHome && pHome[0])
			vPaths[1] = std::string(pHome) + "/.config/discord/discord-ipc-0";
#endif
		if(pHome && pHome[0])
			vPaths[2] = std::string(pHome) + "/.config/discord/discord-ipc-0";

		for(const std::string &Path : vPaths)
		{
			sockaddr_un Address{};
			if(Path.empty() || Path.size() >= sizeof(Address.sun_path))
				continue;
			m_Socket = socket(AF_UNIX, SOCK_STREAM, 0);
			if(m_Socket < 0)
				break;

			Address.sun_family = AF_UNIX;
#if defined(SO_NOSIGPIPE)
			int NoSigPipe = 1;
			setsockopt(m_Socket, SOL_SOCKET, SO_NOSIGPIPE, &NoSigPipe, sizeof(NoSigPipe));
#endif
			str_copy(Address.sun_path, Path.c_str(), sizeof(Address.sun_path));
			if(connect(m_Socket, reinterpret_cast<sockaddr *>(&Address), sizeof(Address)) == 0)
			{
				fcntl(m_Socket, F_SETFL, fcntl(m_Socket, F_GETFL, 0) | O_NONBLOCK);
				break;
			}
			Disconnect();
		}
#endif
		if(!Connected())
			return false;

		if(!SendPacket(DISCORD_OPCODE_HANDSHAKE, JsonHandshake()))
		{
			Disconnect();
			return false;
		}
		m_UpdateActivity = true;
		m_LastActivityUpdate = 0;
		return true;
	}

	void SendActivity()
	{
#if defined(CONF_FAMILY_WINDOWS)
		const int ProcessId = static_cast<int>(GetCurrentProcessId());
#else
		const int ProcessId = static_cast<int>(getpid());
#endif
		if(!SendPacket(DISCORD_OPCODE_FRAME, JsonActivity(ProcessId, ++m_Nonce, m_StartTimestamp, m_Online, m_InMenu, m_aMap, m_Players, m_MaxPlayers, m_aPartyId, Image())))
		{
			Disconnect();
			m_NextConnectionAttempt = time_get() + time_freq() * 5;
			return;
		}
		m_UpdateActivity = false;
		m_LastActivityUpdate = time_get();
	}

	// the picture: fc_discord_image (an asset key or a https:// link) when set, else the first picture of
	// the application on the Developer Portal
	std::shared_ptr<IHttpRequest> m_pAssetsRequest;
	bool m_AssetsRequested = false;
	char m_aPortalAsset[128] = "";

	const char *Image() const
	{
		const char *pSetting = g_Config.m_FcDiscordImage;
		if(pSetting[0] != '\0' && str_comp(pSetting, DISCORD_OLD_ASSET_KEY) != 0)
			return pSetting;
		return m_aPortalAsset;
	}

	void UpdatePortalAssets()
	{
		if(!m_AssetsRequested)
		{
			m_AssetsRequested = true;
			if(IHttp *pHttp = Kernel()->RequestInterface<IHttp>())
			{
				m_pAssetsRequest = HttpGet(DISCORD_ASSETS_URL);
				m_pAssetsRequest->Timeout(CTimeout{10000, 0, 500, 10});
				m_pAssetsRequest->LogProgress(HTTPLOG::FAILURE);
				pHttp->Run(m_pAssetsRequest);
			}
		}
		if(!m_pAssetsRequest || !m_pAssetsRequest->Done())
			return;
		std::shared_ptr<IHttpRequest> pRequest = m_pAssetsRequest;
		m_pAssetsRequest = nullptr;
		if(pRequest->State() != EHttpState::DONE || pRequest->StatusCode() != 200)
			return;
		json_value *pRoot = pRequest->ResultJson();
		if(!pRoot)
			return;
		if(pRoot->type == json_array && json_array_length(pRoot) > 0)
		{
			// a direct link to the picture: Discord shows it at once (a key can stay unresolved in its cache)
			const json_value *pId = json_object_get(json_array_get(pRoot, 0), "id");
			if(pId->type == json_string)
			{
				str_format(m_aPortalAsset, sizeof(m_aPortalAsset), "https://cdn.discordapp.com/app-assets/%s/%s.png", DISCORD_APPLICATION_ID, json_string_get(pId));
				m_UpdateActivity = true;
			}
		}
		json_value_free(pRoot);
	}

public:
	~CDiscord() override
	{
		if(m_pAssetsRequest)
			m_pAssetsRequest->Abort();
		Disconnect();
	}

	void Update(bool Enabled) override
	{
		if(m_Enabled && !Enabled && Connected())
		{
#if defined(CONF_FAMILY_WINDOWS)
			const int ProcessId = static_cast<int>(GetCurrentProcessId());
#else
			const int ProcessId = static_cast<int>(getpid());
#endif
			CJsonStringWriter Json;
			Json.BeginObject();
			Json.WriteAttribute("cmd");
			Json.WriteStrValue("SET_ACTIVITY");
			Json.WriteAttribute("args");
			Json.BeginObject();
			Json.WriteAttribute("pid");
			Json.WriteIntValue(ProcessId);
			Json.WriteAttribute("activity");
			Json.WriteNullValue();
			Json.EndObject();
			Json.WriteAttribute("nonce");
			Json.WriteStrValue(std::to_string(++m_Nonce).c_str());
			Json.EndObject();
			SendPacket(DISCORD_OPCODE_FRAME, std::move(Json.GetOutputString()));
			Disconnect();
		}

		m_Enabled = Enabled;
		if(!m_Enabled)
			return;
		UpdatePortalAssets();

		if(!Connected() && time_get() >= m_NextConnectionAttempt)
		{
			m_NextConnectionAttempt = time_get() + time_freq() * 5;
			Connect();
		}
		if(!Connected())
			return;

		if(!DrainResponses())
		{
			Disconnect();
			m_NextConnectionAttempt = time_get() + time_freq() * 5;
			return;
		}

		// resend the activity when the picture setting changed
		if(str_comp(m_aLastImage, g_Config.m_FcDiscordImage) != 0)
		{
			str_copy(m_aLastImage, g_Config.m_FcDiscordImage, sizeof(m_aLastImage));
			m_UpdateActivity = true;
		}
		if(m_UpdateActivity && time_get() >= m_LastActivityUpdate + time_freq() * ACTIVITY_UPDATE_INTERVAL)
			SendActivity();
	}

	void ClearGameInfo() override
	{
		m_Online = false;
		m_aMap[0] = '\0';
		m_Players = 0;
		m_MaxPlayers = 0;
		m_StartTimestamp = time_timestamp();
		m_UpdateActivity = true;
	}

	void SetGameInfo(const CServerInfo &ServerInfo, bool Registered) override
	{
		(void)Registered;
		m_Online = true;
		str_copy(m_aMap, ServerInfo.m_aMap, sizeof(m_aMap));
		// the party id: a hash of the server address (the same for everyone on that server, but the
		// address itself is not sent to Discord)
		char aServer[NETADDR_MAXSTRSIZE] = "";
		if(ServerInfo.m_NumAddresses > 0)
			net_addr_str(&ServerInfo.m_aAddresses[0], aServer, sizeof(aServer), true);
		else
			str_copy(aServer, ServerInfo.m_aName, sizeof(aServer));
		uint32_t Hash = 2166136261u; // FNV-1a
		for(const char *p = aServer; *p; ++p)
			Hash = (Hash ^ (uint8_t)*p) * 16777619u;
		str_format(m_aPartyId, sizeof(m_aPartyId), "freedom-%08x", Hash);
		m_Players = ServerInfo.m_NumPlayers;
		m_MaxPlayers = ServerInfo.m_MaxPlayers;
		m_StartTimestamp = time_timestamp();
		m_UpdateActivity = true;
	}

	void UpdateServerInfo(const CServerInfo &ServerInfo) override
	{
		if(!m_Online)
			return;
		str_copy(m_aMap, ServerInfo.m_aMap, sizeof(m_aMap));
		m_MaxPlayers = ServerInfo.m_MaxPlayers;
		m_UpdateActivity = true;
	}

	void UpdatePlayerCount(int Count) override
	{
		if(!m_Online || m_Players == Count)
			return;
		m_Players = Count;
		m_UpdateActivity = true;
	}

	void SetMenuState(bool InMenu) override
	{
		if(m_InMenu == InMenu)
			return;
		m_InMenu = InMenu;
		m_UpdateActivity = true;
	}
};
}

IDiscord *CreateDiscord()
{
	return new CDiscord();
}

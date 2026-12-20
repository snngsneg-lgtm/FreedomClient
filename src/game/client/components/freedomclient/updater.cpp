#include "updater.h"

#include <base/log.h>
#include <base/str.h>

#include <engine/client.h>
#include <engine/http.h>
#include <engine/shared/json.h>
#include <engine/storage.h>

#include <game/version.h>

#if !defined(CONF_FAMILY_WINDOWS)
#include <sys/stat.h>
#endif

static constexpr const char *RELEASES_API = "https://api.github.com/repos/snngsneg-lgtm/FreedomClient/releases/latest";

#if defined(CONF_FAMILY_WINDOWS)
static constexpr const char *CLIENT_FILE = "DDNet.exe";
static constexpr const char *CLIENT_FILE_NEW = "DDNet.exe.new";
static constexpr const char *CLIENT_FILE_OLD = "DDNet.exe.old";
static constexpr const char *RELEASE_ASSET = "FreedomClient-windows.exe";
#elif defined(CONF_PLATFORM_LINUX)
static constexpr const char *CLIENT_FILE = "DDNet";
static constexpr const char *CLIENT_FILE_NEW = "DDNet.new";
static constexpr const char *CLIENT_FILE_OLD = "DDNet.old";
static constexpr const char *RELEASE_ASSET = "FreedomClient-linux";
#else
static constexpr const char *CLIENT_FILE = "";
static constexpr const char *CLIENT_FILE_NEW = "";
static constexpr const char *CLIENT_FILE_OLD = "";
static constexpr const char *RELEASE_ASSET = ""; // no self update: the release page opens
#endif

int CFreedomUpdater::CompareVersions(const char *pA, const char *pB)
{
	// "v1.2.3" against "1.2": number by number, missing ones are 0
	const auto Skip = [](const char *p) {
		while(*p && (*p < '0' || *p > '9'))
			++p;
		return p;
	};
	pA = Skip(pA);
	pB = Skip(pB);
	for(int Part = 0; Part < 4; ++Part)
	{
		const int A = str_toint(pA);
		const int B = str_toint(pB);
		if(A != B)
			return A < B ? -1 : 1;
		while(*pA >= '0' && *pA <= '9')
			++pA;
		while(*pB >= '0' && *pB <= '9')
			++pB;
		if(*pA == '.')
			++pA;
		if(*pB == '.')
			++pB;
	}
	return 0;
}

void CFreedomUpdater::OnInit()
{
	// the binary replaced by the last update
	if(CLIENT_FILE_OLD[0] != '\0')
		Storage()->RemoveBinaryFile(CLIENT_FILE_OLD);
	Check();
}

void CFreedomUpdater::OnShutdown()
{
	if(m_pCheck)
		m_pCheck->Abort();
	if(m_pDownload)
		m_pDownload->Abort();
}

void CFreedomUpdater::Check()
{
	if(m_pCheck || m_State == DOWNLOADING || m_State == READY)
		return;
	m_aError[0] = '\0';
	m_pCheck = HttpGet(RELEASES_API);
	m_pCheck->HeaderString("Accept", "application/vnd.github+json");
	m_pCheck->Timeout(CTimeout{10000, 0, 500, 10});
	m_pCheck->LogProgress(HTTPLOG::FAILURE);
	m_pCheck->FailOnErrorStatus(false);
	Http()->Run(m_pCheck);
	m_State = CHECKING;
}

void CFreedomUpdater::FinishCheck()
{
	std::shared_ptr<IHttpRequest> pCheck = m_pCheck;
	m_pCheck = nullptr;
	if(pCheck->State() != EHttpState::DONE)
	{
		str_copy(m_aError, "no connection to GitHub");
		m_State = FAILED;
		return;
	}
	if(pCheck->StatusCode() == 404)
	{
		m_State = UP_TO_DATE; // no release yet
		return;
	}
	json_value *pRoot = pCheck->StatusCode() == 200 ? pCheck->ResultJson() : nullptr;
	if(!pRoot)
	{
		str_format(m_aError, sizeof(m_aError), "GitHub answered %d", pCheck->StatusCode());
		m_State = FAILED;
		return;
	}
	const json_value *pTag = json_object_get(pRoot, "tag_name");
	const json_value *pUrl = json_object_get(pRoot, "html_url");
	str_copy(m_aLatest, pTag->type == json_string ? json_string_get(pTag) : "");
	str_copy(m_aReleaseUrl, pUrl->type == json_string ? json_string_get(pUrl) : "https://github.com/snngsneg-lgtm/FreedomClient/releases");
	m_aAssetUrl[0] = '\0';
	const json_value *pAssets = json_object_get(pRoot, "assets");
	if(RELEASE_ASSET[0] != '\0' && pAssets->type == json_array)
	{
		for(int i = 0; i < json_array_length(pAssets); ++i)
		{
			const json_value *pAsset = json_array_get(pAssets, i);
			const json_value *pName = json_object_get(pAsset, "name");
			const json_value *pDownload = json_object_get(pAsset, "browser_download_url");
			if(pName->type == json_string && pDownload->type == json_string && str_comp(json_string_get(pName), RELEASE_ASSET) == 0)
				str_copy(m_aAssetUrl, json_string_get(pDownload));
		}
	}
	json_value_free(pRoot);
	m_State = m_aLatest[0] != '\0' && CompareVersions(m_aLatest, FREEDOM_CLIENT_VERSION) > 0 ? AVAILABLE : UP_TO_DATE;
}

void CFreedomUpdater::StartUpdate()
{
	if(m_State != AVAILABLE)
		return;
	if(!CanSelfUpdate())
	{
		Client()->ViewLink(m_aReleaseUrl);
		return;
	}
	Storage()->RemoveBinaryFile(CLIENT_FILE_NEW);
	// storage type -2 for a download: the file name next to the client binary (an absolute path there
	// would get the binary folder put in front of it again)
	m_pDownload = HttpGetFile(m_aAssetUrl, Storage(), CLIENT_FILE_NEW, -2);
	m_pDownload->SkipByFileTime(false);
	m_pDownload->Timeout(CTimeout{20000, 0, 100, 30});
	m_pDownload->LogProgress(HTTPLOG::FAILURE);
	Http()->Run(m_pDownload);
	m_State = DOWNLOADING;
}

void CFreedomUpdater::FinishDownload()
{
	std::shared_ptr<IHttpRequest> pDownload = m_pDownload;
	m_pDownload = nullptr;
	if(pDownload->State() != EHttpState::DONE || pDownload->Current() < 1024.0 * 1024.0)
	{
		Storage()->RemoveBinaryFile(CLIENT_FILE_NEW);
		str_copy(m_aError, "the download failed");
		m_State = FAILED;
		return;
	}
	// the running binary can be renamed (not overwritten): move it away, the new one takes its name
	Storage()->RemoveBinaryFile(CLIENT_FILE_OLD);
	bool Success = Storage()->RenameBinaryFile(CLIENT_FILE, CLIENT_FILE_OLD);
	Success = Success && Storage()->RenameBinaryFile(CLIENT_FILE_NEW, CLIENT_FILE);
	if(!Success)
	{
		Storage()->RenameBinaryFile(CLIENT_FILE_OLD, CLIENT_FILE); // back as it was
		str_copy(m_aError, "could not replace the client (no write access?)");
		m_State = FAILED;
		return;
	}
#if !defined(CONF_FAMILY_WINDOWS)
	char aPath[IO_MAX_PATH_LENGTH];
	Storage()->GetBinaryPathAbsolute(CLIENT_FILE, aPath, sizeof(aPath));
	chmod(aPath, 0755);
#endif
	log_info("freedom_updater", "updated to %s, restart to use it", m_aLatest);
	m_State = READY;
}

void CFreedomUpdater::OnUpdate()
{
	if(m_pCheck && m_pCheck->Done())
		FinishCheck();
	if(m_pDownload && m_pDownload->Done())
		FinishDownload();
}

float CFreedomUpdater::Progress() const
{
	if(!m_pDownload || m_pDownload->Size() <= 0.0)
		return 0.0f;
	return (float)(m_pDownload->Current() / m_pDownload->Size());
}

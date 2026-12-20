#include "map_previews.h"

#include <base/hash.h>
#include <base/io.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/engine.h>
#include <engine/gfx/image_loader.h>
#include <engine/gfx/image_manipulation.h>
#include <engine/http.h>
#include <engine/map.h>
#include <engine/serverbrowser.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <game/layers.h>
#include <game/mapitems.h>

#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <ctime>

static constexpr const char *ARCHIVE_URL = "https://heinrich5991.de/teeworlds/maps/";
static constexpr const char *ARCHIVE_LIST_FILE = "freedom_map_archive.txt";
static constexpr const char *KOG_MAPS_URL = "https://raw.githubusercontent.com/KoG-teeworlds/maps/main/";

bool CMapPreviews::MapNameFromVote(const char *pDescription, char *pName, int NameSize)
{
	const char *pStart = str_utf8_skip_whitespaces(pDescription);
	if(str_startswith_nocase(pStart, "map:"))
		pStart = str_utf8_skip_whitespaces(pStart + 4);
	// the name ends at " by " (the author) or at the first "|"
	const char *pEnd = str_find(pStart, " by ");
	const char *pBar = str_find(pStart, "|");
	if(pEnd == nullptr || (pBar != nullptr && pBar < pEnd))
		pEnd = pBar;
	if(pEnd == nullptr)
		return false; // not "<map> by <author> | ..." : headers, settings, other votes
	const int Length = (int)(pEnd - pStart);
	if(Length <= 0 || Length >= NameSize || Length > 63)
		return false;
	str_truncate(pName, NameSize, pStart, Length);
	str_utf8_trim_right(pName);
	if(pName[0] == '\0')
		return false;
	for(const char *p = pName; *p; ++p)
	{
		if(*p == '/' || *p == '\\' || *p == ':' || *p == '*' || *p == '?' || *p == '"' || *p == '<' || *p == '>' || *p == '=' || *p == '#')
			return false;
	}
	return true;
}

bool CMapPreviews::OnDdnetServer()
{
	if(Client()->State() != IClient::STATE_ONLINE)
		return false;
	return str_comp_nocase(Client()->ServerInfo().m_aCommunityId, IServerBrowser::COMMUNITY_DDNET) == 0;
}

bool CMapPreviews::OnKogServer()
{
	if(Client()->State() != IClient::STATE_ONLINE)
		return false;
	return str_comp_nocase(Client()->ServerInfo().m_aCommunityId, "kog") == 0;
}

bool CMapPreviews::MapDownloadRunning() const
{
	for(const auto &[Name, Entry] : m_Entries)
	{
		if(Entry.m_pRequest && (Entry.m_RequestType == ERequest::ArchiveMap || Entry.m_RequestType == ERequest::KogMap))
			return true;
	}
	return false;
}

// maps.csv: "map_name",difficulty,stars,points,length,"mappers"
void CMapPreviews::ParseKogList(const char *pText)
{
	m_KogIndex.clear();
	const char *pLine = pText;
	bool Header = true;
	while(pLine && *pLine)
	{
		const char *pEnd = str_find(pLine, "\n");
		const std::string Line(pLine, pEnd ? (size_t)(pEnd - pLine) : (size_t)str_length(pLine));
		pLine = pEnd ? pEnd + 1 : nullptr;
		if(Header)
		{
			Header = false;
			continue;
		}
		std::string Name;
		size_t i = 0;
		if(i < Line.size() && Line[i] == '"')
		{
			for(++i; i < Line.size(); ++i)
			{
				if(Line[i] == '"' && i + 1 < Line.size() && Line[i + 1] == '"')
					Name += Line[++i];
				else if(Line[i] == '"')
				{
					++i;
					break;
				}
				else
					Name += Line[i];
			}
		}
		else
		{
			while(i < Line.size() && Line[i] != ',')
				Name += Line[i++];
		}
		if(i >= Line.size() || Line[i] != ',' || Name.empty())
			continue;
		std::string Difficulty;
		for(++i; i < Line.size() && Line[i] != ',' && Line[i] != '\r'; ++i)
			Difficulty += Line[i];
		// only a plain folder name
		if(Difficulty.empty() || Difficulty.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos)
			continue;
		m_KogIndex[Name] = Difficulty;
	}
	m_KogState = m_KogIndex.empty() ? EArchive::Failed : EArchive::Ready;
}

// on KoG: the map from KoG's own repository first, the archive when it is not there
void CMapPreviews::UpdateKog(const std::string &Name, SEntry &Entry)
{
	if(m_KogState == EArchive::None)
	{
		char aUrl[256];
		str_format(aUrl, sizeof(aUrl), "%smaps.csv", KOG_MAPS_URL);
		m_pKogListRequest = HttpGet(aUrl);
		m_pKogListRequest->Timeout(CTimeout{10000, 0, 500, 10});
		m_pKogListRequest->LogProgress(HTTPLOG::FAILURE);
		m_pKogListRequest->FailOnErrorStatus(false);
		m_pKogListRequest->MaxResponseSize(8 * 1024 * 1024);
		Http()->Run(m_pKogListRequest);
		m_KogState = EArchive::Loading;
	}
	if(m_KogState == EArchive::Loading)
		return;
	auto It = m_KogIndex.find(Name);
	if(m_KogState != EArchive::Ready || It == m_KogIndex.end())
	{
		Entry.m_WaitKog = false;
		Entry.m_WaitArchive = true;
		return;
	}
	if(Name != m_LastWanted || MapDownloadRunning())
		return;
	char aName[256];
	EscapeUrl(aName, Name.c_str());
	char aUrl[512];
	str_format(aUrl, sizeof(aUrl), "%smaps/%s/%s.map", KOG_MAPS_URL, It->second.c_str(), aName);
	Entry.m_pRequest = HttpGet(aUrl);
	Entry.m_pRequest->Timeout(CTimeout{20000, 0, 500, 10});
	Entry.m_pRequest->LogProgress(HTTPLOG::FAILURE);
	Entry.m_pRequest->FailOnErrorStatus(false);
	Entry.m_pRequest->MaxResponseSize(32 * 1024 * 1024);
	Entry.m_RequestType = ERequest::KogMap;
	Entry.m_WaitKog = false;
	Http()->Run(Entry.m_pRequest);
}

struct SMapListUser
{
	std::vector<std::string> *m_pvNames;
};

static int MapListCallback(const char *pName, int IsDir, int DirType, void *pUser)
{
	if(!IsDir && str_endswith(pName, ".map"))
		static_cast<SMapListUser *>(pUser)->m_pvNames->emplace_back(pName);
	return 0;
}

bool CMapPreviews::FindLocalMap(const char *pName, char *pPath, int PathSize)
{
	str_format(pPath, PathSize, "maps/%s.map", pName);
	if(Storage()->FileExists(pPath, IStorage::TYPE_ALL))
		return true;

	// downloadedmaps/<name>_<sha256>.map, the list is read again now and then (new downloads)
	if(m_vDownloadedMaps.empty() || time_get() - m_DownloadedMapsTime > time_freq() * 10)
	{
		m_vDownloadedMaps.clear();
		SMapListUser User{&m_vDownloadedMaps};
		Storage()->ListDirectory(IStorage::TYPE_ALL, "downloadedmaps", MapListCallback, &User);
		m_DownloadedMapsTime = time_get();
	}
	const int NameLength = str_length(pName);
	for(const std::string &File : m_vDownloadedMaps)
	{
		// "<name>_" + 64 hex + ".map"
		if((int)File.size() == NameLength + 1 + 64 + 4 && str_startswith(File.c_str(), pName) && File[NameLength] == '_')
		{
			str_format(pPath, PathSize, "downloadedmaps/%s", File.c_str());
			return true;
		}
	}
	return false;
}

// the plan of the map: one pixel per tile of the game layer (and the front layer)
void CMapPreviews::CPlanJob::Run()
{
	std::unique_ptr<IMap> pMap = CreateMap();
	if(!pMap->Load(m_pStorage, m_Path.c_str(), IStorage::TYPE_ALL))
		return;
	CLayers Layers;
	Layers.Init(pMap.get(), true, false);
	const CMapItemLayerTilemap *pGame = Layers.GameLayer();
	if(pGame == nullptr || pGame->m_Width <= 0 || pGame->m_Height <= 0 || (int64_t)pGame->m_Width * pGame->m_Height > 16 * 1024 * 1024)
		return;
	const int Width = pGame->m_Width, Height = pGame->m_Height;
	const size_t NumTiles = (size_t)Width * Height;
	const CTile *pGameTiles = static_cast<const CTile *>(pMap->GetData(pGame->m_Data));
	if(pGameTiles == nullptr || (size_t)pMap->GetDataSize(pGame->m_Data) < NumTiles * sizeof(CTile))
		return;
	const CTile *pFrontTiles = nullptr;
	if(const CMapItemLayerTilemap *pFront = Layers.FrontLayer(); pFront && pFront->m_Width == Width && pFront->m_Height == Height)
	{
		pFrontTiles = static_cast<const CTile *>(pMap->GetData(pFront->m_Front));
		if(pFrontTiles != nullptr && (size_t)pMap->GetDataSize(pFront->m_Front) < NumTiles * sizeof(CTile))
			pFrontTiles = nullptr;
	}

	const auto Color = [](int Index, uint8_t *pOut) {
		switch(Index)
		{
		case TILE_SOLID: pOut[0] = 200; pOut[1] = 200; pOut[2] = 208; break;
		case TILE_NOHOOK: pOut[0] = 104; pOut[1] = 104; pOut[2] = 120; break;
		case TILE_DEATH: pOut[0] = 220; pOut[1] = 56; pOut[2] = 56; break;
		case TILE_FREEZE:
		case TILE_DFREEZE:
		case TILE_LFREEZE: pOut[0] = 150; pOut[1] = 110; pOut[2] = 245; break;
		case TILE_UNFREEZE:
		case TILE_DUNFREEZE:
		case TILE_LUNFREEZE: pOut[0] = 150; pOut[1] = 220; pOut[2] = 255; break;
		case TILE_START: pOut[0] = 80; pOut[1] = 230; pOut[2] = 110; break;
		case TILE_FINISH: pOut[0] = 255; pOut[1] = 215; pOut[2] = 60; break;
		default: return false;
		}
		pOut[3] = 255;
		return true;
	};
	m_vPixels.assign(NumTiles * 4, 0);
	for(size_t i = 0; i < NumTiles; ++i)
	{
		uint8_t *pPixel = &m_vPixels[i * 4];
		// the front layer (freeze, start, finish there) goes over the game layer
		if(pFrontTiles == nullptr || !Color(pFrontTiles[i].m_Index, pPixel))
			Color(pGameTiles[i].m_Index, pPixel);
	}
	m_Width = Width;
	m_Height = Height;
	m_Ok = true;
}

void CMapPreviews::StartPlan(SEntry &Entry, const char *pPath)
{
	Entry.m_pJob = std::make_shared<CPlanJob>();
	Entry.m_pJob->m_pStorage = Storage();
	Entry.m_pJob->m_Path = pPath;
	Engine()->AddJob(Entry.m_pJob);
}

void CMapPreviews::ParseArchiveList(const char *pText)
{
	m_ArchiveIndex.clear();
	const char *pLine = pText;
	while(pLine && *pLine)
	{
		const char *pEnd = str_find(pLine, "\n");
		const int Length = pEnd ? (int)(pEnd - pLine) : str_length(pLine);
		// "<name>_" + 64 hex + ".map"
		if(Length > 69 && str_startswith(pLine + Length - 4, ".map") && pLine[Length - 69] == '_')
			m_ArchiveIndex[std::string(pLine, Length - 69)] = std::string(pLine, Length);
		pLine = pEnd ? pEnd + 1 : nullptr;
	}
	m_ArchiveState = m_ArchiveIndex.empty() ? EArchive::Failed : EArchive::Ready;
}

void CMapPreviews::LoadArchiveList()
{
	if(m_ArchiveState != EArchive::None)
		return;
	// the list saved less than a week ago
	time_t Created = 0, Modified = 0;
	if(Storage()->RetrieveTimes(ARCHIVE_LIST_FILE, IStorage::TYPE_SAVE, &Created, &Modified) && std::time(nullptr) - Modified < 7 * 24 * 60 * 60)
	{
		if(char *pText = Storage()->ReadFileStr(ARCHIVE_LIST_FILE, IStorage::TYPE_SAVE))
		{
			ParseArchiveList(pText);
			free(pText);
			if(m_ArchiveState == EArchive::Ready)
				return;
		}
	}
	char aUrl[256];
	str_format(aUrl, sizeof(aUrl), "%sLISTING", ARCHIVE_URL);
	m_pArchiveListRequest = HttpGet(aUrl);
	m_pArchiveListRequest->Timeout(CTimeout{20000, 0, 500, 10});
	m_pArchiveListRequest->LogProgress(HTTPLOG::FAILURE);
	m_pArchiveListRequest->FailOnErrorStatus(false);
	m_pArchiveListRequest->MaxResponseSize(64 * 1024 * 1024);
	Http()->Run(m_pArchiveListRequest);
	m_ArchiveState = EArchive::Loading;
}

// a map without a preview yet: look it up in the archive, download it when it is the one shown now
void CMapPreviews::UpdateArchive(const std::string &Name, SEntry &Entry)
{
	if(m_ArchiveState == EArchive::None)
		LoadArchiveList();
	if(m_ArchiveState == EArchive::Loading)
		return;
	if(m_ArchiveState != EArchive::Ready)
	{
		Entry.m_WaitArchive = false;
		Entry.m_Preview.m_State = STATE_MISSING;
		return;
	}
	if(Entry.m_ArchiveFile.empty())
	{
		auto It = m_ArchiveIndex.find(Name);
		if(It == m_ArchiveIndex.end())
		{
			Entry.m_WaitArchive = false;
			Entry.m_Preview.m_State = STATE_MISSING;
			return;
		}
		Entry.m_ArchiveFile = It->second;
	}
	if(Name != m_LastWanted || MapDownloadRunning())
		return; // only the one shown now, one map at a time
	char aEscaped[256];
	EscapeUrl(aEscaped, Entry.m_ArchiveFile.c_str());
	char aUrl[512];
	str_format(aUrl, sizeof(aUrl), "%smaps/%s", ARCHIVE_URL, aEscaped);
	Entry.m_pRequest = HttpGet(aUrl);
	Entry.m_pRequest->Timeout(CTimeout{20000, 0, 500, 10});
	Entry.m_pRequest->LogProgress(HTTPLOG::FAILURE);
	Entry.m_pRequest->FailOnErrorStatus(false);
	Entry.m_pRequest->MaxResponseSize(32 * 1024 * 1024);
	Entry.m_RequestType = ERequest::ArchiveMap;
	Entry.m_WaitArchive = false;
	Http()->Run(Entry.m_pRequest);
}

void CMapPreviews::FinishMapDownload(const std::string &Name, SEntry &Entry)
{
	const bool FromKog = Entry.m_RequestType == ERequest::KogMap;
	Entry.m_Preview.m_State = STATE_MISSING;
	if(FromKog)
	{
		// not there after all: the archive
		Entry.m_Preview.m_State = STATE_LOADING;
		Entry.m_WaitArchive = true;
	}
	if(Entry.m_pRequest->State() != EHttpState::DONE || Entry.m_pRequest->StatusCode() != 200)
		return;
	unsigned char *pData = nullptr;
	size_t Size = 0;
	Entry.m_pRequest->Result(&pData, &Size);
	if(pData == nullptr || Size < 8 || (std::memcmp(pData, "DATA", 4) != 0 && std::memcmp(pData, "ATAD", 4) != 0))
		return; // no map file
	char aSha256[SHA256_MAXSTRSIZE];
	sha256_str(sha256(pData, Size), aSha256, sizeof(aSha256));
	if(!FromKog)
	{
		// the archive's file name carries the sha256 of the map: keep only an exact copy
		const std::string &File = Entry.m_ArchiveFile;
		if(str_comp_num(File.c_str() + File.size() - 68, aSha256, 64) != 0)
			return;
	}
	Entry.m_WaitArchive = false;
	Entry.m_Preview.m_State = STATE_MISSING;
	// into downloadedmaps/ like a map from a server: the preview stays, and the game can use it
	Storage()->CreateFolder("downloadedmaps", IStorage::TYPE_SAVE);
	char aPath[IO_MAX_PATH_LENGTH];
	str_format(aPath, sizeof(aPath), "downloadedmaps/%s_%s.map", Name.c_str(), aSha256);
	IOHANDLE Handle = Storage()->OpenFile(aPath, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!Handle)
		return;
	const bool Written = io_write(Handle, pData, Size) == Size;
	io_close(Handle);
	if(!Written)
	{
		Storage()->RemoveFile(aPath, IStorage::TYPE_SAVE);
		return;
	}
	m_vDownloadedMaps.clear(); // read the folder again
	Entry.m_Preview.m_State = STATE_LOADING;
	StartPlan(Entry, aPath);
}

const CMapPreviews::SPreview *CMapPreviews::Get(const char *pMapName)
{
	m_LastWanted = pMapName;
	auto It = m_Entries.find(pMapName);
	if(It != m_Entries.end())
		return &It->second.m_Preview;

	SEntry &Entry = m_Entries[pMapName];
	char aPath[IO_MAX_PATH_LENGTH];
	if(FindLocalMap(pMapName, aPath, sizeof(aPath)))
		StartPlan(Entry, aPath);
	else if(OnDdnetServer())
	{
		char aEscaped[256];
		EscapeUrl(aEscaped, pMapName);
		char aUrl[512];
		str_format(aUrl, sizeof(aUrl), "https://ddnet.org/ranks/maps/%s.png", aEscaped);
		std::shared_ptr<IHttpRequest> pRequest = HttpGet(aUrl);
		pRequest->Timeout(CTimeout{8000, 0, 500, 5});
		pRequest->LogProgress(HTTPLOG::FAILURE);
		pRequest->FailOnErrorStatus(false);
		pRequest->MaxResponseSize(8 * 1024 * 1024);
		Entry.m_pRequest = pRequest;
		Entry.m_RequestType = ERequest::DdnetPicture;
		Http()->Run(pRequest);
	}
	else if(OnKogServer())
		Entry.m_WaitKog = true; // KoG: its own map repository, then the archive
	else
		Entry.m_WaitArchive = true; // other servers: the map archive
	return &Entry.m_Preview;
}

void CMapPreviews::OnRender()
{
	if(m_pArchiveListRequest && m_pArchiveListRequest->Done())
	{
		m_ArchiveState = EArchive::Failed;
		if(m_pArchiveListRequest->State() == EHttpState::DONE && m_pArchiveListRequest->StatusCode() == 200)
		{
			unsigned char *pData = nullptr;
			size_t Size = 0;
			m_pArchiveListRequest->Result(&pData, &Size);
			if(pData && Size > 0)
			{
				const std::string Text(reinterpret_cast<const char *>(pData), Size);
				ParseArchiveList(Text.c_str());
				if(m_ArchiveState == EArchive::Ready)
				{
					if(IOHANDLE Handle = Storage()->OpenFile(ARCHIVE_LIST_FILE, IOFLAG_WRITE, IStorage::TYPE_SAVE))
					{
						io_write(Handle, pData, Size);
						io_close(Handle);
					}
				}
			}
		}
		m_pArchiveListRequest = nullptr;
	}

	if(m_pKogListRequest && m_pKogListRequest->Done())
	{
		m_KogState = EArchive::Failed;
		if(m_pKogListRequest->State() == EHttpState::DONE && m_pKogListRequest->StatusCode() == 200)
		{
			unsigned char *pData = nullptr;
			size_t Size = 0;
			m_pKogListRequest->Result(&pData, &Size);
			if(pData && Size > 0)
			{
				const std::string Text(reinterpret_cast<const char *>(pData), Size);
				ParseKogList(Text.c_str());
			}
		}
		m_pKogListRequest = nullptr;
	}

	for(auto &[Name, Entry] : m_Entries)
	{
		if(Entry.m_WaitKog && !Entry.m_pRequest && !Entry.m_pJob)
			UpdateKog(Name, Entry);
		if(Entry.m_WaitArchive && !Entry.m_pRequest && !Entry.m_pJob)
			UpdateArchive(Name, Entry);
		if(Entry.m_pJob && Entry.m_pJob->Done())
		{
			if(Entry.m_pJob->m_Ok)
			{
				CImageInfo Image;
				Image.m_Width = Entry.m_pJob->m_Width;
				Image.m_Height = Entry.m_pJob->m_Height;
				Image.m_Format = CImageInfo::FORMAT_RGBA;
				Image.Allocate();
				std::copy(Entry.m_pJob->m_vPixels.begin(), Entry.m_pJob->m_vPixels.end(), Image.m_pData);
				Entry.m_Preview.m_Width = Image.m_Width;
				Entry.m_Preview.m_Height = Image.m_Height;
				Graphics()->UnloadTexture(&Entry.m_Preview.m_Texture);
				Entry.m_Preview.m_Texture = Graphics()->LoadTextureRawMove(Image, 0, "freedom_map_preview");
				Entry.m_Preview.m_State = STATE_READY;
			}
			else
				Entry.m_Preview.m_State = STATE_MISSING;
			Entry.m_pJob = nullptr;
		}
		if(Entry.m_pRequest && Entry.m_pRequest->Done() && (Entry.m_RequestType == ERequest::ArchiveMap || Entry.m_RequestType == ERequest::KogMap))
		{
			FinishMapDownload(Name, Entry);
			Entry.m_pRequest = nullptr;
			continue;
		}
		if(Entry.m_pRequest && Entry.m_pRequest->Done())
		{
			Entry.m_Preview.m_State = STATE_MISSING;
			if(Entry.m_pRequest->State() == EHttpState::DONE && Entry.m_pRequest->StatusCode() == 200)
			{
				unsigned char *pData = nullptr;
				size_t Size = 0;
				Entry.m_pRequest->Result(&pData, &Size);
				CImageInfo Image;
				int PngliteIncompatible;
				CByteBufferReader Reader(pData, Size);
				if(pData && CImageLoader::LoadPng(Reader, Name.c_str(), Image, PngliteIncompatible))
				{
					if(Image.m_Format != CImageInfo::FORMAT_RGBA)
						ConvertToRgba(Image);
					Entry.m_Preview.m_Width = Image.m_Width;
					Entry.m_Preview.m_Height = Image.m_Height;
					Graphics()->UnloadTexture(&Entry.m_Preview.m_Texture);
					Entry.m_Preview.m_Texture = Graphics()->LoadTextureRawMove(Image, 0, "freedom_map_preview");
					Entry.m_Preview.m_Picture = true;
					Entry.m_Preview.m_State = STATE_READY;
				}
			}
			Entry.m_pRequest = nullptr;
			if(Entry.m_Preview.m_State == STATE_MISSING)
			{
				Entry.m_Preview.m_State = STATE_LOADING; // not on ddnet.org: the map archive
				Entry.m_WaitArchive = true;
			}
		}
	}
}

void CMapPreviews::OnShutdown()
{
	if(m_pArchiveListRequest)
		m_pArchiveListRequest->Abort();
	if(m_pKogListRequest)
		m_pKogListRequest->Abort();
	for(auto &[Name, Entry] : m_Entries)
	{
		if(Entry.m_pRequest)
			Entry.m_pRequest->Abort();
		if(Entry.m_pJob)
			Entry.m_pJob->Abort();
		Graphics()->UnloadTexture(&Entry.m_Preview.m_Texture);
	}
}

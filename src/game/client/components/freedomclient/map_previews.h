#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_MAP_PREVIEWS_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_MAP_PREVIEWS_H

#include <engine/graphics.h>
#include <engine/shared/jobs.h>

#include <game/client/component.h>

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class IHttpRequest;
class IStorage;

// Freedom: previews of maps (the call vote list). A map you have (maps/, downloadedmaps/) is drawn as
// a plan of its game layer (walls, freeze, death, start, finish); on DDNet servers the ddnet.org
// picture is used for maps you don't have. Loaded in the background, kept per map name.
class CMapPreviews : public CComponent
{
public:
	enum EState
	{
		STATE_LOADING = 0,
		STATE_READY,
		STATE_MISSING,
	};
	struct SPreview
	{
		EState m_State = STATE_LOADING;
		IGraphics::CTextureHandle m_Texture;
		int m_Width = 0;
		int m_Height = 0;
		bool m_Picture = false; // a ddnet.org picture, not a plan
	};

	int Sizeof() const override { return sizeof(*this); }
	void OnRender() override;
	void OnShutdown() override;

	// starts loading on the first call for a name
	const SPreview *Get(const char *pMapName);
	// the map name of a vote option like "Kobra by Author | M | 2/3 ★", false when it is no map
	static bool MapNameFromVote(const char *pDescription, char *pName, int NameSize);

private:
	class CPlanJob : public IJob
	{
	public:
		IStorage *m_pStorage = nullptr;
		std::string m_Path;
		std::vector<unsigned char> m_vPixels;
		int m_Width = 0;
		int m_Height = 0;
		bool m_Ok = false;

	protected:
		void Run() override;
	};
	enum class ERequest
	{
		DdnetPicture, // https://ddnet.org/ranks/maps/<name>.png
		ArchiveMap, // the map file from the map archive, saved to downloadedmaps/
		KogMap, // the map file from KoG's own map repository (github.com/KoG-teeworlds/maps)
	};
	struct SEntry
	{
		SPreview m_Preview;
		std::shared_ptr<CPlanJob> m_pJob;
		std::shared_ptr<IHttpRequest> m_pRequest;
		ERequest m_RequestType = ERequest::DdnetPicture;
		bool m_WaitArchive = false; // waits for the archive list or a free download
		bool m_WaitKog = false; // the same with KoG's map list
		std::string m_ArchiveFile;
	};
	std::map<std::string, SEntry> m_Entries;
	std::vector<std::string> m_vDownloadedMaps;
	int64_t m_DownloadedMapsTime = 0;

	// Freedom: heinrich5991's archive of the maps seen on servers (any server, also KoG): its list of
	// "<name>_<sha256>.map" is kept for a week, a map is fetched when its preview is wanted
	enum class EArchive
	{
		None,
		Loading,
		Ready,
		Failed,
	};
	EArchive m_ArchiveState = EArchive::None;
	std::shared_ptr<IHttpRequest> m_pArchiveListRequest;
	std::unordered_map<std::string, std::string> m_ArchiveIndex; // map name -> file
	std::string m_LastWanted; // the preview shown now: only it is downloaded

	bool FindLocalMap(const char *pName, char *pPath, int PathSize);
	bool OnDdnetServer();
	bool OnKogServer();
	bool MapDownloadRunning() const;

	// Freedom: KoG's maps: maps.csv names the folder (the difficulty) of each map
	EArchive m_KogState = EArchive::None;
	std::shared_ptr<IHttpRequest> m_pKogListRequest;
	std::unordered_map<std::string, std::string> m_KogIndex; // map name -> difficulty folder
	void ParseKogList(const char *pText);
	void UpdateKog(const std::string &Name, SEntry &Entry);
	void StartPlan(SEntry &Entry, const char *pPath);
	void LoadArchiveList();
	void ParseArchiveList(const char *pText);
	void UpdateArchive(const std::string &Name, SEntry &Entry);
	void FinishMapDownload(const std::string &Name, SEntry &Entry);
};

#endif

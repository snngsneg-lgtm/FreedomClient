#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_UPDATER_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_UPDATER_H

#include <game/client/component.h>

#include <memory>

class IHttpRequest;

// Freedom: updates from the GitHub releases of Freedom Client. The latest release is checked at the
// start (and with the button of the start menu); when its tag ("v1.1") is newer than
// FREEDOM_CLIENT_VERSION, the client offers it. Windows and Linux download the client binary of the
// release (FreedomClient-windows.exe / FreedomClient-linux) and replace the running one, then restart;
// other systems open the release page.
class CFreedomUpdater : public CComponent
{
public:
	enum EState
	{
		IDLE,
		CHECKING,
		UP_TO_DATE,
		AVAILABLE,
		DOWNLOADING,
		READY, // replaced, restart to use it
		FAILED,
	};

	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnUpdate() override;
	void OnShutdown() override;

	void Check();
	void StartUpdate(); // downloads, or opens the release page where that is not possible
	EState State() const { return m_State; }
	const char *LatestVersion() const { return m_aLatest; }
	const char *Error() const { return m_aError; }
	float Progress() const;
	bool CanSelfUpdate() const { return m_aAssetUrl[0] != '\0'; }

	static int CompareVersions(const char *pA, const char *pB);

private:
	EState m_State = IDLE;
	std::shared_ptr<IHttpRequest> m_pCheck;
	std::shared_ptr<IHttpRequest> m_pDownload;
	char m_aLatest[32] = "";
	char m_aAssetUrl[512] = "";
	char m_aReleaseUrl[256] = "";
	char m_aError[128] = "";

	void FinishCheck();
	void FinishDownload();
};

#endif

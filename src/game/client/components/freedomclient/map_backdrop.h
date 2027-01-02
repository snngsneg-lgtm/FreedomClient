#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_MAP_BACKDROP_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_MAP_BACKDROP_H

#include <engine/graphics.h>

#include <game/client/component.h>

#include <memory>
#include <string>
#include <vector>

class CPicturePlayer;

// Freedom: an own background of the maps instead of the plain color: a gradient of up to five colors or an own picture
// (also animated) from the folder "backgrounds". The sky and the scenery of the map can be left out for it.
class CMapBackdrop : public CComponent
{
public:
	enum
	{
		MODE_OFF = 0,
		MODE_GRADIENT,
		MODE_PICTURE,
	};
	enum
	{
		SHAPE_LINEAR = 0,
		SHAPE_RADIAL,
	};
	// how the picture fits into the window, the same choice as for the wallpaper of Windows
	enum
	{
		FIT_FILL = 0,
		FIT_FIT,
		FIT_STRETCH,
		FIT_TILE,
		FIT_CENTER,
		FIT_SPAN, // over the whole map instead of all screens
		NUM_FITS,
	};
	CMapBackdrop();
	~CMapBackdrop() override;
	int Sizeof() const override { return sizeof(*this); }
	void OnInit() override;
	void OnRender() override;
	void OnShutdown() override;

	// something of its own is drawn: the scenery of the map stays away if that is wanted
	bool IsActive() const;
	bool HidesMapBackground() const;

	const std::vector<std::string> &Pictures() const { return m_vPictures; }
	void UpdatePictures(); // looks into the folder again
	void ReloadPicture() { m_LoadedPicture.clear(); }
	bool PictureFailed() const { return m_Failed; }
	// the preview in the settings, clipped by the caller
	void RenderPreview(float x, float y, float w, float h);

	static constexpr const char *FOLDER = "backgrounds";
	static constexpr int MIN_COLORS = 2;
	static constexpr int MAX_COLORS = 5;
	static unsigned *ColorConfig(int Index); // the setting with this color of the gradient

private:
	class CShownFrame
	{
	public:
		IGraphics::CTextureHandle m_Texture;
		int m_DurationMs = 0;
	};

	std::vector<std::string> m_vPictures;
	std::string m_LoadedPicture; // the file the frames are from (or are being loaded from)
	std::unique_ptr<CPicturePlayer> m_pPlayer; // null once all frames are here
	std::vector<CShownFrame> m_vFrames; // all so far, or only the current one if they are too many
	size_t m_Frame = 0;
	float m_FrameEnd = 0.0f;
	int m_PictureWidth = 0;
	int m_PictureHeight = 0;
	bool m_Failed = false;

	void UpdatePicture();
	void UnloadPicture();
	void RenderGradient(float x, float y, float w, float h);
	void RenderPicture(float x, float y, float w, float h, int Fit, vec2 Look, float Zoom);
	void RenderPictureOnMap(float w, float h);
	void DrawPicture(vec2 Pos, vec2 Size, vec2 UvFrom, vec2 UvTo, bool Repeat);
	static int PictureScan(const char *pName, int IsDir, int StorageType, void *pUser);
};

#endif

#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_PICTURE_WIC_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_PICTURE_WIC_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// Freedom: a picture or the pictures of an animation, one after the other
class IPictureReader
{
public:
	virtual ~IPictureReader() = default;
	virtual bool Next(std::vector<uint8_t> &vPixels, int &DurationMs) = 0; // RGBA, false: that was the last one
	virtual void Rewind() = 0;
	int m_Width = 0;
	int m_Height = 0;
	int m_NumFrames = 0;
};

// With what Windows has for pictures (jpg, png, bmp, animated gif, webp). Null on other systems and for files that aren't
// pictures. The data has to stay until the reader is gone, which has to stay in one thread.
std::unique_ptr<IPictureReader> OpenPictureWic(const void *pData, size_t Size, int MaxDimension);

#endif

#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_SPEC_SELF_VIEW_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_SPEC_SELF_VIEW_H

#include <game/client/component.h>

#include <cstdint>

// Freedom: while spectating (or paused), a square in a corner of the screen shows your own tee and
// what is around it, so you see what happens to you without leaving spec (fc_spec_self_view).
// The server sends your own tee always; other players near you only with /showall, so it is sent
// while the view is shown (fc_spec_self_view_showall).
class CSpecSelfView : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnReset() override;
	void OnRender() override;

private:
	bool m_ShowAllSent = false;
	int64_t m_ShowAllChangeTime = 0;

	void UpdateShowAll(bool Wanted);
};

#endif

#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_EYE_COMFORT_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_EYE_COMFORT_H

#include <game/client/component.h>

// Freedom: "Комфорт для глаз" (fc_eye_comfort): a warm amber filter over the whole screen,
// like the eye comfort shield on phones. Strength: fc_eye_comfort_strength (0..100).
class CEyeComfort : public CComponent
{
public:
	int Sizeof() const override { return sizeof(*this); }
	void OnRender() override;
};

#endif

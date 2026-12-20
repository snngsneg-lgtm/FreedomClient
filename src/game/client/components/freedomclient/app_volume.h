#ifndef GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_APP_VOLUME_H
#define GAME_CLIENT_COMPONENTS_FREEDOMCLIENT_APP_VOLUME_H

// Freedom: the volume of an app's audio sessions on the default output (Windows; elsewhere nothing).
// pAppId is the id of a media session ("Spotify.exe", "Chrome", "MSEdge", "...!Spotify"), matched
// with the executable names of the processes that play sound. Call from a thread with COM set up.
float FreedomAppVolumeGet(const char *pAppId); // 0..1, -1 when no session of the app was found
void FreedomAppVolumeSet(const char *pAppId, float Volume);

#endif

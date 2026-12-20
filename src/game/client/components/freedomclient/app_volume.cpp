#include "app_volume.h"

#if defined(CONF_FAMILY_WINDOWS)

// kept apart from the engine headers: the Windows headers have their own IStorage and more
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <audiopolicy.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace
{
	template<typename T>
	class CComRef
	{
	public:
		T *m_p = nullptr;
		~CComRef()
		{
			if(m_p)
				m_p->Release();
		}
		T **Put() { return &m_p; }
		void **PutVoid() { return reinterpret_cast<void **>(&m_p); }
		T *operator->() const { return m_p; }
	};

	std::string AppKey(std::string Id)
	{
		const size_t Bang = Id.rfind('!');
		if(Bang != std::string::npos)
			Id = Id.substr(Bang + 1);
		const size_t Slash = Id.find_last_of("\\/");
		if(Slash != std::string::npos)
			Id = Id.substr(Slash + 1);
		for(char &c : Id)
			c = (char)std::tolower((unsigned char)c);
		if(Id.size() > 4 && Id.compare(Id.size() - 4, 4, ".exe") == 0)
			Id.resize(Id.size() - 4);
		if(Id == "308046b0af4a39cb") // Firefox
			Id = "firefox";
		return Id;
	}

	// the full path of a process' executable, lower case
	std::string ProcessPath(DWORD ProcessId)
	{
		std::string Path;
		HANDLE Process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, ProcessId);
		if(!Process)
			return Path;
		wchar_t aPath[MAX_PATH];
		DWORD Size = MAX_PATH;
		if(QueryFullProcessImageNameW(Process, 0, aPath, &Size))
		{
			char aUtf8[MAX_PATH * 3];
			const int Length = WideCharToMultiByte(CP_UTF8, 0, aPath, (int)Size, aUtf8, sizeof(aUtf8) - 1, nullptr, nullptr);
			if(Length > 0)
				Path.assign(aUtf8, Length);
		}
		CloseHandle(Process);
		for(char &c : Path)
			c = (char)std::tolower((unsigned char)c);
		return Path;
	}

	// the words of an app id that can be found in the path of its program ("Yandex.XYZ" -> "yandex")
	std::vector<std::string> AppWords(const char *pAppId)
	{
		static const char *const s_apIgnore[] = {"desktop", "music", "player", "media", "microsoft", "windows", "apps", "client", "audio", "video", "users", "program", "files", "local", "roaming", "appdata"};
		std::vector<std::string> vWords;
		std::string Word;
		const std::string Id = pAppId ? pAppId : "";
		for(size_t i = 0; i <= Id.size(); ++i)
		{
			const char c = i < Id.size() ? (char)std::tolower((unsigned char)Id[i]) : '\0';
			if(std::isalnum((unsigned char)c))
			{
				Word += c;
				continue;
			}
			bool Ignored = Word.size() < 4;
			for(const char *pIgnore : s_apIgnore)
				Ignored = Ignored || Word == pIgnore;
			if(!Ignored)
				vWords.push_back(Word);
			Word.clear();
		}
		return vWords;
	}

	template<typename TFunc>
	void ForEachAppSession(const char *pAppId, TFunc &&Func)
	{
		const std::string App = AppKey(pAppId ? pAppId : "");
		if(App.size() < 3)
			return;
		const std::vector<std::string> vWords = AppWords(pAppId);
		CComRef<IMMDeviceEnumerator> Enumerator;
		if(FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), Enumerator.PutVoid())))
			return;
		CComRef<IMMDevice> Device;
		if(FAILED(Enumerator->GetDefaultAudioEndpoint(eRender, eMultimedia, Device.Put())))
			return;
		CComRef<IAudioSessionManager2> Manager;
		if(FAILED(Device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr, Manager.PutVoid())))
			return;
		CComRef<IAudioSessionEnumerator> Sessions;
		if(FAILED(Manager->GetSessionEnumerator(Sessions.Put())))
			return;
		int Count = 0;
		Sessions->GetCount(&Count);
		for(int i = 0; i < Count; ++i)
		{
			CComRef<IAudioSessionControl> Control;
			if(FAILED(Sessions->GetSession(i, Control.Put())))
				continue;
			CComRef<IAudioSessionControl2> Control2;
			DWORD ProcessId = 0;
			if(FAILED(Control->QueryInterface(__uuidof(IAudioSessionControl2), Control2.PutVoid())) || FAILED(Control2->GetProcessId(&ProcessId)) || ProcessId == 0)
				continue;
			if(ProcessId == GetCurrentProcessId())
				continue;
			const std::string Path = ProcessPath(ProcessId);
			if(Path.empty())
				continue;
			const std::string Process = AppKey(Path);
			bool Match = Process == App || (Process.size() >= 3 && App.find(Process) != std::string::npos) || Process.find(App) != std::string::npos;
			for(const std::string &Word : vWords)
				Match = Match || Path.find(Word) != std::string::npos;
			if(!Match)
				continue;
			CComRef<ISimpleAudioVolume> Volume;
			if(SUCCEEDED(Control->QueryInterface(__uuidof(ISimpleAudioVolume), Volume.PutVoid())))
				Func(Volume.m_p);
		}
	}
}

float FreedomAppVolumeGet(const char *pAppId)
{
	float Result = -1.0f;
	ForEachAppSession(pAppId, [&](ISimpleAudioVolume *pVolume) {
		float Value = 0.0f;
		if(Result < 0.0f && SUCCEEDED(pVolume->GetMasterVolume(&Value)))
			Result = Value;
	});
	return Result;
}

void FreedomAppVolumeSet(const char *pAppId, float Volume)
{
	const float Value = std::clamp(Volume, 0.0f, 1.0f);
	ForEachAppSession(pAppId, [&](ISimpleAudioVolume *pVolume) { pVolume->SetMasterVolume(Value, nullptr); });
}

#else

float FreedomAppVolumeGet(const char *pAppId)
{
	(void)pAppId;
	return -1.0f;
}

void FreedomAppVolumeSet(const char *pAppId, float Volume)
{
	(void)pAppId;
	(void)Volume;
}

#endif

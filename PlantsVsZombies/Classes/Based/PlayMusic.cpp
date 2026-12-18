/**
 *Copyright (c) 2020 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.4.24
 *Email: 2117610943@qq.com
 */

#include "PlayMusic.h"
#include "AudioEngine.h"
#include "GlobalVariable.h"

using namespace cocos2d::experimental;

void PlayMusic::playMusic(const std::string& musicName, const bool isControlVolume)
{
	auto& musicPath = Global::getInstance()->userInformation->getMusicPath();
	auto it = musicPath.find(musicName);
	if (it == musicPath.end())
	{
		CCLOG("PlayMusic: music key \"%s\" not found in MusicPath.xml", musicName.c_str());
		return;
	}
	if (isControlVolume)
	{
		if (Global::getInstance()->userInformation->getSoundEffectVolume() > 0)
		{
			AudioEngine::setVolume(AudioEngine::play2d(it->second),
				Global::getInstance()->userInformation->getSoundEffectVolume());
		}
	}
	else
	{
		AudioEngine::play2d(it->second);
	}
}

int PlayMusic::playMusic(const std::string& musicName, const int)
{
	auto& musicPath = Global::getInstance()->userInformation->getMusicPath();
	auto it = musicPath.find(musicName);
	if (it == musicPath.end())
	{
		CCLOG("PlayMusic: music key \"%s\" not found in MusicPath.xml", musicName.c_str());
		return -1;
	}
	return AudioEngine::play2d(it->second);
}

int PlayMusic::changeBgMusic(const std::string& _musicName, bool _loop)
{
	/* 暂停先前的背景音乐 */
	for (auto sp : Global::getInstance()->userInformation->getBackgroundMusic())
	{
		AudioEngine::stop(sp);
	}
	Global::getInstance()->userInformation->getBackgroundMusic().clear();

	/* 播放新的背景音乐 */
	auto& musicPath = Global::getInstance()->userInformation->getMusicPath();
	auto it = musicPath.find(_musicName);
	if (it == musicPath.end())
	{
		CCLOG("PlayMusic: music key \"%s\" not found in MusicPath.xml", _musicName.c_str());
		return -1;
	}
	int AudioID = AudioEngine::play2d(it->second, _loop);
	AudioEngine::setVolume(AudioID, Global::getInstance()->userInformation->getBackGroundMusicVolume());

	Global::getInstance()->userInformation->getBackgroundMusic().push_back(AudioID);

	return AudioID;
}

void PlayMusic::setMusicVolume(const int audioId)
{
	AudioEngine::setVolume(audioId, Global::getInstance()->userInformation->getSoundEffectVolume());
}

void PlayMusic::stopMusic()
{
	AudioEngine::pauseAll();
}

void PlayMusic::resumeMusic()
{
	AudioEngine::resumeAll();
}

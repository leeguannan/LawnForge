/**
 *Copyright (c) 2019 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.4.20
 *Emal: 2117610943@qq.com
 */

#pragma once
#include "cocos2d.h"
#include "json/writer.h"
#include "json/document.h"
#include "json/stringbuffer.h"

#include <string>
#include "base/CCDirector.h"

//#define DEBUG 
//#define DLLTEST

using namespace rapidjson;
using namespace cocos2d;
using namespace std;

class Global;
enum class openUserDataReturnType
{
    FileExistError = 1,
    FileExistCorrect,
    FileNotExist
};

struct GSScene
{
    GSScene() :
        scene(nullptr),
        worldId(0),
        levelId(0)
    {}
    Scene* scene;
    int worldId;
    int levelId;
};

class UserData :public Director
{
public:
    static UserData* getInstance();
    void flushUserData();
    void flushLevelData();
    void flushSurvivalData();

    void caveUserData(const char* key, double value);
    void caveUserData(const char* key, bool value);
    void caveUserData(const char* key, const char* value);
    void caveUserData(const char* key, int value);

    void caveLevelData(const char* key);
    void openLevelData(const char* key);
    bool isHaveLevelData(const char* key);

    void caveSurvivalData(const char* key);
    void openSurvivalData(const char* key);
    bool isHaveSurvivalData(const char* key);

    void openLevelPlantsData(const char* key);
    void openLevelZombiesData(const char* key);
    void openLevelSelectCardData(const char* key);
    void openLevelSunData(const char* key);
    void openLevelCoinData(const char* key);
    void openLevelCarData(const char* key);
    void openLevelBulletData(const char* key);
    void openLevelOtherData(const char* key);
    void openSurvivalOtherData(const char* key);

    void removeLevelData(const char* key);

    int openIntUserData(const char* key);
    double openDoubleUserData(const char* key);
    bool openBoolUserData(const char* key);
    const char* openStringUserData(const char* key);

    void createNewUserDataDocument();
    void createNewLevelDataDocument();
    void setAnewReadData(const bool newRead);

private:
    UserData();
    ~UserData();
    string getUserDataFileName();
    string getLevelDataFileName();
    string getSurvivalDataFileName();
    openUserDataReturnType openUserData();
    openUserDataReturnType openLevelData();
    openUserDataReturnType openSurvivalData();

    bool isHaveMember(const char* key);
    bool readLevelData();

    void caveLevelPlantsData(const char* key);
    void caveLevelZombiesData(const char* key);
    void caveLevelSelectPlantsData(const char* key);
    void caveLevelSunData(const char* key);
    void caveLevelCoinData(const char* key);
    void caveLevelCarData(const char* key);
    void caveLevelBulletData(const char* key);
    void caveLevelOtherData(const char* key);
    void caveSurvivalOtherData(const char* key);

    void replaceScene();
#ifndef DLLTEST
    string encryption(string& str);
    string decryption(string& str);
#endif // !DLLTEST

private:
    Document* _userDataDocument;
    Document* _levelDataDocument;
    FileUtils* _fileUtils;
    Global* _global;
    string _userData;
    string _levelData;
    bool _isAnewReadData;
    vector<GSScene*>_gsScene;
    static UserData* _instance;
};
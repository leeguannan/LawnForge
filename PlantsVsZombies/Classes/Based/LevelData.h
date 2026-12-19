#pragma once
#include "cocos2d.h"
#include "json/writer.h"
#include "json/document.h"
#include "json/stringbuffer.h"
#include "Based/ZombieTypeCompat.h"

using namespace std;
using namespace cocos2d;
using namespace rapidjson;

class LevelData;

class OpenLevelData
{
public:
	/**
	 *单例
	 */
	static OpenLevelData* getInstance();

	/**
	 *打开关卡数据
	 */
	bool openLevelsData(const string& worlddata);

	/*
	 *解密关卡数据
	 */
	void decrypt(char* cSrc, char* cDest);
	void decrypt(string& cSrc, char* cDest);

	/**
	 *获取所有关卡数据
	 */
	Document* getDocument();

	/**
	 *创建某一个关卡数据
	 */
	void createLevelData(const int level, const char* levelName);

	/**
	 *读取某一个关卡
	 */
	LevelData* readLevelData(const int level);

	/**
	 *设置关卡数
	 */
	void setLevelNumber(const int levelNumber);

	/**
	 *获取关卡数
	 */
	int getLevelNumber() const;

	/**
	 *最近一次成功打开的关卡文档中 ZombiesType 使用的编号体系
	 */
	LevelZombieSchema getZombieSchema() const { return _zombieSchema; }

	/**
	 *最近一次 openLevelsData 打开的关卡文件名
	 */
	const string& getWorldDataFile() const { return _worldDataFile; }

	/**
	 *调用方请求打开的文件路径（修复后仍保留原始请求路径，便于审计）
	 */
	const string& getRequestedWorldDataFile() const { return _requestedWorldDataFile; }

	/**
	 *最近一次打开时进行的兼容修复说明；未修复时为空
	 */
	const string& getCompatibilityNote() const { return _compatibilityNote; }

	/**
	 *最近一次 openLevelsData 的结果说明（成功时为空）
	 */
	const string& getLastError() const { return _lastError; }
	/**
	 * 最近一次 openLevelsData 解析出的文档内关卡数量（Level_* 条目数）
	 */
	size_t getLevelDataCount() const { return _documentLevelCount; }

	/**
	 初始化
	 */
	void documentInit();

private:
	OpenLevelData():_document(new Document), _levelNumber(-1), _documentLevelCount(0), _zombieSchema(LevelZombieSchema::Legacy14), _lastOpenOk(false)
	{
		_document->SetNull();
	}
	~OpenLevelData() {}

private:
	static OpenLevelData* _instance;
	Document* _document;
	map<int, LevelData*>_levelData;
	int _levelNumber;
	size_t _documentLevelCount;
	LevelZombieSchema _zombieSchema;
	string _worldDataFile;
	string _requestedWorldDataFile;
	string _compatibilityNote;
	string _lastError;
	bool _lastOpenOk;
};

struct MyPoint
{
	MyPoint():x(0),y(0){}
	int x, y;
};

class LevelData
{
public:
	bool readLevelData(const char* LevelName);
	bool getZombiesVisible() const { return _zombiesIsVisible; }
	bool getZombiesIsSmall() const { return _zombiesIsSmall; }
	bool getZombiesIsBig() const { return _zombiesIsBig; }
	bool getIsNoPlants() const { return _isNoPlants; }
	int getZombiesFrequency() const { return _zombiesFrequency; }
	int getCoinNumbers() const { return _coinNumbers; }
	int getAtLeastSunNumbers() const { return _atLeastSunNumbers; }
	int getFlowerPosition() const { return _flowerPosition; }
	int getCarNumbers() const { return _carNumbers; }
	int getUsePlantsNumbers() const { return _usePlantsNumbers; }
	int getFirstFrequencyTime() const { return _firstFrequencyTime; }
	float getUserLostPosition() const { return _userLose; }
	vector<int>& getGameType() { return _gameType; }

	/**
	 *已映射为引擎 ZombiesType 整数值(1..14)的僵尸类型列表，与原始列表下标一一对应；
	 *无法映射的原始编号对应位置为 0。
	 */
	vector<int>& getZombiesType() { return _zombiesType; }

	/**
	 *关卡文件中 ZombiesType 字段的原始整数列表（新版 1..43 或旧版 1..14）
	 */
	const vector<int>& getRawZombiesType() const { return _rawZombiesType; }
	vector<int>& getZombiesNumbers() { return _zombiesNumbers; }
	vector<int>& getMunchZombiesFrequency() { return _munchZombiesFrequency; }
	vector<MyPoint>& getNoPlantsPosition() { return _noPlantsPosition; }
	vector<vector<int> >& getZombiesTypeProbabilityFrequency() { return _zombiesTypeProbabilityFrequency; }

	/**
	 *本关卡 JSON 的 ZombiesType 编号体系
	 */
	LevelZombieSchema getZombieSchema() const { return _zombieSchema; }

	/**
	 *关卡名（如 "Level_1"）
	 */
	const string& getLevelName() const { return _levelName; }

	/**
	 *结构解析是否成功（关卡存在于当前文档且字段类型正确）
	 */
	bool isParsed() const { return _parsed; }

	/**
	 *数据是否可安全进入战斗：解析成功、波次配置完整、每波有效僵尸概率之和 > 0、
	 *且所有僵尸类型都能映射到引擎可实例化的类型。不满足时 getValidationErrors() 给出原因。
	 */
	bool isPlayable() const { return _parsed && _validationErrors.empty(); }

	const vector<string>& getValidationErrors() const { return _validationErrors; }
	const string& getFirstValidationError() const { static const string kEmpty; return _validationErrors.empty() ? kEmpty : _validationErrors.front(); }

	/**
	 *形如 "43:GargantuarZombies->SnowZombies(雪人僵尸)" 的类型列表说明
	 */
	string getZombiesTypeDescription() const;

CC_CONSTRUCTOR_ACCESS:
	LevelData();
	~LevelData();

private:
	void reset();
	void setGameTypes(const char* LevelName);
	void validate();
	void appendValidationError(const string& text);

private:
	bool _isEncryption;                                              /* 是否加密 */
	bool _zombiesIsVisible;                                          /* 僵尸是否隐身 */
    bool _zombiesIsSmall;                                            /* 是否是小僵尸 */
	bool _zombiesIsBig;                                              /* 是否是巨人僵尸 */
	bool _isNoPlants;                                                /* 是否不可种植 */
	int _zombiesFrequency;                                           /* 僵尸总波数 */
	int _coinNumbers;                                                /* 金币数 */
	int _atLeastSunNumbers;                                          /* 至少产生的阳光数 */
	int _flowerPosition;                                             /* 花坛位置 */
	int _carNumbers;                                                 /* 小车数量 */
	int _usePlantsNumbers;                                           /* 使用植物数量 */
	int _firstFrequencyTime;                                         /* 第一波僵尸出现时间 */
	float _userLose;                                                 /* 玩家失败 */
	vector<int>_gameType;                                            /* 游戏类型 */
    vector<int>_zombiesType;                                         /* 僵尸类型（已映射为引擎枚举整数） */
	vector<int>_rawZombiesType;                                      /* 僵尸类型（关卡文件原始整数） */
	vector<int>_zombiesNumbers;                                      /* 僵尸数 */
	vector<int>_munchZombiesFrequency;                               /* 多僵尸波数 */
	vector<vector<int> >_zombiesTypeProbabilityFrequency;            /* 每一波每种僵尸出现的概率 */
	vector<MyPoint>_noPlantsPosition;                                /* 不可以种植的地方 */
	Document* _document;
	LevelZombieSchema _zombieSchema;                                 /* 本关卡编号体系 */
	string _levelName;                                               /* 关卡名 */
	bool _parsed;                                                    /* 结构解析成功 */
	vector<string> _validationErrors;                                /* 数据健壮性校验错误 */
};

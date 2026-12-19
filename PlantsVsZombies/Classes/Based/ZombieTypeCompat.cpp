#include "Based/ZombieTypeCompat.h"

namespace
{
	/* 旧引擎（本仓库 ZombiesType 枚举）的 14 类僵尸 */
	struct EngineTypeInfo
	{
		int engineType;
		const char* name;
		const char* chineseName;
	};

	const EngineTypeInfo kEngineTypes[] = {
		{ 1,  "CommonZombies",         "普通僵尸" },
		{ 2,  "ConeZombies",           "路障僵尸" },
		{ 3,  "BucketZombies",         "铁桶僵尸" },
		{ 4,  "CommonDoorZombies",     "铁栅门僵尸" },
		{ 5,  "ConeDoorZombies",       "路障铁栅门僵尸" },
		{ 6,  "BucketDoorZombies",     "铁桶铁栅门僵尸" },
		{ 7,  "LmpZombies",            "小鬼僵尸" },
		{ 8,  "CommonFlagZombies",     "普通旗帜僵尸" },
		{ 9,  "ConeFlagZombies",       "路障旗帜僵尸" },
		{ 10, "BucketFlagZombies",     "铁桶旗帜僵尸" },
		{ 11, "CommonDoorFlagZombies", "铁栅门旗帜僵尸" },
		{ 12, "ConeDoorFlagZombies",   "路障铁栅门旗帜僵尸" },
		{ 13, "BucketDoorFlagZombies", "铁桶铁栅门旗帜僵尸" },
		{ 14, "SnowZombies",           "雪人僵尸" },
	};

	/*
	 * 新版资源包（上游 2101 分支 LZZombies.h，1..43）到旧引擎 14 类的映射。
	 * 规则：
	 *  1. 同名同职能 -> 精确对应（1/5/7/8/9/10/11/12/13/20/21/29/30/32/36/37）。
	 *  2. 新版旗帜类 -> 旧引擎对应护甲档位的旗帜类。
	 *  3. 只有头部护盾（路障/木桶/铁桶/骨盾/砖盾）-> 按有效血量就近映射到旧 Cone(800) 或 Bucket(1400)。
	 *  4. 只有身体护盾（纱门/报纸/铁门/铁板/石板）-> 旧引擎唯一的身体护盾类 CommonDoorZombies。
	 *  5. 头+身双护盾 -> 按头部护甲档位映射到 ConeDoor(2000) 或 BucketDoor(2600)；骨/砖/石板双盾取最重的 BucketDoor。
	 *  6. BalloonZombies（300HP 无护盾飞行）-> CommonZombies（旧引擎无飞行类，取无护盾基础型）。
	 *  7. GargantuarZombies（6000HP 无护盾慢速巨人）-> SnowZombies（旧引擎唯一无护盾、高血量、慢速的重型特殊僵尸）。
	 */
	struct ExtendedTypeMapping
	{
		int rawId;
		const char* rawName;
		int engineType;
	};

	const ExtendedTypeMapping kExtendedMappings[] = {
		{ 1,  "CommonZombies",          1  }, /* 精确 */
		{ 2,  "CommonFlagZombies",      8  }, /* 普通旗帜 */
		{ 3,  "LmpZombies",             7  }, /* 精确 */
		{ 4,  "BalloonZombies",         1  }, /* 无护盾基础型（无飞行类可映射） */
		{ 5,  "ConeZombies",            2  }, /* 精确 */
		{ 6,  "ConeZombies3",           2  }, /* 头盾 600 */
		{ 7,  "ConeFlagZombies",        9  }, /* 精确（旗帜） */
		{ 8,  "DoorZombies",            4  }, /* 身体护盾 600 */
		{ 9,  "NewspaperZombies",       4  }, /* 身体护盾 600 */
		{ 10, "ConeZombies4",           2  }, /* 头盾 800 */
		{ 11, "ConeZombies2",           2  }, /* 头盾 800 */
		{ 12, "WoodZombies3",           2  }, /* 头盾 800，有效血量 1000 -> Cone 800 */
		{ 13, "DoorZombies2",           4  }, /* 身体护盾 800 */
		{ 14, "WoodZombies2",           3  }, /* 头盾 1000，有效血量 1200 -> Bucket 1400 */
		{ 15, "StrongNewspaperZombies", 4  }, /* 身体护盾 1000 */
		{ 16, "WoodZombies",            3  }, /* 头盾 1000，有效血量 1200 -> Bucket 1400 */
		{ 17, "DoorZombies3",           4  }, /* 身体护盾 1000 */
		{ 18, "CommonDoorZombies",      4  }, /* 精确 */
		{ 19, "CommonDoorFlagZombies",  11 }, /* 精确（旗帜） */
		{ 20, "BucketZombies",          3  }, /* 精确 */
		{ 21, "BucketFlagZombies",      10 }, /* 精确（旗帜） */
		{ 22, "BucketZombies2",         3  }, /* 头盾 1400 */
		{ 23, "BucketZombies3",         3  }, /* 头盾 1400 */
		{ 24, "BucketZombies4",         3  }, /* 头盾 1400 */
		{ 25, "BucketZombies5",         3  }, /* 头盾 1400 */
		{ 26, "BonesZombies2",          3  }, /* 头盾 1400 */
		{ 27, "DoorZombies4",           4  }, /* 身体护盾 1600 */
		{ 28, "BucketZombies6",         3  }, /* 头盾 1600 */
		{ 29, "ConeDoorZombies",        5  }, /* 精确 */
		{ 30, "ConeDoorFlagZombies",    12 }, /* 精确（旗帜） */
		{ 31, "BonesZombies",           3  }, /* 头盾 1800 */
		{ 32, "SnowZombies",            14 }, /* 精确 */
		{ 33, "DoorZombies5",           4  }, /* 身体护盾 2000 */
		{ 34, "BrickZombies",           3  }, /* 头盾 2000 */
		{ 35, "BrickZombies2",          3  }, /* 头盾 2000 */
		{ 36, "BucketDoorZombies",      6  }, /* 精确 */
		{ 37, "BucketDoorFlagZombies",  13 }, /* 精确（旗帜） */
		{ 38, "Bucket4Door4Zombies",    6  }, /* 头盾 1300 + 身盾 1600 */
		{ 39, "NewspaperBrickZombies",  6  }, /* 头盾 2000 + 身盾 1000 */
		{ 40, "Brick2Door3Zombies",     6  }, /* 头盾 2000 + 身盾 1000 */
		{ 41, "BonesDoor5Zombies",      6  }, /* 头盾 1800 + 身盾 2000 */
		{ 42, "BrickDoor5Zombies",      6  }, /* 头盾 2000 + 身盾 2000 */
		{ 43, "GargantuarZombies",      14 }, /* 无护盾高血量慢速巨人 -> 旧引擎唯一无护盾重型特殊僵尸 */
	};

	const ExtendedTypeMapping* findExtended(int rawId)
	{
		for (const auto& item : kExtendedMappings)
		{
			if (item.rawId == rawId) return &item;
		}
		return nullptr;
	}

	const EngineTypeInfo* findEngine(int engineType)
	{
		for (const auto& item : kEngineTypes)
		{
			if (item.engineType == engineType) return &item;
		}
		return nullptr;
	}
}

namespace ZombieTypeCompat
{
	LevelZombieSchema detectSchema(const std::vector<int>& allRawTypeIds)
	{
		for (int id : allRawTypeIds)
		{
			if (id > kLegacyTypeCount) return LevelZombieSchema::Extended43;
		}
		return LevelZombieSchema::Legacy14;
	}

	int toEngineType(int rawId, LevelZombieSchema schema)
	{
		if (schema == LevelZombieSchema::Legacy14)
		{
			return (rawId >= 1 && rawId <= kLegacyTypeCount) ? rawId : 0;
		}
		const ExtendedTypeMapping* item = findExtended(rawId);
		return item ? item->engineType : 0;
	}

	bool isKnownRawType(int rawId, LevelZombieSchema schema)
	{
		return toEngineType(rawId, schema) > 0;
	}

	const char* schemaName(LevelZombieSchema schema)
	{
		return schema == LevelZombieSchema::Extended43 ? "Extended43(new 1..43)" : "Legacy14(old 1..14)";
	}

	const char* rawName(int rawId, LevelZombieSchema schema)
	{
		if (schema == LevelZombieSchema::Extended43)
		{
			const ExtendedTypeMapping* item = findExtended(rawId);
			return item ? item->rawName : "Unknown";
		}
		const EngineTypeInfo* info = findEngine(rawId);
		return info ? info->name : "Unknown";
	}

	const char* engineName(int engineType)
	{
		const EngineTypeInfo* info = findEngine(engineType);
		return info ? info->name : "Unknown";
	}

	const char* engineNameChinese(int engineType)
	{
		const EngineTypeInfo* info = findEngine(engineType);
		return info ? info->chineseName : "Unknown";
	}

	std::string describe(int rawId, LevelZombieSchema schema)
	{
		int engineType = toEngineType(rawId, schema);
		std::string result = std::to_string(rawId);
		result += ":";
		result += rawName(rawId, schema);
		if (engineType <= 0)
		{
			result += "->UNMAPPED";
			return result;
		}
		result += "->";
		result += engineName(engineType);
		result += "(";
		result += engineNameChinese(engineType);
		result += ")";
		return result;
	}
}

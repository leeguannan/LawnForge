#pragma once
#include <cstddef>
#include <string>
#include <vector>

/* 关卡数据中 ZombiesType 字段使用的编号体系 */
enum class LevelZombieSchema
{
	Legacy14 = 1,     /* 旧版枚举：1..14 直接等于引擎的 ZombiesType */
	Extended43 = 2    /* 新版资源包枚举：1..43（与上游 2101 分支 LZZombies.h 一致），需要映射到旧引擎 14 类 */
};

/* 关卡数据 ZombiesType 编号与引擎 ZombiesType 的兼容层 */
namespace ZombieTypeCompat
{
	const int kLegacyTypeCount = 14;
	const int kExtendedTypeCount = 43;

	/* 按整份关卡文档中出现过的全部类型编号探测编号体系：存在 >14 的编号即为新版 43 类体系 */
	LevelZombieSchema detectSchema(const std::vector<int>& allRawTypeIds);

	/* 把关卡数据里的原始编号映射成引擎 ZombiesType 的整数值(1..14)；无法映射返回 0 */
	int toEngineType(int rawId, LevelZombieSchema schema);

	/* 原始编号在该编号体系里是否为已知僵尸（含可映射的新版类型） */
	bool isKnownRawType(int rawId, LevelZombieSchema schema);

	const char* schemaName(LevelZombieSchema schema);

	/* 新版原始编号对应的上游类名，未知返回 "Unknown" */
	const char* rawName(int rawId, LevelZombieSchema schema);

	/* 引擎类型整数对应的类名 / 中文名，未知返回 "Unknown" */
	const char* engineName(int engineType);
	const char* engineNameChinese(int engineType);

	/* 形如 "43:GargantuarZombies->SnowZombies(雪人僵尸)"，用于关卡日志与审计 */
	std::string describe(int rawId, LevelZombieSchema schema);
}

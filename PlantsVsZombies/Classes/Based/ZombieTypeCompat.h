#pragma once
#include <string>
#include <vector>
enum class LevelZombieSchema { Legacy14 = 1, Extended43 = 2 };
namespace ZombieTypeCompat
{
	const int kLegacyTypeCount = 14;
	const int kExtendedTypeCount = 43;
	LevelZombieSchema detectSchema(const std::vector<int>& allRawTypeIds);
	int toEngineType(int rawId, LevelZombieSchema schema);
	bool isKnownRawType(int rawId, LevelZombieSchema schema);
	const char* schemaName(LevelZombieSchema schema);
	const char* rawName(int rawId, LevelZombieSchema schema);
	const char* engineName(int engineType);
	const char* engineNameChinese(int engineType);
	std::string describe(int rawId, LevelZombieSchema schema);
}

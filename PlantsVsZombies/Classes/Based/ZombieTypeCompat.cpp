#include "Based/ZombieTypeCompat.h"
namespace {
	struct Info { int id; const char* name; const char* zh; };
	const Info kTypes[] = {
		{ 1, "CommonZombies", "普通僵尸" },
		{ 2, "CommonFlagZombies", "旗帜僵尸" },
		{ 3, "LmpZombies", "小鬼僵尸" },
		{ 4, "BalloonZombies", "气球僵尸" },
		{ 5, "ConeZombies", "路障僵尸" },
		{ 6, "ConeZombies3", "路障僵尸·三伤" },
		{ 7, "ConeFlagZombies", "路障旗帜僵尸" },
		{ 8, "DoorZombies", "铁栅门僵尸" },
		{ 9, "NewspaperZombies", "报纸僵尸" },
		{ 10, "ConeZombies4", "路障僵尸·四伤" },
		{ 11, "ConeZombies2", "路障僵尸·二伤" },
		{ 12, "WoodZombies3", "木盾僵尸·三伤" },
		{ 13, "DoorZombies2", "铁栅门僵尸·二伤" },
		{ 14, "WoodZombies2", "木盾僵尸·二伤" },
		{ 15, "StrongNewspaperZombies", "强化报纸僵尸" },
		{ 16, "WoodZombies", "木盾僵尸" },
		{ 17, "DoorZombies3", "铁栅门僵尸·三伤" },
		{ 18, "CommonDoorZombies", "铁栅门僵尸·四级" },
		{ 19, "CommonDoorFlagZombies", "铁栅门旗帜僵尸" },
		{ 20, "BucketZombies", "铁桶僵尸" },
		{ 21, "BucketFlagZombies", "铁桶旗帜僵尸" },
		{ 22, "BucketZombies2", "铁桶僵尸·二伤" },
		{ 23, "BucketZombies3", "铁桶僵尸·三伤" },
		{ 24, "BucketZombies4", "铁桶僵尸·四伤" },
		{ 25, "BucketZombies5", "铁桶僵尸·五伤" },
		{ 26, "BonesZombies2", "骨盾僵尸·二伤" },
		{ 27, "DoorZombies4", "铁栅门僵尸·四伤" },
		{ 28, "BucketZombies6", "铁桶僵尸·六伤" },
		{ 29, "ConeDoorZombies", "路障铁栅门僵尸" },
		{ 30, "ConeDoorFlagZombies", "路障铁栅门旗帜僵尸" },
		{ 31, "BonesZombies", "骨盾僵尸" },
		{ 32, "SnowZombies", "雪人僵尸" },
		{ 33, "DoorZombies5", "铁栅门僵尸·五伤" },
		{ 34, "BrickZombies", "砖盾僵尸" },
		{ 35, "BrickZombies2", "砖盾僵尸·二伤" },
		{ 36, "BucketDoorZombies", "铁桶铁栅门僵尸" },
		{ 37, "BucketDoorFlagZombies", "铁桶铁栅门旗帜僵尸" },
		{ 38, "Bucket4Door4Zombies", "铁桶四级铁栅门四级僵尸" },
		{ 39, "NewspaperBrickZombies", "报纸砖盾僵尸" },
		{ 40, "Brick2Door3Zombies", "砖盾二伤铁栅门三级僵尸" },
		{ 41, "BonesDoor5Zombies", "骨盾铁栅门五级僵尸" },
		{ 42, "BrickDoor5Zombies", "砖盾铁栅门五级僵尸" },
		{ 43, "GargantuarZombies", "巨人僵尸" },
	};
	const Info* find(int id) { for (const auto& x : kTypes) if (x.id == id) return &x; return nullptr; }
}
namespace ZombieTypeCompat {
	LevelZombieSchema detectSchema(const std::vector<int>&) { return LevelZombieSchema::Extended43; }
	int toEngineType(int rawId, LevelZombieSchema) { return find(rawId) ? rawId : 0; }
	bool isKnownRawType(int rawId, LevelZombieSchema schema) { return toEngineType(rawId, schema) > 0; }
	const char* schemaName(LevelZombieSchema schema) { return schema == LevelZombieSchema::Extended43 ? "Extended43(new 1..43)" : "Legacy14(old 1..14)"; }
	const char* rawName(int rawId, LevelZombieSchema) { const auto* x=find(rawId); return x ? x->name : "Unknown"; }
	const char* engineName(int id) { const auto* x=find(id); return x ? x->name : "Unknown"; }
	const char* engineNameChinese(int id) { const auto* x=find(id); return x ? x->zh : "Unknown"; }
	std::string describe(int rawId, LevelZombieSchema) {
		const auto* x=find(rawId); std::string r=std::to_string(rawId)+":";
		if(!x) return r+"Unknown->UNMAPPED";
		return r+x->name+"->"+x->name+"("+x->zh+")";
	}
}

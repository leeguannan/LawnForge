/**
 *Copyright (c) 2020 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.12.18
 *Email: 2117610943@qq.com
 */

#include "PlantConfigRegistry.h"
#include "json/document.h"
#include <stdexcept>
#include <set>
#include <cstdio>

namespace
{
    PlantConfig makeConfig(PlantsType type, const char* id, const char* cardImage, const char* icon,
        const char* spineKey, const char* anim, const char* skin, float scale,
        const cocos2d::Color3B& color, int sun, float cooldown, bool zeroCooldown)
    {
        PlantConfig cfg;
        cfg.type = type;
        cfg.id = id;
        cfg.cardImageName = cardImage;
        cfg.cardIconName = icon;
        cfg.spineAssetKey = spineKey;
        cfg.previewAnimName = anim;
        cfg.previewSkinName = skin;
        cfg.previewScale = scale;
        cfg.cardColor = color;
        cfg.sunCost = sun;
        cfg.cooldownSeconds = cooldown;
        cfg.zeroInitialCooldown = zeroCooldown;
        return cfg;
    }
}

const PlantConfigRegistry& PlantConfigRegistry::getInstance()
{
    return getMutableInstance();
}

PlantConfigRegistry& PlantConfigRegistry::getMutableInstance()
{
    static PlantConfigRegistry instance;
    return instance;
}

PlantConfigRegistry::PlantConfigRegistry()
{
    registerAll();
}

void PlantConfigRegistry::registerAll()
{
    using cocos2d::Color3B;
    _configs.clear();
    _configs.reserve(kPlantTypeCount);

    /* 顺序必须与 enum class PlantsType 严格一致；数值逐字迁移自 PR#1 的 GSButtonLayer.h 与 SPSSpriteLayer.cpp */
    _configs.push_back(makeConfig(PlantsType::SunFlower,
        "SunFlower", "SunFlower_2", "PlantsIcon4", "SunFlower_2", "SunFlower_Normal", "SunFlower_Normal", 1.5f,
        Color3B::YELLOW, 50, 7.5f, true));

    _configs.push_back(makeConfig(PlantsType::PeaShooter,
        "PeaShooter", "PeaShooter", "PlantsIcon5", "PeaShooter", "PeaShooter_Normal", "", 1.8f,
        Color3B::GREEN, 100, 7.5f, false));

    _configs.push_back(makeConfig(PlantsType::WallNut,
        "WallNut", "Wallnut_body", "PlantsIcon6", "WallNut", "WallNut_Nornal", "WallNut_Normal", 1.5f,
        Color3B(140, 80, 10), 50, 30.0f, false));

    _configs.push_back(makeConfig(PlantsType::CherryBomb,
        "CherryBomb", "CherryBomb", "PlantsIcon7", "CherryBomb", "CherryBomb_Normal", "", 1.8f,
        Color3B::RED, 150, 35.0f, false));

    _configs.push_back(makeConfig(PlantsType::PotatoMine,
        "PotatoMine", "PotatoMine", "PlantsIcon7", "PotatoMine", "PotatoMine_Normal", "", 1.8f,
        Color3B(250, 75, 10), 25, 30.0f, false));

    _configs.push_back(makeConfig(PlantsType::CabbagePult,
        "CabbagePult", "Cabbage", "PlantsIcon3", "Cabbage", "Cabbage_Normal", "", 1.3f,
        Color3B(64, 0, 0), 100, 7.5f, false));

    _configs.push_back(makeConfig(PlantsType::Torchwood,
        "Torchwood", "Torchwood", "PlantsIcon2", "Torchwood", "animation", "", 1.8f,
        Color3B::RED, 175, 7.5f, false));

    _configs.push_back(makeConfig(PlantsType::Spikeweed,
        "Spikeweed", "Spikeweed", "PlantsIcon12", "Spikeweed", "Spikeweed_Normal", "", 1.5f,
        Color3B::BLACK, 100, 7.5f, false));

    _configs.push_back(makeConfig(PlantsType::Garlic,
        "Garlic", "Garlic", "PlantsIcon10", "Garlic", "Garlic_Normal", "", 1.5f,
        Color3B(128, 0, 128), 50, 10.0f, false));

    _configs.push_back(makeConfig(PlantsType::FirePeaShooter,
        "FirePeaShooter", "FirePeaShooter", "PlantsIcon2", "FirePeaShooter", "FirePeaShooter_Normal", "", 1.8f,
        Color3B::RED, 200, 10.0f, false));

    _configs.push_back(makeConfig(PlantsType::Jalapeno,
        "Jalapeno", "Jalapeno", "PlantsIcon2", "Jalapeno", "Jalapeno_Normal", "", 1.5f,
        Color3B::RED, 150, 35.0f, false));

    _configs.push_back(makeConfig(PlantsType::AcidLemonShooter,
        "AcidLemonShooter", "LemonShooter", "PlantsIcon10", "LemonShooter", "LemonNormal", "", 2.2f,
        Color3B::ORANGE, 125, 7.5f, false));

    _configs.push_back(makeConfig(PlantsType::Citron,
        "Citron", "Citron", "PlantsIcon", "Citron", "normal", "", 2.0f,
        Color3B(0, 255, 255), 350, 7.5f, false));

    if (static_cast<int>(_configs.size()) != kPlantTypeCount)
    {
        CCLOG("[PlantConfigRegistry] WARNING: registered %zu configs but kPlantTypeCount=%d",
            _configs.size(), kPlantTypeCount);
    }
}

const PlantConfig& PlantConfigRegistry::getConfig(PlantsType type) const
{
    return getConfigByIndex(static_cast<int>(type));
}

const PlantConfig& PlantConfigRegistry::getConfigByIndex(int index) const
{
    if (index < 0 || index >= static_cast<int>(_configs.size()))
    {
        throw std::out_of_range("PlantConfigRegistry: plant index out of range");
    }
    return _configs[static_cast<size_t>(index)];
}

int PlantConfigRegistry::getPlantCount() const
{
    return static_cast<int>(_configs.size());
}

bool PlantConfigRegistry::loadOverridesFromJson(const std::string& jsonPath)
{
    rapidjson::Document doc;
    std::string content;

    FILE* fp = std::fopen(jsonPath.c_str(), "rb");
    if (!fp)
    {
        return false;
    }
    std::fseek(fp, 0, SEEK_END);
    long size = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    if (size <= 0)
    {
        std::fclose(fp);
        return false;
    }
    content.resize(static_cast<size_t>(size));
    size_t readBytes = std::fread(&content[0], 1, static_cast<size_t>(size), fp);
    std::fclose(fp);
    content.resize(readBytes);

    doc.Parse(content.c_str());
    if (doc.HasParseError() || !doc.IsObject())
    {
        return false;
    }

    /* 先整体校验再提交，避免半途失败留下不一致的注册表 */
    std::vector<PlantConfig> staged = _configs;
    for (size_t i = 0; i < staged.size(); ++i)
    {
        PlantConfig& cfg = staged[i];
        if (!doc.HasMember(cfg.id.c_str()))
        {
            continue;
        }
        const rapidjson::Value& item = doc[cfg.id.c_str()];
        if (!item.IsObject())
        {
            return false;
        }
        if (item.HasMember("sunCost"))
        {
            if (!item["sunCost"].IsInt()) return false;
            cfg.sunCost = item["sunCost"].GetInt();
        }
        if (item.HasMember("cooldownSeconds"))
        {
            if (!item["cooldownSeconds"].IsNumber()) return false;
            cfg.cooldownSeconds = static_cast<float>(item["cooldownSeconds"].GetDouble());
        }
        if (item.HasMember("previewScale"))
        {
            if (!item["previewScale"].IsNumber()) return false;
            cfg.previewScale = static_cast<float>(item["previewScale"].GetDouble());
        }
        if (item.HasMember("cardColor"))
        {
            const rapidjson::Value& c = item["cardColor"];
            if (!c.IsArray() || c.Size() != 3 || !c[0].IsInt() || !c[1].IsInt() || !c[2].IsInt())
            {
                return false;
            }
            cfg.cardColor = cocos2d::Color3B(static_cast<GLubyte>(c[0].GetInt()),
                static_cast<GLubyte>(c[1].GetInt()), static_cast<GLubyte>(c[2].GetInt()));
        }
    }

    _configs.swap(staged);
    return true;
}

bool PlantConfigRegistry::validateIntegrity(std::string* error) const
{
    /* 旧硬编码基准表（来自 PR#1 的 GSButtonLayer.h 与 SPSSpriteLayer.cpp），逐一比对防止迁移走样 */
    static const int kExpectedSun[kPlantTypeCount] = { 50,100,50,150,25,100,175,100,50,200,150,125,350 };
    static const float kExpectedCooldown[kPlantTypeCount] = { 7.5f,7.5f,30,35,30,7.5f,7.5f,7.5f,10,10,35,7.5f,7.5f };
    static const char* kExpectedImage[kPlantTypeCount] = {
        "SunFlower_2","PeaShooter","Wallnut_body","CherryBomb","PotatoMine","Cabbage","Torchwood",
        "Spikeweed","Garlic","FirePeaShooter","Jalapeno","LemonShooter","Citron" };
    static const char* kExpectedIcon[kPlantTypeCount] = {
        "PlantsIcon4","PlantsIcon5","PlantsIcon6","PlantsIcon7","PlantsIcon7","PlantsIcon3","PlantsIcon2",
        "PlantsIcon12","PlantsIcon10","PlantsIcon2","PlantsIcon2","PlantsIcon10","PlantsIcon" };

    if (static_cast<int>(_configs.size()) != kPlantTypeCount)
    {
        if (error) *error = "registered config count mismatch";
        return false;
    }

    std::set<std::string> seenIds;
    for (int i = 0; i < kPlantTypeCount; ++i)
    {
        const PlantConfig& cfg = _configs[static_cast<size_t>(i)];
        if (static_cast<int>(cfg.type) != i)
        {
            if (error) *error = "config order mismatch at index " + std::to_string(i);
            return false;
        }
        if (!seenIds.insert(cfg.id).second)
        {
            if (error) *error = "duplicate id " + cfg.id;
            return false;
        }
        if (cfg.sunCost != kExpectedSun[i])
        {
            if (error) *error = "sunCost mismatch at " + cfg.id;
            return false;
        }
        if (cfg.cooldownSeconds != kExpectedCooldown[i])
        {
            if (error) *error = "cooldownSeconds mismatch at " + cfg.id;
            return false;
        }
        if (cfg.cardImageName != kExpectedImage[i])
        {
            if (error) *error = "cardImageName mismatch at " + cfg.id;
            return false;
        }
        if (cfg.cardIconName != kExpectedIcon[i])
        {
            if (error) *error = "cardIconName mismatch at " + cfg.id;
            return false;
        }
        if (cfg.zeroInitialCooldown != (i == 0))
        {
            if (error) *error = "zeroInitialCooldown mismatch at " + cfg.id;
            return false;
        }
    }
    return true;
}

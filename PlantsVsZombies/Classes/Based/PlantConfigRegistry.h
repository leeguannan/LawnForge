/**
 *Copyright (c) 2020 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.12.18
 *Email: 2117610943@qq.com
 */

#pragma once
#include <string>
#include <vector>
#include "cocos2d.h"
#include "Plants/Plants.h"

/**
 * 单种植物的集中配置。
 * 将原先散落在 GSButtonLayer.h（冷却/阳光）与 SPSSpriteLayer.cpp（卡片贴图/图标/主题色/Spine 预览参数）
 * 中的 13 种植物属性统一收拢到此结构，作为只读唯一数据源。
 */
struct PlantConfig {
    PlantsType type;                /* 植物类型 */
    std::string id;                 /* 内部唯一标识，如 "PeaShooter" */
    std::string cardImageName;       /* 卡片贴图名，如 "PeaShooter" */
    std::string cardIconName;       /* 属性角标名，如 "PlantsIcon5" */
    std::string spineAssetKey;      /* AnimationPath 中的 Spine Key */
    std::string previewAnimName;    /* 选卡预览动画名，如 "PeaShooter_Normal" */
    std::string previewSkinName;    /* 选卡预览皮肤名（可空） */
    float previewScale;             /* 选卡预览缩放比 */
    cocos2d::Color3B cardColor;    /* 卡片主题色 */
    int sunCost;                    /* 所需阳光 */
    float cooldownSeconds;          /* 冷却时长（秒） */
    bool zeroInitialCooldown;       /* 开局是否无冷却（仅 SunFlower 为 true） */
};

/**
 * 只读植物配置注册表（单例）。
 * 数据在构造时按 PlantsType 顺序一次性写入，运行期间不允许外部修改。
 */
class PlantConfigRegistry {
public:
    static const PlantConfigRegistry& getInstance();

    /**
     * 按植物类型获取配置。
     * @throws std::out_of_range 当类型不在 [0, kPlantTypeCount) 区间内
     */
    const PlantConfig& getConfig(PlantsType type) const;

    /**
     * 按枚举序号获取配置。
     * @throws std::out_of_range 当序号越界
     */
    const PlantConfig& getConfigByIndex(int index) const;

    /**
     * 已注册植物数量。
     */
    int getPlantCount() const;

    /**
     * 以非 const 身份访问注册表（仅供 loadOverridesFromJson 这类显式配置写入使用）。
     */
    static PlantConfigRegistry& getMutableInstance();

    /**
     * 预留的可选扩展接口：从 JSON 文件读取按植物 id 覆盖的数值（sunCost / cooldownSeconds /
     * previewScale / cardColor）。文件缺失或格式非法时返回 false，且不修改任何已注册配置。
     * 当前版本不自动调用，仅作为后续外置数值调优的接入点。
     */
    bool loadOverridesFromJson(const std::string& jsonPath);

    /**
     * 校验注册表完整性：13 种植物、阳光/冷却数值与旧硬编码表逐项一致、id 唯一。
     * 供启动时自检与离线单元测试使用。返回 true 表示通过，否则通过 error 输出首条不一致原因。
     */
    bool validateIntegrity(std::string* error) const;

private:
    PlantConfigRegistry();
    void registerAll();

private:
    std::vector<PlantConfig> _configs;
};


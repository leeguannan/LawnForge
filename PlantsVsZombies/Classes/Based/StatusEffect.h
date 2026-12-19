/**
 *Copyright (c) 2020 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.12.18
 *Email: 2117610943@qq.com
 */

#pragma once
#include <vector>
#include "cocos2d.h"

/**
 * 通用状态效果类型（Buff / Debuff）。
 */
enum class StatusEffectType {
    Slow,     /* 减速（例如寒冰射手 0.5x，染蓝色） */
    Freeze,   /* 冰冻定身（0.0x，染深蓝） */
    Poison,   /* 持续扣血（每秒 magnitude 伤害，染绿色） */
    SpeedUp   /* 狂暴加速（例如 1.5x，染红色） */
};

/**
 * 单个状态效果实例。
 */
struct StatusEffect {
    StatusEffectType type;
    float remainingSeconds; /* 剩余持续时间 */
    float magnitude;        /* Slow/SpeedUp 为倍率，Poison 为每秒伤害，Freeze 为 0 */
};

/**
 * 状态效果的纯逻辑实现（定义位于 StatusEffect.cpp），不依赖场景对象，便于离线单测。
 */
namespace StatusEffectLogic
{
    StatusEffect* findEffect(std::vector<StatusEffect>& effects, StatusEffectType type);
    const StatusEffect* findEffect(const std::vector<StatusEffect>& effects, StatusEffectType type);
    bool canApply(bool isImmuneToSlow, bool isImmuneToFreeze, StatusEffectType type);
    void apply(std::vector<StatusEffect>& effects, StatusEffectType type, float duration, float magnitude);
    float getSpeedScale(const std::vector<StatusEffect>& effects);
    cocos2d::Color3B getColor(const std::vector<StatusEffect>& effects);

    /**
     * 同步一次外部写入的移动速度，避免状态效果到期后恢复过期基线。
     * 已有状态基线时，新速度成为基线；有激活状态时同时按当前倍率计算实际速度。
     */
    struct SpeedBaselineSync
    {
        float baselineSpeed;
        float appliedSpeed;
        float currentSpeed;
    };
    SpeedBaselineSync synchronizeSpeedBaseline(bool hasBaseline, float baselineSpeed, float appliedSpeed,
                                               float currentSpeed, const std::vector<StatusEffect>& effects);

    /** 停止移动：基线与实际速度一并归零，保留状态列表供到期清理。 */
    SpeedBaselineSync synchronizeStoppedSpeed();
}

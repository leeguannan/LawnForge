/**
 *Copyright (c) 2020 LZ.All Right Reserved
 *Author : LZ
 *Date: 2020.12.18
 *Email: 2117610943@qq.com
 *
 * 通用状态效果系统的纯逻辑实现（不依赖 cocos2d 场景对象，便于离线测试）。
 * 提供状态增删与速度倍率、视觉颜色汇总计算，实际扣血/写回由 Zombies 完成。
 */

#include "StatusEffect.h"
#include <algorithm>

namespace StatusEffectLogic
{
    /* 状态容器按类型查找（同类型只保留一条） */
    StatusEffect* findEffect(std::vector<StatusEffect>& effects, StatusEffectType type)
    {
        for (auto& effect : effects)
        {
            if (effect.type == type)
            {
                return &effect;
            }
        }
        return nullptr;
    }

    const StatusEffect* findEffect(const std::vector<StatusEffect>& effects, StatusEffectType type)
    {
        for (const auto& effect : effects)
        {
            if (effect.type == type)
            {
                return &effect;
            }
        }
        return nullptr;
    }

    /* 是否可以施加某状态（Slow/Freeze 受免疫标记限制） */
    bool canApply(bool isImmuneToSlow, bool isImmuneToFreeze, StatusEffectType type)
    {
        if (type == StatusEffectType::Slow && isImmuneToSlow) return false;
        if (type == StatusEffectType::Freeze && isImmuneToFreeze) return false;
        return true;
    }

    /*
     * 施加效果：
     * - 同类型已存在：刷新持续时间；Slow/SpeedUp 取更强倍率——即移动倍率最小者优先（更强的减速 / 更弱的加速不做提升），
     *   Poison 取更高每秒伤害；Freeze 仅刷新时长不叠加。
     * - 同类型不存在：追加一条新效果。
     */
    void apply(std::vector<StatusEffect>& effects, StatusEffectType type, float duration, float magnitude)
    {
        if (duration <= 0.0f) return;
        StatusEffect* existing = findEffect(effects, type);
        if (existing)
        {
            existing->remainingSeconds = std::max(existing->remainingSeconds, duration);
            if (type == StatusEffectType::Slow || type == StatusEffectType::SpeedUp)
            {
                /* 倍率越小越强（Slow 0.5x 强于 0.8x；SpeedUp 1.5x 强于 1.2x） */
                existing->magnitude = std::min(existing->magnitude, magnitude);
            }
            else if (type == StatusEffectType::Poison)
            {
                existing->magnitude = std::max(existing->magnitude, magnitude);
            }
            return;
        }
        StatusEffect effect;
        effect.type = type;
        effect.remainingSeconds = duration;
        effect.magnitude = (type == StatusEffectType::Freeze) ? 0.0f : magnitude;
        effects.push_back(effect);
    }

    /*
     * 汇总速度倍率：
     * - Freeze 存在 -> 直接 0.0x（定身优先）
     * - Slow：多个取最小值（最强减速），缺省 1.0f
     * - SpeedUp：多个取最大值（最强加速），缺省 1.0f
     * - 两者并存时相乘：slowFactor * speedUpFactor（如 0.5 * 1.4 = 0.7）
     */
    float getSpeedScale(const std::vector<StatusEffect>& effects)
    {
        float slowFactor = 1.0f;
        float speedUpFactor = 1.0f;
        for (const auto& effect : effects)
        {
            if (effect.type == StatusEffectType::Freeze)
            {
                return 0.0f;
            }
            if (effect.type == StatusEffectType::Slow)
            {
                const float factor = effect.magnitude > 0.0f ? effect.magnitude : 0.5f;
                slowFactor = std::min(slowFactor, factor);
            }
            else if (effect.type == StatusEffectType::SpeedUp)
            {
                const float factor = effect.magnitude > 0.0f ? effect.magnitude : 1.5f;
                speedUpFactor = std::max(speedUpFactor, factor);
            }
        }
        return std::max(0.0f, slowFactor * speedUpFactor);
    }

    /*
     * 汇总视觉颜色（优先级：Freeze/Slow > Poison > SpeedUp > 无色）：
     * Freeze/Slow -> (120,190,255)，Poison -> (140,255,140)，SpeedUp -> (255,130,130)，无状态 -> (255,255,255)。
     */
    cocos2d::Color3B getColor(const std::vector<StatusEffect>& effects)
    {
        const StatusEffect* slow = findEffect(effects, StatusEffectType::Slow);
        const StatusEffect* freeze = findEffect(effects, StatusEffectType::Freeze);
        const StatusEffect* poison = findEffect(effects, StatusEffectType::Poison);
        const StatusEffect* speedUp = findEffect(effects, StatusEffectType::SpeedUp);
        if (freeze || slow)
        {
            return cocos2d::Color3B(120, 190, 255);
        }
        if (poison)
        {
            return cocos2d::Color3B(140, 255, 140);
        }
        if (speedUp)
        {
            return cocos2d::Color3B(255, 130, 130);
        }
        return cocos2d::Color3B::WHITE;
    }

    SpeedBaselineSync synchronizeSpeedBaseline(bool hasBaseline, float baselineSpeed, float appliedSpeed,
                                               float currentSpeed, const std::vector<StatusEffect>& effects)
    {
        if (!hasBaseline)
        {
            return SpeedBaselineSync{baselineSpeed, appliedSpeed, currentSpeed};
        }

        const float baseline = currentSpeed;
        if (!effects.empty())
        {
            const float applied = currentSpeed * getSpeedScale(effects);
            return SpeedBaselineSync{baseline, applied, applied};
        }
        return SpeedBaselineSync{baseline, -1.0f, currentSpeed};
    }

    SpeedBaselineSync synchronizeStoppedSpeed()
    {
        return SpeedBaselineSync{0.0f, 0.0f, 0.0f};
    }
}

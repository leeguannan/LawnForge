/**
 * PlantConfigRegistry & StatusEffect 离线单元测试。
 * 直接包含真实源文件编译（不复制逻辑），仅替换 Color3B/log 的链接依赖：
 *   g++/clang++ 参见 doc 中的命令（需 -I PlantsVsZombies/cocos2d/... 与 -I PlantsVsZombies/Classes）。
 */
#include <cstdio>
#include <cassert>
#include <string>
#include <stdexcept>
#include <fstream>
#include <cstdlib>
#include <cmath>

#include "Based/PlantConfigRegistry.cpp"
#include "Based/StatusEffect.cpp"

/* 离线单测桩：仅替代 cocos2d 日志与颜色常量的链接依赖，业务逻辑全部走真实源文件 */
namespace cocos2d { void log(const char*, ...) {}
Color3B::Color3B() : r(0), g(0), b(0) {} Color3B::Color3B(GLubyte rr, GLubyte gg, GLubyte bb) : r(rr), g(gg), b(bb) {} bool Color3B::operator==(const Color3B& o) const { return r==o.r && g==o.g && b==o.b; } const Color3B Color3B::WHITE(255,255,255); const Color3B Color3B::YELLOW(255,255,0); const Color3B Color3B::BLUE(0,0,255); const Color3B Color3B::GREEN(0,255,0); const Color3B Color3B::RED(255,0,0); const Color3B Color3B::MAGENTA(255,0,255); const Color3B Color3B::BLACK(0,0,0); const Color3B Color3B::ORANGE(255,127,0); const Color3B Color3B::GRAY(166,166,166); }
static int failures = 0;
static bool approx(float a, float b) { return std::fabs(a - b) < 1e-6f; }
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main()
{
    const PlantConfigRegistry& reg = PlantConfigRegistry::getInstance();
    CHECK(reg.getPlantCount() == kPlantTypeCount);
    CHECK(reg.getPlantCount() == 13);
    std::string err;
    CHECK(reg.validateIntegrity(&err));
    if (failures) std::printf("integrity error: %s\n", err.c_str());

    /* 逐项对照旧硬编码 */
    struct Exp { int sun; float cd; const char* img; const char* icon; const char* key; const char* anim; const char* skin; float scale; int r,g,b; };
    Exp exp[13] = {
        {50,7.5f,"SunFlower_2","PlantsIcon4","SunFlower_2","SunFlower_Normal","SunFlower_Normal",1.5f, 255,255,0},
        {100,7.5f,"PeaShooter","PlantsIcon5","PeaShooter","PeaShooter_Normal","",1.8f, 0,255,0},
        {50,30,"Wallnut_body","PlantsIcon6","WallNut","WallNut_Nornal","WallNut_Normal",1.5f, 140,80,10},
        {150,35,"CherryBomb","PlantsIcon7","CherryBomb","CherryBomb_Normal","",1.8f, 255,0,0},
        {25,30,"PotatoMine","PlantsIcon7","PotatoMine","PotatoMine_Normal","",1.8f, 250,75,10},
        {100,7.5f,"Cabbage","PlantsIcon3","Cabbage","Cabbage_Normal","",1.3f, 64,0,0},
        {175,7.5f,"Torchwood","PlantsIcon2","Torchwood","animation","",1.8f, 255,0,0},
        {100,7.5f,"Spikeweed","PlantsIcon12","Spikeweed","Spikeweed_Normal","",1.5f, 0,0,0},
        {50,10,"Garlic","PlantsIcon10","Garlic","Garlic_Normal","",1.5f, 128,0,128},
        {200,10,"FirePeaShooter","PlantsIcon2","FirePeaShooter","FirePeaShooter_Normal","",1.8f, 255,0,0},
        {150,35,"Jalapeno","PlantsIcon2","Jalapeno","Jalapeno_Normal","",1.5f, 255,0,0},
        {125,7.5f,"LemonShooter","PlantsIcon10","LemonShooter","LemonNormal","",2.2f, 255,127,0},
        {350,7.5f,"Citron","PlantsIcon","Citron","normal","",2.0f, 0,255,255},
    };
    for (int i = 0; i < 13; ++i) {
        const PlantConfig& c = reg.getConfigByIndex(i);
        Exp& e = exp[i];
        CHECK(static_cast<int>(c.type) == i);
        CHECK(c.sunCost == e.sun);
        CHECK(c.cooldownSeconds == e.cd);
        CHECK(c.cardImageName == e.img);
        CHECK(c.cardIconName == e.icon);
        CHECK(c.spineAssetKey == e.key);
        CHECK(c.previewAnimName == e.anim);
        CHECK(c.previewSkinName == e.skin);
        CHECK(c.previewScale == e.scale);
        CHECK(c.cardColor.r == e.r && c.cardColor.g == e.g && c.cardColor.b == e.b);
        CHECK(c.zeroInitialCooldown == (i == 0));
        if (failures) std::printf(" mismatch at index %d id=%s\n", i, c.id.c_str());
    }
    /* getConfig(PlantsType) 与索引一致 */
    for (int i = 0; i < 13; ++i) CHECK(&reg.getConfig(static_cast<PlantsType>(i)) == &reg.getConfigByIndex(i));

    /* 越界 */
    bool thrown = false;
    try { reg.getConfigByIndex(13); } catch (const std::out_of_range&) { thrown = true; }
    CHECK(thrown);
    thrown = false;
    try { reg.getConfigByIndex(-1); } catch (const std::out_of_range&) { thrown = true; }
    CHECK(thrown);
    thrown = false;
    try { reg.getConfig(PlantsType::Count); } catch (const std::out_of_range&) { thrown = true; }
    CHECK(thrown);

    /* JSON 覆盖：非法文件不改变注册表 */
    const char* tmpDir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    std::string base(tmpDir);
    CHECK(!PlantConfigRegistry::getMutableInstance().loadOverridesFromJson(base + "/pr2_does_not_exist.json"));
    { std::ofstream f(base + "/pr2_bad.json"); f << "{not json"; }
    CHECK(!PlantConfigRegistry::getMutableInstance().loadOverridesFromJson(base + "/pr2_bad.json"));
    CHECK(reg.validateIntegrity(&err));
    { std::ofstream f(base + "/pr2_bad2.json"); f << "{\"PeaShooter\":{\"sunCost\":\"x\"}}"; }
    CHECK(!PlantConfigRegistry::getMutableInstance().loadOverridesFromJson(base + "/pr2_bad2.json"));
    CHECK(reg.getConfigByIndex(1).sunCost == 100);

    /* JSON 覆盖：合法文件生效 */
    { std::ofstream f(base + "/pr2_good.json"); f << "{\"PeaShooter\":{\"sunCost\":123,\"cooldownSeconds\":4.25,\"previewScale\":2.5,\"cardColor\":[1,2,3]}}"; }
    CHECK(PlantConfigRegistry::getMutableInstance().loadOverridesFromJson(base + "/pr2_good.json"));
    CHECK(reg.getConfigByIndex(1).sunCost == 123);
    CHECK(reg.getConfigByIndex(1).cooldownSeconds == 4.25f);
    CHECK(reg.getConfigByIndex(1).previewScale == 2.5f);
    CHECK(reg.getConfigByIndex(1).cardColor.r == 1 && reg.getConfigByIndex(1).cardColor.g == 2 && reg.getConfigByIndex(1).cardColor.b == 3);
    CHECK(reg.getConfigByIndex(0).sunCost == 50);
    CHECK(!reg.validateIntegrity(&err)); /* 覆盖后被完整校验识别 */

    /* ---------- StatusEffectLogic ---------- */
    std::vector<StatusEffect> eff;
    CHECK(StatusEffectLogic::getSpeedScale(eff) == 1.0f);
    CHECK(StatusEffectLogic::getColor(eff) == Color3B::WHITE);
    CHECK(!StatusEffectLogic::findEffect(eff, StatusEffectType::Slow));

    /* 无免疫 */
    CHECK(StatusEffectLogic::canApply(false, false, StatusEffectType::Slow));
    CHECK(StatusEffectLogic::canApply(true, true, StatusEffectType::Poison));
    CHECK(StatusEffectLogic::canApply(true, true, StatusEffectType::SpeedUp));
    CHECK(!StatusEffectLogic::canApply(true, false, StatusEffectType::Slow));
    CHECK(!StatusEffectLogic::canApply(false, true, StatusEffectType::Freeze));

    /* Slow 0.5x */
    StatusEffectLogic::apply(eff, StatusEffectType::Slow, 2.0f, 0.5f);
    CHECK(eff.size() == 1);
    CHECK(StatusEffectLogic::getSpeedScale(eff) == 0.5f);
    CHECK(StatusEffectLogic::getColor(eff) == Color3B(120,190,255));
    /* 再次施加更弱/更短的减速：不叠加，时长刷新为更长，倍率保留更强 */
    StatusEffectLogic::apply(eff, StatusEffectType::Slow, 1.0f, 0.8f);
    CHECK(eff.size() == 1);
    CHECK(eff[0].magnitude == 0.5f);
    CHECK(eff[0].remainingSeconds == 2.0f);
    /* 更强倍率更新 */
    StatusEffectLogic::apply(eff, StatusEffectType::Slow, 1.5f, 0.3f);
    CHECK(eff.size() == 1);
    CHECK(eff[0].magnitude == 0.3f);
    CHECK(eff[0].remainingSeconds == 2.0f);
    CHECK(StatusEffectLogic::getSpeedScale(eff) == 0.3f);

    /* Freeze 覆盖为 0 倍 */
    StatusEffectLogic::apply(eff, StatusEffectType::Freeze, 1.0f, 0.5f);
    CHECK(eff.size() == 2);
    CHECK(StatusEffectLogic::findEffect(eff, StatusEffectType::Freeze)->magnitude == 0.0f);
    CHECK(StatusEffectLogic::getSpeedScale(eff) == 0.0f);
    CHECK(StatusEffectLogic::getColor(eff) == Color3B(120,190,255));

    /* 单独 Poison */
    std::vector<StatusEffect> eff2;
    StatusEffectLogic::apply(eff2, StatusEffectType::Poison, 3.0f, 10.0f);
    CHECK(StatusEffectLogic::getSpeedScale(eff2) == 1.0f);
    CHECK(StatusEffectLogic::getColor(eff2) == Color3B(140,255,140));
    StatusEffectLogic::apply(eff2, StatusEffectType::Poison, 3.0f, 25.0f);
    CHECK(eff2.size() == 1 && eff2[0].magnitude == 25.0f);
    StatusEffectLogic::apply(eff2, StatusEffectType::Poison, 3.0f, 5.0f);
    CHECK(eff2[0].magnitude == 25.0f);

    /* SpeedUp */
    std::vector<StatusEffect> eff3;
    StatusEffectLogic::apply(eff3, StatusEffectType::SpeedUp, 2.0f, 1.5f);
    CHECK(StatusEffectLogic::getSpeedScale(eff3) == 1.5f);
    CHECK(StatusEffectLogic::getColor(eff3) == Color3B(255,130,130));

    /* 零/负时长忽略 */
    StatusEffectLogic::apply(eff3, StatusEffectType::Freeze, 0.0f, 0.0f);
    CHECK(eff3.size() == 1);

    /* 颜色优先级：Slow + Poison + SpeedUp -> 蓝 */
    std::vector<StatusEffect> eff4;
    StatusEffectLogic::apply(eff4, StatusEffectType::Poison, 1.0f, 5.0f);
    StatusEffectLogic::apply(eff4, StatusEffectType::SpeedUp, 1.0f, 1.4f);
    CHECK(StatusEffectLogic::getColor(eff4) == Color3B(140,255,140));
    StatusEffectLogic::apply(eff4, StatusEffectType::Slow, 1.0f, 0.5f);
    CHECK(StatusEffectLogic::getColor(eff4) == Color3B(120,190,255));
    /* Slow 0.5 与 SpeedUp 1.4 并存：相乘 0.5f * 1.4f = 0.7f */
    CHECK(StatusEffectLogic::getSpeedScale(eff4) == 0.7f);
    CHECK(approx(StatusEffectLogic::getSpeedScale(eff4), 0.5f * 1.4f));

    /* Slow 0.6 与 SpeedUp 1.2 并存：0.6 * 1.2 = 0.72 */
    std::vector<StatusEffect> effMix;
    StatusEffectLogic::apply(effMix, StatusEffectType::Slow, 1.0f, 0.6f);
    StatusEffectLogic::apply(effMix, StatusEffectType::SpeedUp, 1.0f, 1.2f);
    CHECK(approx(StatusEffectLogic::getSpeedScale(effMix), 0.6f * 1.2f));

    /* 边界：Freeze 存在时无论 Slow/SpeedUp 如何组合都直接返回 0.0f */
    StatusEffectLogic::apply(effMix, StatusEffectType::Freeze, 1.0f, 0.0f);
    CHECK(StatusEffectLogic::getSpeedScale(effMix) == 0.0f);

    /* 边界：多个同类状态分别取最强 Slow（最小）与最强 SpeedUp（最大） */
    std::vector<StatusEffect> effMulti;
    effMulti.push_back(StatusEffect{StatusEffectType::Slow, 1.0f, 0.9f});
    effMulti.push_back(StatusEffect{StatusEffectType::Slow, 1.0f, 0.4f});
    effMulti.push_back(StatusEffect{StatusEffectType::Slow, 1.0f, 0.7f});
    effMulti.push_back(StatusEffect{StatusEffectType::SpeedUp, 1.0f, 1.1f});
    effMulti.push_back(StatusEffect{StatusEffectType::SpeedUp, 1.0f, 1.6f});
    effMulti.push_back(StatusEffect{StatusEffectType::SpeedUp, 1.0f, 1.25f});
    CHECK(approx(StatusEffectLogic::getSpeedScale(effMulti), 0.4f * 1.6f));

    /* 边界：仅有 Poison（无移速类状态）时为 1.0f */
    std::vector<StatusEffect> effPoisonOnly;
    StatusEffectLogic::apply(effPoisonOnly, StatusEffectType::Poison, 1.0f, 5.0f);
    CHECK(StatusEffectLogic::getSpeedScale(effPoisonOnly) == 1.0f);

    /* 边界：SpeedUp 1.0f 上限：比正常更快即取原值 */
    std::vector<StatusEffect> eff5;
    StatusEffectLogic::apply(eff5, StatusEffectType::SpeedUp, 1.0f, 1.0001f);
    CHECK(StatusEffectLogic::getSpeedScale(eff5) == 1.0001f);
    /* 边界：缺省 magnitude（0）时 Slow 取 0.5、SpeedUp 取 1.5 */
    std::vector<StatusEffect> effDefault;
    StatusEffectLogic::apply(effDefault, StatusEffectType::Slow, 1.0f, 0.0f);
    CHECK(StatusEffectLogic::getSpeedScale(effDefault) == 0.5f);
    std::vector<StatusEffect> effDefaultUp;
    StatusEffectLogic::apply(effDefaultUp, StatusEffectType::SpeedUp, 1.0f, 0.0f);
    CHECK(StatusEffectLogic::getSpeedScale(effDefaultUp) == 1.5f);

    /* ---------- 外部速度写入与状态基线同步（报纸僵尸狂暴/恢复移动） ---------- */
    std::vector<StatusEffect> noEffects;
    {
        /* 尚未进入状态：setter 只写当前速度，不凭空建立基线。 */
        auto s = StatusEffectLogic::synchronizeSpeedBaseline(false, 0.0f, -1.0f, 30.0f, noEffects);
        CHECK(!approx(s.baselineSpeed, 30.0f));
        CHECK(s.baselineSpeed == 0.0f && s.appliedSpeed == -1.0f && s.currentSpeed == 30.0f);
    }
    {
        /* 减速 0.5x 中狂暴到 160：基线同步为 160，实际速度立即为 80，而不是继续吃 30 的旧基线。 */
        std::vector<StatusEffect> slow;
        StatusEffectLogic::apply(slow, StatusEffectType::Slow, 5.0f, 0.5f);
        CHECK(StatusEffectLogic::getSpeedScale(slow) == 0.5f);
        auto s = StatusEffectLogic::synchronizeSpeedBaseline(true, 30.0f, 15.0f, 160.0f, slow);
        CHECK(s.baselineSpeed == 160.0f);
        CHECK(s.appliedSpeed == 80.0f);
        CHECK(s.currentSpeed == 80.0f);

        /* 状态到期路径直接取 baselineSpeed；此时倍率为 1.0，恢复新基线 160 而非旧值 30。 */
        CHECK(s.baselineSpeed * StatusEffectLogic::getSpeedScale(noEffects) == 160.0f);
    }
    {
        /* 冰冻时实际速度为 0，但基线仍是 160；解冻后按新基线恢复。 */
        std::vector<StatusEffect> frozen;
        StatusEffectLogic::apply(frozen, StatusEffectType::Freeze, 2.0f, 0.0f);
        auto s = StatusEffectLogic::synchronizeSpeedBaseline(true, 30.0f, 0.0f, 160.0f, frozen);
        CHECK(s.baselineSpeed == 160.0f && s.appliedSpeed == 0.0f && s.currentSpeed == 0.0f);
        CHECK(s.baselineSpeed * StatusEffectLogic::getSpeedScale(frozen) == 0.0f);
    }
    {
        /* 无激活状态但基线仍标记存在：只刷新基线，清除应用值。 */
        auto s = StatusEffectLogic::synchronizeSpeedBaseline(true, 30.0f, 15.0f, 160.0f, noEffects);
        CHECK(s.baselineSpeed == 160.0f && s.appliedSpeed == -1.0f && s.currentSpeed == 160.0f);
    }
    {
        /* 停止（啃食/倒地）：基线与实际速度都归零；状态列表可继续倒计时，到期也不能恢复旧速度。 */
        auto stopped = StatusEffectLogic::synchronizeStoppedSpeed();
        CHECK(stopped.baselineSpeed == 0.0f && stopped.appliedSpeed == 0.0f && stopped.currentSpeed == 0.0f);
        std::vector<StatusEffect> slow;
        StatusEffectLogic::apply(slow, StatusEffectType::Slow, 1.0f, 0.5f);
        CHECK(stopped.baselineSpeed * StatusEffectLogic::getSpeedScale(slow) == 0.0f);
    }
    {
        /* 减速与加速并存：setter 重新应用组合倍率 0.5 * 1.5 = 0.75。 */
        std::vector<StatusEffect> mixed;
        StatusEffectLogic::apply(mixed, StatusEffectType::Slow, 4.0f, 0.5f);
        StatusEffectLogic::apply(mixed, StatusEffectType::SpeedUp, 4.0f, 1.5f);
        auto s = StatusEffectLogic::synchronizeSpeedBaseline(true, 30.0f, 15.0f, 160.0f, mixed);
        CHECK(s.baselineSpeed == 160.0f);
        CHECK(approx(s.appliedSpeed, 120.0f));
        CHECK(approx(s.currentSpeed, 120.0f));
    }
    if (failures) std::printf("TESTS FAILED (%d)\n", failures);
    else std::printf("ALL TESTS PASSED\n");
    return failures ? 1 : 0;
}

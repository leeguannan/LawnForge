# PR #2: 数据驱动植物配置注册表 & 通用 Buff/Debuff 状态系统重构

- **分支名**：`refactor/registry-and-status-effects`
- **基线分支**：PR #1 合并后的主分支
- **目标**：在不改变任何既有游戏玩法与数值的前提下，消除阻碍后续扩展的硬编码数组与类型耦合，建立 **植物配置注册表 (`PlantConfigRegistry`)**、**通用状态效果系统 (`StatusEffect`)** 及 **僵尸遭遇植物虚函数钩子**。
- **红线约束**：本 PR 为纯架构重构，所有既有 13 种植物、14 种僵尸、104 关卡行为必须与 PR #1 **完全一致（Zero Behavior Regression）**。

---

## 一、待解决的架构痛点（来自源码审计）

1. **硬编码魔法数字 `13` 与 `20`**：
   - `Classes/Scenes/GameScene/GSButtonLayer.h`：`PlantsCoolTime[13]`、`PlantsNeedSunNumbers[13]`、`PlantsSurPlusCoolTime[13]`、`PlantsSurPlusPrecent[13]`、`plantsCards[20]`。
   - `Classes/Scenes/SelectPlantsScene/SPSSpriteLayer.h/.cpp`：`_isPlantIsCanSelect[13]`、`_animationText[15]`、硬编码 `_plantsNumber = 13`、局部数组 `PlantsImageName[][5]` 与 `color[]`。
   - 后果：每次新增一种植物都极易触发数组越界或遗漏修改。
2. **缺少通用状态效果（Buff/Debuff）模型**：
   - 现有 `Zombies` 类仅有 `_speed` / `_currentSpeed`，缺少定时减速、冰冻、中毒、加速的生命周期管理与自动恢复机制。
3. **僵尸与植物交互存在类型硬编码**：
   - `Classes/Plants/Plants.cpp:190` 存在 `zombie->getZombieType() != ZombiesType::SnowZombies` 等特判，扩展新僵尸会导致基类不断膨胀。

---

## 二、精确技术规格

### 模块 A：植物枚举边界与集中式配置注册表

#### 1. `Classes/Plants/Plants.h`
在 `enum class PlantsType` 末尾追加哨兵项 `Count`：
```cpp
enum class PlantsType
{
    None = -1,
    SunFlower = 0,
    PeaShooter,
    WallNut,
    CherryBomb,
    PotatoMine,
    CabbagePult,
    Torchwood,
    Spikeweed,
    Garlic,
    FirePeaShooter,
    Jalapeno,
    AcidLemonShooter,
    Citron,
    Count  // 必须始终位于枚举末尾
};

constexpr int kPlantTypeCount = static_cast<int>(PlantsType::Count);
```

#### 2. 新建 `Classes/Based/PlantConfigRegistry.h` & `.cpp`
定义统一数据结构与只读注册表：
```cpp
struct PlantConfig {
    PlantsType type;
    std::string id;                // 内部唯一标识，如 "PeaShooter"
    std::string cardImageName;     // 卡片贴图名，如 "PeaShooter"
    std::string cardIconName;      // 属性角标名，如 "PlantsIcon5"
    std::string spineAssetKey;     // AnimationPath 中的 Spine Key
    std::string previewAnimName;   // 选卡预览动画名，如 "PeaShooter_Normal"
    std::string previewSkinName;   // 选卡预览皮肤名（可空）
    float previewScale;            // 选卡预览缩放比
    cocos2d::Color3B cardColor;    // 卡片主题色
    int sunCost;                   // 所需阳光
    float cooldownSeconds;         // 冷却时长（秒）
    bool zeroInitialCooldown;      // 开局是否无冷却（仅 SunFlower 为 true）
};

class PlantConfigRegistry {
public:
    static const PlantConfigRegistry& getInstance();
    const PlantConfig& getConfig(PlantsType type) const;
    const PlantConfig& getConfigByIndex(int index) const;
    int getPlantCount() const;
private:
    PlantConfigRegistry();
    std::vector<PlantConfig> _configs;
};
```
- **严格核对**：将现有 13 种植物在 `GSButtonLayer.h` 和 `SPSSpriteLayer.cpp` 中的数值（阳光 `50,100,50,150,25,100,175,100,50,200,150,125,350`、冷却 `7.5,7.5,30,35,30,7.5,7.5,7.5,10,10,35,7.5,7.5`、卡片贴图、图标、预览动画名/皮肤/缩放、卡片颜色）**一字不差地迁移**进 `PlantConfigRegistry`。
- 预留可选扩展接口 `bool loadOverridesFromJson(const std::string& jsonPath)`，便于后续外置数值调优。

#### 3. 消除 `GSButtonLayer.h/.cpp` 与 `SPSSpriteLayer.h/.cpp` 硬编码
- **`GSButtonLayer.h/.cpp`**：
  - 将 `PlantsCoolTime[13]` / `PlantsNeedSunNumbers[13]` 改为直接读取 `PlantConfigRegistry::getInstance().getConfigByIndex(id)`。
  - 将 `PlantsSurPlusCoolTime`、`PlantsSurPlusPrecent` 改为 `std::vector<float>`（初始化长度为 `kPlantTypeCount`，默认值 `0.f`）。
  - 将 `PlantsInformation::PlantsCards plantsCards[20]` 改为 `std::vector<PlantsInformation::PlantsCards>`（构造函数中 `resize(kPlantTypeCount)`）。
  - `createPlantsCard()` 中判断开局免冷却改用 `!cfg.zeroInitialCooldown`。
- **`SPSSpriteLayer.h/.cpp`**：
  - `_plantsNumber` 改为 `PlantConfigRegistry::getInstance().getPlantCount()`。
  - `_isPlantIsCanSelect[13]` 改为 `std::vector<bool>(kPlantTypeCount, true)`。
  - `showPlantsInformation()` 与 `createAnimationAndText()` 改为从 `PlantConfigRegistry` 读取贴图、阳光文字、颜色与 Spine 预览参数（仅保留原文本排版逻辑）。

---

### 模块 B：通用状态效果系统 (`StatusEffect`)

#### 1. 新建 `Classes/Based/StatusEffect.h` & `.cpp`
```cpp
enum class StatusEffectType {
    Slow,     // 减速（例如寒冰射手 0.5x，染蓝色）
    Freeze,   // 冰冻定身（0.0x，染深蓝）
    Poison,   // 持续扣血（每秒 magnitude 伤害，染绿色）
    SpeedUp   // 狂暴加速（例如 1.5x，染红色）
};

struct StatusEffect {
    StatusEffectType type;
    float remainingSeconds;
    float magnitude; // Slow/SpeedUp 为倍率，Poison 为每秒伤害，Freeze 为 0
};
```

#### 2. 集成到 `Classes/Zombies/Zombies.h` & `.cpp`
- 在 `Zombies` 类中新增：
  - 成员：`std::vector<StatusEffect> _statusEffects;`、`bool _isImmuneToSlow = false;`、`bool _isImmuneToFreeze = false;`
  - 公开接口：
    - `virtual void applyStatusEffect(StatusEffectType type, float duration, float magnitude);`（同类型效果刷新持续时间并取更强倍率，不无限叠加）
    - `virtual void updateStatusEffects(float delta);`
    - `virtual bool hasStatusEffect(StatusEffectType type) const;`
    - `virtual float getEffectiveSpeedScale() const;`
- **`updateStatusEffects(float delta)` 行为规范**：
  - 每帧递减 `remainingSeconds`，移除 `<= 0` 的状态；
  - 若有 `Poison`，扣减 `_currentBloodVolume`（或走既有受伤逻辑）；
  - 汇总 `Freeze` / `Slow` / `SpeedUp` 计算最终移速倍率 `speedScale`，同步更新：
    - `_currentSpeed = _speed * speedScale;`
    - 若 `_zombiesAnimation` 存在且僵尸未死亡，更新动画播放速率 `_zombiesAnimation->setTimeScale(speedScale)`（最低 `0.0f`）与视觉颜色反馈（`Freeze`/`Slow` 淡蓝 `Color3B(120, 190, 255)`，`Poison` 淡绿 `Color3B(140, 255, 140)`，`SpeedUp` 淡红 `Color3B(255, 130, 130)`，无状态时恢复 `Color3B::WHITE`）。
- 在 **`Classes/Scenes/GameScene/GSAnimationLayer.cpp`** 的 `zombiesEventUpdate(float delta)` 中对每个存活僵尸调用 `(*zombie)->updateStatusEffects(delta);`。

---

### 模块 C：僵尸遭遇植物虚函数钩子（解除基类类型硬编码）

1. 在 `Classes/Zombies/Zombies.h` 新增虚函数：
   ```cpp
   // 当僵尸移动到植物面前、准备啃食前触发；返回 true 表示僵尸已自行接管本次交互（跳过默认啃食）
   virtual bool onEncounterPlant(Plants* plant) { return false; }

   // 是否可被常规植物伤害/击退（替代 Plants.cpp 中的枚举特判）
   virtual bool isSpecialImmune() const { return false; }
   ```
2. 在 `SnowZombies` 中覆写 `isSpecialImmune()`（保持原有雪人僵尸逻辑完全不变）。
3. 在 `Classes/Plants/Plants.cpp` 的 `zombieEatPlant(Zombies* zombie)` 中：在触发默认啃食逻辑前先调用 `if (zombie->onEncounterPlant(this)) return;`，为后续撑杆跳/冲刺僵尸提供干净扩展点。

---

## 三、本地验证命令

```bash
cd PlantsVsZombies/build-mac
cmake --build . -j$(sysctl -n hw.ncpu)
./PlantsVsZombies.app/Contents/MacOS/PlantsVsZombies
```

---

## 四、验收标准（Definition of Done）

- [ ] 全仓搜索 `PlantsCoolTime[13]`、`PlantsNeedSunNumbers[13]`、`_isPlantIsCanSelect[13]`、`plantsCards[20]` 结果均为 **0 命中**。
- [ ] `PlantConfigRegistry` 完整覆盖原有 13 种植物，选卡界面、战斗卡槽阳光/冷却、初始免冷却行为与 PR #1 完全一致。
- [ ] `StatusEffect` 与 `Zombies::updateStatusEffects(float)` 编译无警告，并在不触发新特效的情况下对原有游戏帧率与行为零影响。
- [ ] 至少完整通关 1 关（含选卡、种植多种植物、中途保存并重新读档恢复），无崩溃、无内存越界。
- [ ] PR 描述中附上：新增/修改文件列表、硬编码清理验证 grep 输出、编译与回归测试记录。

# PR #5: 移植新版 43 类僵尸并加固运行稳定性

- **分支名**：`feat/port-43-zombies`
- **基线**：`feat/port-43-zombies` 从 `fix/level-data-and-gameplay-audit` 的 `7aadc4c` 起步，包含已验证的关卡数据修复作为前置提交；本 PR 自身只提交在本分支上的新工作。
- **目标**：用与发行版僵尸数据、骨骼和贴图一致的 43 类实现替换旧引擎的 14 类实现及 PR #4 的近似映射，验证构建、关卡数据校验和真实 macOS 进程中的渲染/受伤/死亡生命周期。

## 一、根因与移植决策

发行包 `GameData*.reanim.compiled` 的 `ZombiesType` 使用新版 `1..43` 编号。旧引擎枚举只有 `1..14`，PR #4 的 `ZombieTypeCompat` 把未知新版编号投影到旧类，仅能防止空指针和假通关，不能还原气球、报纸、砖盾、铁栅门变体、巨人等真实行为、护盾和数值。

本分支直接移植上游 `2101` 的新版 `Zombies` 实现，不再用旧类冒充：

1. 以 `LZZombies.h/.cpp` 为新引擎基类，`Zombies.h` 成为兼容包含入口；`Zombies-Files.h` 引入全部 43 个派生类。旧 14 类实现被新版同名实现替换，旧文件删除。
2. 枚举 `ZombiesType` 为 `None=0`、`1..43` 连续编号，与关卡原始编号一一对应。`ZombieTypeCompat::toEngineType` 对 `Legacy14` 和 `Extended43` 都恒等映射，名称表覆盖全部 43 类；日志继续输出 `raw:Name->Name(中文名)`。
3. `GSAnimationLayer::createDifferentZombies` 的工厂覆盖 43 类，每类 `new` 自己的实现；`SPSBackgroundLayer` 的选卡预览工厂同样覆盖 43 类，不再有静默 `default: nullptr`。
4. `scripts/verify_level_data.py` 从源码读取 43 个枚举值、`isValidZombiesType`、两个工厂的 43 个分支、兼容表的 43 个名称，并校验工厂类名与枚举名一致。任何遗漏都会使离线校验失败。
5. 资源接线使用上游 `2101` 的动画/音效键；启动时高亮着色器路径 `Bloom.reanim.compiled` 改为仓库已有的 `resources/Text/Bloom.fsh`。审计确认 10 个相关骨骼键全部存在于 `AnimationPath.xml`，新增音效名全部存在于 `MusicPath.xml`。

`LevelData` 的严格解析、无损兼容读取、退化第一关从随包 `GameDataModernWorld2.reanim.compiled` 修复、波次防空刷与胜利判定等改动沿用前置提交 `7aadc4c`，没有把真实 43 类再次压回 14 类。

## 二、代码改动

| 范围 | 内容 |
|---|---|
| `Classes/Zombies/LZ*.h/.cpp` | 新版基类与 43 个派生类；保留本仓库此前加入的中毒/减速/冻结状态逻辑，以及原有关卡表现接口 |
| `Classes/Zombies/Zombies.h/.h/.cpp` | 新版入口与 43 类总清单；恢复 `[Battle] zombie killed` 击杀诊断 |
| `Classes/Zombies/*Zombies.h/.cpp`（旧名） | 删除旧 14 类实现，避免与新版同名符号冲突 |
| `Classes/Scenes/GameScene/GSAnimationLayer.cpp` | 43 分支工厂；仍对实例化结果判空并返回失败，使波次控制层可以冻结计数而不是假通关 |
| `Classes/Scenes/SelectPlantsScene/SPSBackgroundLayer.cpp` | 43 分支预览工厂 |
| `Classes/Based/ZombieTypeCompat.*` | 恒等兼容层与 43 类名称/中文名表 |
| `Classes/Plants/BattlePlants/CherryBomb.cpp` | 灰化死亡调用新版 `playZombiesAshesAnimation()` |
| `Classes/Zombies/LZZombies.cpp` | `getZombieIsEnterMap` 在战场层/地图尚未绑定时不访问空指针；空动画直接返回 false |
| `Classes/Scenes/GameScene/GSBackgroundLayer.cpp` | `backgroundRunAction` 在背景层不存在时不触发屏幕震动 |
| `scripts/verify_level_data.py` | 校验新版枚举、两处 43 分支、名称表及映射恒等，并校验有效关卡数据 |

## 三、真实进程稳定性验证

环境：macOS arm64，Debug `.app`，加载真实资源后运行。桌面会话处于锁屏，不能完成需要前台焦点的完整手操对局；因此采用**真实引擎进程中的运行时自检**，不是离线 mock：

1. 正常加载 `LoadingScene`、资源清单、Spine 动画与关卡数据后，在同一个 Cocos2D-x 场景中依次构造 43 个真实派生类实例，调用各类的 `createZombie()`、设置位置/行、调用 `setZombieMove(0.016f)`，让引擎调度器实际更新 Spine、光照着色器与定时动作。
2. 3 秒后确认 43 个实例仍全部存活且主循环活跃。
3. 对每个实例按其真实初始护盾/血量分阶段降至 65%、30%、0，再降至 40% 和 0，并调用虚函数 `zombieInjuredEventUpdate()`，实际走各自的一级/二级/破碎护盾、断臂、掉头、倒地、灰化等分支。
4. 生命周期调用完成后继续让调度器运行 2 秒，确认进程仍存活，没有 `SIGSEGV/SIGABRT` 或新崩溃报告。

自检入口只在临时构建中由环境变量 `LAWNFORGE_ZOMBIE_SMOKE` 启用，验证完成后已从源码移除；最终提交的构建再次完成且不含该入口。

### 3.1 运行时发现并修复的稳定性问题

第一轮构造 43/43 后，3 秒前崩溃在 `Zombies::setZombiesListener` 的 `walk_music` 回调：`getZombieIsEnterMap()` 直接解引用尚未绑定的 `controlLayerInformation->_gameMapInformation`。修正为层未绑定或动画为空时安全返回，不再在提前触发的骨骼事件里解引用空指针。

第二轮 43 类全部走完受伤/死亡调用后，下一帧 Spine 事件 `filldown` 崩溃在 `GargantuarZombies::playZombiesFillDownAnimation` → `GSBackgroundLayer::backgroundRunAction()`：背景层不存在时解引用空全局指针。修正为缺少背景层直接返回。最终运行未再出现新崩溃报告。

这两处也是实际生命周期中可能出现的时序边界，不只是测试夹具问题：骨骼事件可能早于战场全局层绑定或晚于其解绑。

### 3.2 最终一次运行结果

日志 `/tmp/pvz_smoke6/run.log`（临时运行产物，不入库）：

```text
[ZombieSmoke] begin types=43
[ZombieSmoke] created id=1 class=CommonZombies hp=200 speed=40 ...
...
[ZombieSmoke] created id=43 class=GargantuarZombies hp=6000 speed=25 ...
[ZombieSmoke] all instantiated count=43; waiting for frames
[ZombieSmoke] frames alive after 3s count=43
[ZombieSmoke] lifecycle calls complete count=43
[ZombieSmoke] frames alive after lifecycle count=43
```

进程仍然存活（PID 92232），崩溃报告目录最新一条仍是修复前的 `PlantsVsZombies-2026-12-19-012101.ips`，最终运行没有新增报告。运行日志中的 `limited max instance of AudioEngine` 是 43 个实例同时播放死亡音效超过平台音源池，属预期资源上限告警，不影响动画、血量或进程。

### 3.3 43 类运行时数值摘要

以下数值直接来自本次真实构造后的 getter 与受伤调用前记录；HP 为基础生命，头/身护盾为对应初始总值，速度为新版实现中的基础移动速度。

| ID | 实现类 | 基础 HP | 头部护盾 | 身体护盾 | 基础速度 |
|---:|---|---:|---:|---:|---:|
| 1 | `CommonZombies` | 200 | 0 | 0 | 40 |
| 2 | `CommonFlagZombies` | 200 | 0 | 0 | 50 |
| 3 | `LmpZombies` | 200 | 0 | 0 | 45 |
| 4 | `BalloonZombies` | 300 | 0 | 0 | 40 |
| 5 | `ConeZombies` | 200 | 600 | 0 | 40 |
| 6 | `ConeZombies3` | 200 | 600 | 0 | 40 |
| 7 | `ConeFlagZombies` | 200 | 600 | 0 | 45 |
| 8 | `DoorZombies` | 200 | 0 | 600 | 40 |
| 9 | `NewspaperZombies` | 200 | 0 | 600 | 40 |
| 10 | `ConeZombies4` | 200 | 800 | 0 | 40 |
| 11 | `ConeZombies2` | 200 | 800 | 0 | 40 |
| 12 | `WoodZombies3` | 200 | 800 | 0 | 40 |
| 13 | `DoorZombies2` | 200 | 0 | 800 | 40 |
| 14 | `WoodZombies2` | 200 | 1000 | 0 | 40 |
| 15 | `StrongNewspaperZombies` | 200 | 0 | 1000 | 40 |
| 16 | `WoodZombies` | 200 | 1000 | 0 | 40 |
| 17 | `DoorZombies3` | 200 | 0 | 1000 | 40 |
| 18 | `CommonDoorZombies` | 200 | 0 | 1200 | 40 |
| 19 | `CommonDoorFlagZombies` | 200 | 0 | 1200 | 42 |
| 20 | `BucketZombies` | 200 | 1200 | 0 | 40 |
| 21 | `BucketFlagZombies` | 200 | 1200 | 0 | 40 |
| 22 | `BucketZombies2` | 200 | 1400 | 0 | 40 |
| 23 | `BucketZombies3` | 200 | 1400 | 0 | 40 |
| 24 | `BucketZombies4` | 200 | 1400 | 0 | 40 |
| 25 | `BucketZombies5` | 200 | 1400 | 0 | 40 |
| 26 | `BonesZombies2` | 200 | 1400 | 0 | 40 |
| 27 | `DoorZombies4` | 200 | 0 | 1600 | 40 |
| 28 | `BucketZombies6` | 200 | 1600 | 0 | 40 |
| 29 | `ConeDoorZombies` | 200 | 600 | 1200 | 35 |
| 30 | `ConeDoorFlagZombies` | 200 | 600 | 1200 | 38 |
| 31 | `BonesZombies` | 200 | 1800 | 0 | 40 |
| 32 | `SnowZombies` | 1800 | 0 | 0 | 35 |
| 33 | `DoorZombies5` | 200 | 0 | 2000 | 40 |
| 34 | `BrickZombies` | 200 | 2000 | 0 | 40 |
| 35 | `BrickZombies2` | 200 | 2000 | 0 | 40 |
| 36 | `BucketDoorZombies` | 200 | 1200 | 1200 | 35 |
| 37 | `BucketDoorFlagZombies` | 200 | 1200 | 1200 | 40 |
| 38 | `Bucket4Door4Zombies` | 200 | 1300 | 1600 | 35 |
| 39 | `NewspaperBrickZombies` | 200 | 2000 | 1000 | 35 |
| 40 | `Brick2Door3Zombies` | 200 | 2000 | 1000 | 35 |
| 41 | `BonesDoor5Zombies` | 200 | 1800 | 2000 | 35 |
| 42 | `BrickDoor5Zombies` | 200 | 2000 | 2000 | 35 |
| 43 | `GargantuarZombies` | 6000 | 0 | 0 | 25 |

## 四、构建与离线回归

| 检查 | 命令 | 结果 |
|---|---|---|
| macOS Debug 构建（含临时运行时自检的最终验证构建） | `cmake --build . -j$(sysctl -n hw.ncpu)`（`PlantsVsZombies/build-mac`） | `BUILD_EXIT=0`，日志 `/tmp/zport_build17.log` |
| 移除临时自检后的最终交付构建 | 同左 | `BUILD_EXIT=0`，日志 `/tmp/zport_build_final.log` |
| 关卡数据/源码一致性 | `python3 scripts/verify_level_data.py` | 退出码 0；引擎事实 `ZombiesType max=43`、43 个有效值、工厂 43 分支、兼容映射 43；有效引用世界 4 个、208 关、0 failed、2 warnings；17 个原始文件 884 关结构检查 0 failed、9 warnings、1 个已知发行缺陷 |
| PR #2 注册表/状态效果离线单测 | `/tmp/pr2_test/new_test` | 退出码 0，`ALL TESTS PASSED` |
| 补丁完整性 | `git diff --check` | 无输出、退出码 0 |

已知边界：本轮完成的是构建、全部可引用关卡数据校验、43 类真实实例化/逐帧渲染/护盾破碎/受伤/死亡的进程内回归；由于运行验证期间桌面锁屏，没有把“操作 UI 打完一整局新版僵尸对局”列为已验证项。原有 PR #4 的第一关波次/选卡/胜利日志与守卫仍随前置提交保留，但其完整手操复验也受同一锁屏条件限制。

## 五、审阅要点

- 请重点审阅 `Zombies.h` 入口替换、43 分支工厂、新版类对旧接口的覆盖，以及两处生命周期空指针守卫。
- 实时日志仍保留 `[Battle]` 的击杀/命中/种植/波次诊断；它们只读状态并输出日志，不参与胜负或数值计算。
- 不修改 `cocos2d/`、不修改数值以迁就旧类、不将 43 类投影为 14 类；本 PR 仅提交源码、校验脚本与文档，不合并，等待审阅。

# 关卡数据与第一关可玩性审计

- 分支：`fix/level-data-and-gameplay-audit`，基线 `main@16c3e8d`。
- 引擎：本仓库旧版（14 种僵尸、13 种植物）。发行资源：新版编号体系（43 种僵尸）。二者直接混用是本次缺陷的背景。
- 结论：第一关“只出一只、瞬间结算”不是随机数或缓存问题，而是 **发行数据退化 + 类型编号代际错位 + 结算只看波次计数** 三重原因叠加。运行时现以同包完整关卡表修复退化指纹，并在消费层校验、计数、失败闭合。第一关现可真实进行 5 波共 26 只普通僵尸的战斗，既可能正常胜利，也会因防守不足真实失败。

## 1. 复现与证据链

游戏版本在本机 macOS Debug 构建运行。修复前从“现代世界 → 第一关 → 选卡 → 开始战斗”进入后，日志只有一次 `[Warning] Unsupported zombies type skipped`，随后进度条直接到 100%、小推车存活数不变且结算为胜利；没有任何植物参战。

调查顺序：

1. 用 `OpenLevelData` 的解密算法离线解开 `PlantsVsZombies/Resources/resources/Text/GameDataModernWorld.reanim.compiled`（49532 字节密文 → 24766 字节明文 JSON）。它是单字节半字节替换：每两个字符 `(c0-'x')<<4 | ((c1-'z')&0xF)`；并非图片或压缩包。明文已经是完整 JSON。
2. `GameText/TextPath.xml` 将该世界的常规与困难键指向 `GameDataModernWorld*.reanim.compiled`。仓库 `LoadingScene::ensureWorldDataKeys()` 另把内部键 `GAMEWORLD_1DATAS(_DIF)` 指向 `GameDataModernWorld(Dif)`，与上游 2101 的资源引用方式一致；旧引擎解码路径本身能读到完整数据，不是读错文件或字段名。
3. 默认常规表的 `Level_1` 原始内容为：

   ```json
   {"IsEncryption":false,"UserLose":430,"CoinNumbers":50,"Frequency":1,"ZombiesType":[43],"MunchZombiesFrequency":[],"FirstFrequencyTime":1,"GameType":[],"CarNumbers":5,"UserPlantsNumbers":10,"ZombiesNumbers":[1],"ZombiesTypeProbability":[[100,0,0],[100,0,0],[100,0,0],[100,0,0],[100,0,0],[100,0,0]]}
   ```

   它是特殊单波关：1 秒后 1 波、1 只原始编号 43。上游 2101 `LZZombies.h` 中 43 是新版 `GargantuarZombies`，而本仓库 `Classes/Zombies/Zombies.h` 的枚举只到 14；上游同编号 2、5… 的含义也大量不同（新版 2 是普通旗帜僵尸，旧版 2 是路障僵尸）。
4. 修复前 `SPSBackgroundLayer::createMordernPreviewZombies()` 的工厂对非法值返回未初始化指针，选卡预览即可能崩溃；先前已加空指针保护。战斗中 `GSAnimationLayer::createDifferentZombies()` 对非法类型返回空，`createZombies()` 却返回 `void`；`GSControlLayer::createZombies()` 不加区分地把波次加一并把进度条推进到 100%。之后 `judgeLevelIsFinished()` 只查 `ZombiesGroup.empty() && frequency >= Frequency`，于是 0 只生成被当作清场胜利。小推车/离场死亡也共用同一清场计数，这是原引擎既有语义，日志中另有区分证据。
5. 核对官方安装包解包目录 `/tmp/pvz_assets/vfs/resources/Text/`：仓库资源是未改写的厂商数据。同包 `GameDataModernWorld2.reanim.compiled`（及 `_0`）是 52 关的完整版本，与默认文件逐关比较只有 `Level_1` 不同；其第一关是 5 波 `[1,3,3,3,10]`，全为新版编号 1（普通僵尸）。上游 2101 的 `LZLevelData.cpp` 字段解析与旧引擎一致，`LZModernWorld.cpp` 也确实只引默认文件。因此这不是解析错位，而是发行数据把首关留成了退化占位，且旧引擎缺少新版类型与安全检查。

## 2. 修复内容

| 文件 | 改动与目的 |
|---|---|
| `PlantsVsZombies/Classes/Based/ZombieTypeCompat.h/.cpp`（新增） | 显式登记上游 43 类到旧引擎 14 类的兼容映射；按整份文档的编号判断 `Extended43` / `Legacy14`；提供名称、中文名、描述。 |
| `PlantsVsZombies/Classes/Based/LevelData.h/.cpp` | 容错解 BOM/明文/单次密文；逐字段检查 rapidjson 类型和取值范围，失败时拒绝可玩；对整表原始类型映射为引擎类型；保存有效文件名、兼容说明和校验错误。仅当厂包常规现代世界命中退化四元组指纹时切换到同包完整伴侣表，并再次验证首关（`Frequency>1` 且 `ZombiesNumbers.size()>=Frequency`）；伴侣不可用时拒绝开局，绝不静默退回。 |
| `PlantsVsZombies/Classes/Scenes/GameScene/GSZombiesAppearControl.cpp` | 选型只累积可实例化类型的有效概率质量；按总有效质量归一化抽样；跳过非法列并提供合法回退；无合法质量时返回 `None` 并记录错误；数量读取加边界与正值保护。 |
| `.../GSAnimationLayer.h/.cpp` | 工厂初始化指针为 `nullptr`；`createZombies()` 改为 `bool`，仅真正实例化并入组才返回 `true` 并计数，失败明确报错；存活模式创建入口也判空。 |
| `.../GSControlLayer.h/.cpp` | 记录本局 `_totalZombiesSpawned` 与 `_waveSpawnFailed`。数据无效则冻结刷怪；整波零生成必须报错且冻结，不自增、不推条。部分生成只报错但仍保留真实计数。胜利必须同时满足可玩数据、无生成失败、总生成数 >0、所有波已生成、场上无僵尸；输出波次/请求/实际生成/场上数、伤害与最终胜负原因诊断。 |
| `PlantsVsZombies/Classes/Scenes/WorldScene/World_1.cpp` | 加载和进关日志记录实际数据文件、难度、解析/可玩状态、映射后的类型；解析失败打印 `getLastError()`，不隐藏。 |
| `PlantsVsZombies/Classes/Zombies/Zombies.h/.cpp` | 新增 `isValidZombiesType()` 精确列出 14 个合法枚举；死亡清理时记录类型/位置；僵尸进屋或踩花坛触发真实失败时记录结果、原因和类型。 |
| `PlantsVsZombies/Classes/Plants/EmissionPlants/Bullet/Bullet.h/.cpp` | 实机射击暴露出第二个独立崩溃：`Bullet` 经基类指针多态 `delete`，基类析构非虚，macOS libc++ 发 `SIGILL`。改为 `virtual ~Bullet()` 并记录命中与护盾/本体剩余血量，作为植物真实伤害证据。 |
| `PlantsVsZombies/Resources/resources/Text/Bloom.fsh`、`.gitignore` | 首个僵尸出现时 `Zombies::getHighLight()` 读取 `Bloom.fsh`，发行包与本仓库均缺少，导致 GL program 链接断言崩溃。补一份峰值为 `intensity` 的白/黑闪烁片元着色器；忽略规则仅精确放行该文件，不放行其他解包素材。 |
| `scripts/verify_level_data.py`（新增） | 不启动引擎的全量离线审计：解码、解析关卡、从 C++ 源提取枚举/工厂/映射做交叉检查，按与运行时相同规则模拟退化修复；输出人类摘要、Markdown 关卡表与 JSON。 |

设计取舍：

- **不改原厂数据文件**。保持归档字节可追溯，修复显式记录在 `[LevelData][COMPAT]` 日志与校验器里。改厂商密文会掩盖退化来源，并让后续资源升级难追溯。
- **不假装旧引擎拥有 43 种新僵尸**。完整还原需要移植 30 余个新类、骨骼、动画、技能与平衡；本 PR 的范围是让现有版本安全可玩、无静默假胜利。因此 43→14 是明示的近似映射，数值与行为差异在下一节列出，属于剩余保真度限制。
- 第 34 关个别概率行和不是 100 属于合法数据偏差：引擎按正概率质量和加权抽取，离线只告警。未引用变体的 `MunchZombiesFrequency` 越界也只影响旗标位置、不阻止波次，记录为告警。

## 3. 新版编号到旧引擎的映射

规则：同名同职能精确映射；旗帜保留旗帜属性；头盾按有效血量就近到旧 `Cone(头600/总800)` 或 `Bucket(头1200/总1400)`；纯身盾到旧 `CommonDoor(身1200)`；混合盾到 `ConeDoor(总2000)` / `BucketDoor(总2600)`；Balloon 无飞行目标，降为无盾基础普通僵尸；Gargantuar 降为唯一无盾、高血、慢速的重型 `SnowZombies(1600HP/25速)`，因此新版 6000HP 巨人被显著削弱。下表引擎名均由本仓库实际枚举与工厂核对。

| 新版编号 | 新版类名 | 旧枚举 | 旧引擎类名 | 对应说明 |
|---:|---|---:|---|---|
| 1 | `CommonZombies` | 1 | `CommonZombies`（普通僵尸） | 精确 |
| 2 | `CommonFlagZombies` | 8 | `CommonFlagZombies`（普通旗帜僵尸） | 普通旗帜 |
| 3 | `LmpZombies` | 7 | `LmpZombies`（小鬼僵尸） | 精确 |
| 4 | `BalloonZombies` | 1 | `CommonZombies`（普通僵尸） | 无护盾基础型（无飞行类可映射） |
| 5 | `ConeZombies` | 2 | `ConeZombies`（路障僵尸） | 精确 |
| 6 | `ConeZombies3` | 2 | `ConeZombies`（路障僵尸） | 头盾 600 |
| 7 | `ConeFlagZombies` | 9 | `ConeFlagZombies`（路障旗帜僵尸） | 精确（旗帜） |
| 8 | `DoorZombies` | 4 | `CommonDoorZombies`（铁栅门僵尸） | 身体护盾 600 |
| 9 | `NewspaperZombies` | 4 | `CommonDoorZombies`（铁栅门僵尸） | 身体护盾 600 |
| 10 | `ConeZombies4` | 2 | `ConeZombies`（路障僵尸） | 头盾 800 |
| 11 | `ConeZombies2` | 2 | `ConeZombies`（路障僵尸） | 头盾 800 |
| 12 | `WoodZombies3` | 2 | `ConeZombies`（路障僵尸） | 头盾 800，有效血量 1000 -> Cone 800 |
| 13 | `DoorZombies2` | 4 | `CommonDoorZombies`（铁栅门僵尸） | 身体护盾 800 |
| 14 | `WoodZombies2` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1000，有效血量 1200 -> Bucket 1400 |
| 15 | `StrongNewspaperZombies` | 4 | `CommonDoorZombies`（铁栅门僵尸） | 身体护盾 1000 |
| 16 | `WoodZombies` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1000，有效血量 1200 -> Bucket 1400 |
| 17 | `DoorZombies3` | 4 | `CommonDoorZombies`（铁栅门僵尸） | 身体护盾 1000 |
| 18 | `CommonDoorZombies` | 4 | `CommonDoorZombies`（铁栅门僵尸） | 精确 |
| 19 | `CommonDoorFlagZombies` | 11 | `CommonDoorFlagZombies`（铁栅门旗帜僵尸） | 精确（旗帜） |
| 20 | `BucketZombies` | 3 | `BucketZombies`（铁桶僵尸） | 精确 |
| 21 | `BucketFlagZombies` | 10 | `BucketFlagZombies`（铁桶旗帜僵尸） | 精确（旗帜） |
| 22 | `BucketZombies2` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1400 |
| 23 | `BucketZombies3` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1400 |
| 24 | `BucketZombies4` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1400 |
| 25 | `BucketZombies5` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1400 |
| 26 | `BonesZombies2` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1400 |
| 27 | `DoorZombies4` | 4 | `CommonDoorZombies`（铁栅门僵尸） | 身体护盾 1600 |
| 28 | `BucketZombies6` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1600 |
| 29 | `ConeDoorZombies` | 5 | `ConeDoorZombies`（路障铁栅门僵尸） | 精确 |
| 30 | `ConeDoorFlagZombies` | 12 | `ConeDoorFlagZombies`（路障铁栅门旗帜僵尸） | 精确（旗帜） |
| 31 | `BonesZombies` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 1800 |
| 32 | `SnowZombies` | 14 | `SnowZombies`（雪人僵尸） | 精确 |
| 33 | `DoorZombies5` | 4 | `CommonDoorZombies`（铁栅门僵尸） | 身体护盾 2000 |
| 34 | `BrickZombies` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 2000 |
| 35 | `BrickZombies2` | 3 | `BucketZombies`（铁桶僵尸） | 头盾 2000 |
| 36 | `BucketDoorZombies` | 6 | `BucketDoorZombies`（铁桶铁栅门僵尸） | 精确 |
| 37 | `BucketDoorFlagZombies` | 13 | `BucketDoorFlagZombies`（铁桶铁栅门旗帜僵尸） | 精确（旗帜） |
| 38 | `Bucket4Door4Zombies` | 6 | `BucketDoorZombies`（铁桶铁栅门僵尸） | 头盾 1300 + 身盾 1600 |
| 39 | `NewspaperBrickZombies` | 6 | `BucketDoorZombies`（铁桶铁栅门僵尸） | 头盾 2000 + 身盾 1000 |
| 40 | `Brick2Door3Zombies` | 6 | `BucketDoorZombies`（铁桶铁栅门僵尸） | 头盾 2000 + 身盾 1000 |
| 41 | `BonesDoor5Zombies` | 6 | `BucketDoorZombies`（铁桶铁栅门僵尸） | 头盾 1800 + 身盾 2000 |
| 42 | `BrickDoor5Zombies` | 6 | `BucketDoorZombies`（铁桶铁栅门僵尸） | 头盾 2000 + 身盾 2000 |
| 43 | `GargantuarZombies` | 14 | `SnowZombies`（雪人僵尸） | 无护盾高血量慢速巨人 -> 旧引擎唯一无护盾重型特殊僵尸 |

## 4. 离线验证

命令与退出码：

```bash
python3 scripts/verify_level_data.py --md /tmp/level_effective_tables.md --json /tmp/level_audit.json
# exit 0
```

- 引擎事实交叉检查：枚举有效 `1..14`，工厂可实例化 `1..14`，兼容映射 43 条。
- `TextPath.xml` 引用的世界文件 4 个全部存在：现代世界常规/困难、大地图常规/困难。
- 全库原始 `GameData*` 17 个文件、884 个关卡对象：结构错误 0、告警 9、已知厂包缺陷 1 个文件。它们均含新版编号；`reanim1.compiled` 是名不副实的明文副本，除此之外 `_0.._3` 是布局/数值变体，未由默认 TextPath 引用。
- 按运行时等价修复后的有效表：4 个世界、208 关，0 失败、2 告警、0 无效世界。告警为现代世界困难 L34 第18波有效概率和105，大地图困难 L34 第4波和90、第18波和105；概率均非负，归一化后可正常选型。
- 检查项包括：关卡键齐全、Frequency>0、FirstFrequencyTime>=0、基础数量数组长度与正值、概率行数、每行有效质量、概率列越界、所有原始类型可映射到工厂可 new 的引擎类、GameType 数值范围及对应参数。它验证结构/可生成性，不替代玩法平衡或逐怪实机验证。

原始扫描摘要：

```text
effective referenced worlds: 4 worlds, 208 levels checked, 0 failed, 2 warnings, 0 invalid worlds
all raw GameData* files    : 17 files, 884 levels structurally checked, 0 failed, 9 warnings, 1 file(s) with known shipped defect
RESULT: ALL EFFECTIVE REFERENCED LEVELS PASS
```

## 5. 全关卡摘要（运行时有效表）

- 常规现代世界取 `GameDataModernWorld2.reanim.compiled`，仅替换退化指纹命中的默认表；困难、大地图常规/困难保持其被引用原件。
- 列说明：每波基础数是 `ZombiesNumbers`；实际每波只数由原引擎 `base + rand()%base` 得出（例如基础1→1，3→3..5，10→10..19，13→13..25），因此配置总数不是固定实数。`Frequency` 是总波数。类型列保留原始编号与实际映射；特殊规则列保留 `GameType` 编码与读取到的参数。原引擎波次推进还受首波延迟、当前存活数和最长等待间隔共同控制，并不要求每波完全清空才刷下一波。

### 5.1 现代世界 · 常规（52 关，修复后）

| 关卡 | 总波数 Frequency | 首波延迟 FirstFrequencyTime | 每波基础僵尸数 ZombiesNumbers | 出现的僵尸种类（原始编号 → 引擎近似类） | 特殊规则 GameType | 数据校验 |
|---:|---:|---:|---|---|---|---|
| 1 | 5 | 18 | [1, 3, 3, 3, 10] | 1=普通僵尸（精确） | CarNumbers(3)；CarNumbers=5 | PASS |
| 2 | 10 | 18 | [1, 2, 3, 3, 10, 4, 4, 4, 4, 10] | 1=普通僵尸（精确） | NoPlants(8)；NoPlants=[[0, 0], [0, 1], [0, 2], [0, 3], [0, 4], [1, 0], [1, 1], [1, 2], [1, 3], [1, 4]] | PASS |
| 3 | 10 | 18 | [1, 2, 3, 3, 10, 4, 4, 4, 4, 10] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸 | BigZombies(7) | PASS |
| 4 | 10 | 18 | [1, 2, 3, 3, 10, 4, 3, 3, 4, 10] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、5=ConeZombies→2=路障僵尸 | 无 | PASS |
| 5 | 10 | 18 | [1, 2, 3, 3, 10, 4, 4, 4, 4, 10] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸 | SmallZombies(6) | PASS |
| 6 | 15 | 16 | [1, 2, 3, 4, 11, 4, 5, 4, 5, 10, 4, 4, 3, 4, 11] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸 | 无 | PASS |
| 7 | 10 | 18 | [1, 2, 3, 3, 10, 4, 4, 4, 4, 10] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、5=ConeZombies→2=路障僵尸 | NoPlants(8)；NoPlants=[[0, 0], [0, 1], [0, 2], [0, 3], [0, 4], [3, 0], [3, 1], [3, 2], [3, 3], [3, 4]] | PASS |
| 8 | 15 | 16 | [1, 2, 3, 3, 9, 4, 3, 4, 4, 10, 4, 5, 5, 4, 11] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、5=ConeZombies→2=路障僵尸 | CarNumbers(3)；CarNumbers=5 | PASS |
| 9 | 20 | 18 | [1, 2, 3, 4, 8, 5, 4, 5, 4, 9, 5, 4, 5, 4, 8, 5, 6, 5, 6, 10] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、7=ConeFlagZombies→9=路障旗帜僵尸 | 无 | PASS |
| 10 | 20 | 18 | [1, 2, 3, 3, 7, 5, 4, 5, 4, 8, 5, 4, 5, 4, 8, 5, 6, 7, 6, 10] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、5=ConeZombies→2=路障僵尸 | ZombiesInvisible(5) | PASS |
| 11 | 15 | 18 | [1, 2, 3, 3, 7, 5, 4, 5, 4, 8, 5, 6, 5, 6, 10] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、5=ConeZombies→2=路障僵尸 | 无 | PASS |
| 12 | 20 | 18 | [1, 2, 3, 3, 10, 5, 4, 5, 4, 10, 5, 6, 5, 6, 10, 5, 6, 5, 7, 10] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、18=CommonDoorZombies→4=铁栅门僵尸 | 无 | PASS |
| 13 | 20 | 18 | [1, 2, 3, 3, 10, 5, 4, 5, 4, 10, 5, 6, 5, 6, 10, 7, 6, 7, 6, 10] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、20=BucketZombies→3=铁桶僵尸 | NoPlants(8)；NoPlants=[[0, 0], [1, 1], [2, 2], [3, 3], [4, 4], [4, 0], [3, 1], [1, 3], [0, 4]] | PASS |
| 14 | 15 | 18 | [1, 2, 3, 3, 9, 5, 4, 5, 4, 10, 5, 6, 5, 7, 10] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、5=ConeZombies→2=路障僵尸、18=CommonDoorZombies→4=铁栅门僵尸 | ZombiesInvisible(5) | PASS |
| 15 | 15 | 18 | [1, 2, 2, 3, 9, 4, 5, 4, 5, 10, 6, 5, 5, 6, 11] | 2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸 | 无 | PASS |
| 16 | 15 | 18 | [1, 2, 3, 3, 9, 5, 4, 5, 4, 10, 5, 6, 5, 7, 12] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、5=ConeZombies→2=路障僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸 | FlowerPosition(2)、CarNumbers(3)；FlowerPosition=5，CarNumbers=3 | PASS |
| 17 | 15 | 18 | [1, 2, 3, 3, 9, 5, 4, 5, 4, 12, 5, 6, 5, 7, 12] | 2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、18=CommonDoorZombies→4=铁栅门僵尸 | 无 | PASS |
| 18 | 10 | 18 | [1, 2, 2, 4, 9, 5, 4, 5, 7, 12] | 1=普通僵尸（精确）、5=ConeZombies→2=路障僵尸、4=BalloonZombies→1=普通僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、20=BucketZombies→3=铁桶僵尸 | UserPlantsNumbers(4)；UserPlantsNumbers=50 | PASS |
| 19 | 10 | 18 | [1, 2, 3, 4, 9, 5, 4, 5, 8, 15] | 1=普通僵尸（精确）、7=ConeFlagZombies→9=路障旗帜僵尸、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸 | ZombiesInvisible(5) | PASS |
| 20 | 10 | 18 | [1, 2, 2, 4, 10, 4, 6, 5, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、5=ConeZombies→2=路障僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸 | 无 | PASS |
| 21 | 15 | 18 | [1, 2, 2, 4, 9, 5, 4, 5, 4, 15, 7, 5, 6, 8, 13] | 1=普通僵尸（精确）、9=NewspaperZombies→4=铁栅门僵尸、4=BalloonZombies→1=普通僵尸、3=LmpZombies→7=小鬼僵尸、20=BucketZombies→3=铁桶僵尸 | SmallZombies(6) | PASS |
| 22 | 10 | 18 | [1, 2, 2, 4, 9, 5, 6, 5, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、5=ConeZombies→2=路障僵尸、9=NewspaperZombies→4=铁栅门僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸、20=BucketZombies→3=铁桶僵尸 | 无 | PASS |
| 23 | 10 | 18 | [1, 2, 3, 3, 9, 5, 4, 5, 8, 15] | 1=普通僵尸（精确）、5=ConeZombies→2=路障僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸 | UserPlantsNumbers(4)；UserPlantsNumbers=60 | PASS |
| 24 | 15 | 18 | [1, 2, 3, 3, 9, 5, 4, 5, 4, 13, 7, 8, 6, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、9=NewspaperZombies→4=铁栅门僵尸、20=BucketZombies→3=铁桶僵尸、18=CommonDoorZombies→4=铁栅门僵尸 | ZombiesInvisible(5) | PASS |
| 25 | 15 | 18 | [1, 2, 3, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、20=BucketZombies→3=铁桶僵尸 | 无 | PASS |
| 26 | 15 | 18 | [1, 2, 2, 4, 9, 5, 4, 5, 4, 13, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、9=NewspaperZombies→4=铁栅门僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、5=ConeZombies→2=路障僵尸、18=CommonDoorZombies→4=铁栅门僵尸、20=BucketZombies→3=铁桶僵尸 | SmallZombies(6) | PASS |
| 27 | 15 | 18 | [1, 2, 2, 4, 10, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、5=ConeZombies→2=路障僵尸、4=BalloonZombies→1=普通僵尸、18=CommonDoorZombies→4=铁栅门僵尸、20=BucketZombies→3=铁桶僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸 | BigZombies(7) | PASS |
| 28 | 15 | 18 | [1, 2, 2, 3, 10, 5, 4, 5, 4, 12, 7, 5, 6, 9, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、9=NewspaperZombies→4=铁栅门僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸 | 无 | PASS |
| 29 | 15 | 18 | [1, 2, 2, 4, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、5=ConeZombies→2=路障僵尸、18=CommonDoorZombies→4=铁栅门僵尸、20=BucketZombies→3=铁桶僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸 | UserPlantsNumbers(4)；UserPlantsNumbers=50 | PASS |
| 30 | 15 | 18 | [1, 2, 3, 3, 11, 5, 4, 5, 4, 12, 5, 6, 5, 7, 12] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、9=NewspaperZombies→4=铁栅门僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸 | 无 | PASS |
| 31 | 15 | 18 | [1, 2, 2, 3, 11, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、5=ConeZombies→2=路障僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、18=CommonDoorZombies→4=铁栅门僵尸、29=ConeDoorZombies→5=路障铁栅门僵尸 | CreateWall(0)、CarNumbers(3)；CarNumbers=5 | PASS |
| 32 | 10 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸、20=BucketZombies→3=铁桶僵尸、30=ConeDoorFlagZombies→12=路障铁栅门旗帜僵尸 | NoPlants(8)；NoPlants=[[4, 2], [4, 3], [2, 4], [0, 2], [0, 3], [1, 1], [2, 0], [3, 1]] | PASS |
| 33 | 15 | 18 | [1, 2, 2, 4, 10, 5, 4, 5, 4, 13, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸、29=ConeDoorZombies→5=路障铁栅门僵尸、30=ConeDoorFlagZombies→12=路障铁栅门旗帜僵尸 | 无 | PASS |
| 34 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 13, 7, 8, 6, 9, 15] | 3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、5=ConeZombies→2=路障僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、18=CommonDoorZombies→4=铁栅门僵尸、29=ConeDoorZombies→5=路障铁栅门僵尸 | SmallZombies(6) | PASS |
| 35 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 5, 8, 12] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、32=SnowZombies→14=雪人僵尸 | 无 | PASS |
| 36 | 15 | 18 | [1, 2, 2, 4, 11, 5, 4, 5, 4, 12, 5, 6, 5, 6, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、30=ConeDoorFlagZombies→12=路障铁栅门旗帜僵尸、32=SnowZombies→14=雪人僵尸 | CarNumbers(3)；CarNumbers=3 | PASS |
| 37 | 20 | 18 | [1, 2, 2, 3, 11, 5, 4, 5, 4, 12, 5, 5, 5, 6, 12, 5, 6, 7, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、5=ConeZombies→2=路障僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸、29=ConeDoorZombies→5=路障铁栅门僵尸 | ZombiesInvisible(5) | PASS |
| 38 | 15 | 18 | [1, 2, 2, 3, 11, 5, 4, 5, 4, 13, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、8=DoorZombies→4=铁栅门僵尸、16=WoodZombies→3=铁桶僵尸、29=ConeDoorZombies→5=路障铁栅门僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 39 | 15 | 18 | [1, 2, 2, 3, 5, 4, 4, 5, 6, 11, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、30=ConeDoorFlagZombies→12=路障铁栅门旗帜僵尸、37=BucketDoorFlagZombies→13=铁桶铁栅门旗帜僵尸 | NoPlants(8)；NoPlants=[[0, 0], [1, 1], [2, 2], [1, 3], [0, 4], [3, 2], [4, 1], [4, 3], [5, 0], [5, 4]] | PASS |
| 40 | 15 | 18 | [1, 2, 2, 3, 12, 5, 4, 5, 4, 5, 7, 5, 6, 8, 15] | 3=LmpZombies→7=小鬼僵尸、5=ConeZombies→2=路障僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、18=CommonDoorZombies→4=铁栅门僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸 | CarNumbers(3)；CarNumbers=3 | PASS |
| 41 | 10 | 18 | [1, 2, 2, 3, 5, 5, 10, 6, 8, 15] | 1=普通僵尸（精确）、9=NewspaperZombies→4=铁栅门僵尸、18=CommonDoorZombies→4=铁栅门僵尸、30=ConeDoorFlagZombies→12=路障铁栅门旗帜僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸、4=BalloonZombies→1=普通僵尸 | SmallZombies(6) | PASS |
| 42 | 15 | 18 | [1, 2, 2, 3, 11, 5, 4, 5, 4, 12, 7, 5, 6, 9, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、4=BalloonZombies→1=普通僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸 | 无 | PASS |
| 43 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、18=CommonDoorZombies→4=铁栅门僵尸、30=ConeDoorFlagZombies→12=路障铁栅门旗帜僵尸、37=BucketDoorFlagZombies→13=铁桶铁栅门旗帜僵尸 | 无 | PASS |
| 44 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 7, 5, 6, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、5=ConeZombies→2=路障僵尸、9=NewspaperZombies→4=铁栅门僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 45 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、18=CommonDoorZombies→4=铁栅门僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸、37=BucketDoorFlagZombies→13=铁桶铁栅门旗帜僵尸 | SmallZombies(6) | PASS |
| 46 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 7, 6, 8, 15] | 3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、29=ConeDoorZombies→5=路障铁栅门僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 47 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 6, 6, 9, 15] | 1=普通僵尸（精确）、5=ConeZombies→2=路障僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、30=ConeDoorFlagZombies→12=路障铁栅门旗帜僵尸、37=BucketDoorFlagZombies→13=铁桶铁栅门旗帜僵尸 | SmallZombies(6) | PASS |
| 48 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 7, 5, 6, 9, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、9=NewspaperZombies→4=铁栅门僵尸、20=BucketZombies→3=铁桶僵尸、29=ConeDoorZombies→5=路障铁栅门僵尸、37=BucketDoorFlagZombies→13=铁桶铁栅门旗帜僵尸 | NoPlants(8)；NoPlants=[[0, 0], [1, 1], [2, 2], [6, 2], [7, 3], [8, 4], [4, 1], [4, 3]] | PASS |
| 49 | 15 | 18 | [1, 2, 2, 3, 11, 5, 4, 5, 4, 12, 5, 6, 5, 6, 15] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、16=WoodZombies→3=铁桶僵尸、19=CommonDoorFlagZombies→11=铁栅门旗帜僵尸、29=ConeDoorZombies→5=路障铁栅门僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸 | CreateWall(0) | PASS |
| 50 | 20 | 18 | [1, 2, 2, 4, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 13, 5, 6, 7, 8, 14] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、30=ConeDoorFlagZombies→12=路障铁栅门旗帜僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |
| 51 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 6, 5, 6, 7, 13, 7, 6, 7, 8, 14, 6, 8, 6, 9, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、20=BucketZombies→3=铁桶僵尸、43=GargantuarZombies→14=雪人僵尸 | CreateWall(0) | PASS |
| 52 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 6, 5, 6, 7, 14, 7, 8, 7, 9, 16] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、7=ConeFlagZombies→9=路障旗帜僵尸、16=WoodZombies→3=铁桶僵尸、21=BucketFlagZombies→10=铁桶旗帜僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |

### 5.2 现代世界 · 困难（52 关）

| 关卡 | 总波数 Frequency | 首波延迟 FirstFrequencyTime | 每波基础僵尸数 ZombiesNumbers | 出现的僵尸种类（原始编号 → 引擎近似类） | 特殊规则 GameType | 数据校验 |
|---:|---:|---:|---|---|---|---|
| 1 | 5 | 18 | [1, 2, 3, 3, 10] | 1=普通僵尸（精确） | AtLeastSunNumbers(1)、FlowerPosition(2)、CarNumbers(3)；AtLeastSunNumbers=1700，FlowerPosition=2，CarNumbers=5 | PASS |
| 2 | 10 | 18 | [1, 2, 2, 3, 8, 4, 4, 5, 7, 10] | 1=普通僵尸（精确） | AtLeastSunNumbers(1)、NoPlants(8)；AtLeastSunNumbers=3500，NoPlants=[[0, 0], [0, 1], [0, 2], [0, 3], [0, 4], [1, 0], [1, 1], [1, 2], [1, 3], [1, 4]] | PASS |
| 3 | 10 | 18 | [1, 2, 2, 3, 8, 4, 5, 4, 7, 10] | 1=普通僵尸（精确）、6=ConeZombies3→2=路障僵尸 | CarNumbers(3)、UserPlantsNumbers(4)、BigZombies(7)；CarNumbers=5，UserPlantsNumbers=20 | PASS |
| 4 | 10 | 18 | [1, 2, 2, 3, 9, 4, 4, 3, 6, 10] | 2=CommonFlagZombies→8=普通旗帜僵尸、6=ConeZombies3→2=路障僵尸、10=ConeZombies4→2=路障僵尸 | AtLeastSunNumbers(1)、CarNumbers(3)；AtLeastSunNumbers=4000，CarNumbers=5 | PASS |
| 5 | 10 | 18 | [1, 2, 2, 3, 8, 4, 4, 5, 7, 10] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸 | SmallZombies(6) | PASS |
| 6 | 15 | 16 | [1, 2, 2, 3, 9, 4, 5, 4, 5, 10, 5, 6, 5, 7, 11] | 1=普通僵尸（精确）、6=ConeZombies3→2=路障僵尸、12=WoodZombies3→2=路障僵尸 | UserPlantsNumbers(4)、BigZombies(7)；UserPlantsNumbers=23 | PASS |
| 7 | 10 | 18 | [1, 2, 2, 3, 8, 4, 5, 5, 7, 10] | 3=LmpZombies→7=小鬼僵尸、10=ConeZombies4→2=路障僵尸、12=WoodZombies3→2=路障僵尸 | AtLeastSunNumbers(1)、CarNumbers(3)、NoPlants(8)；AtLeastSunNumbers=2800，CarNumbers=5，NoPlants=[[0, 0], [0, 1], [0, 2], [0, 3], [0, 4], [3, 0], [3, 1], [3, 2], [3, 3], [3, 4]] | PASS |
| 8 | 15 | 16 | [1, 2, 2, 3, 9, 4, 5, 4, 5, 10, 5, 6, 5, 7, 11] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸 | CarNumbers(3)；CarNumbers=5 | PASS |
| 9 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 5, 7, 12, 5, 7, 6, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、8=DoorZombies→4=铁栅门僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸 | FlowerPosition(2)、SmallZombies(6)；FlowerPosition=4 | PASS |
| 10 | 20 | 18 | [1, 2, 2, 3, 10, 5, 4, 5, 4, 12, 5, 6, 6, 5, 12, 6, 7, 7, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、12=WoodZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸 | CreateWall(0)、AtLeastSunNumbers(1)、ZombiesInvisible(5)；AtLeastSunNumbers=5500 | PASS |
| 11 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 5, 7, 12, 6, 7, 6, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、10=ConeZombies4→2=路障僵尸、22=BucketZombies2→3=铁桶僵尸 | CarNumbers(3)、ZombiesInvisible(5)；CarNumbers=5 | PASS |
| 12 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 5, 7, 12, 6, 7, 6, 8, 15] | 1=普通僵尸（精确）、6=ConeZombies3→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、22=BucketZombies2→3=铁桶僵尸 | CarNumbers(3)、UserPlantsNumbers(4)、SmallZombies(6)；CarNumbers=3，UserPlantsNumbers=40 | PASS |
| 13 | 20 | 18 | [1, 2, 2, 3, 10, 5, 4, 5, 4, 12, 5, 6, 5, 6, 12, 6, 7, 6, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、17=DoorZombies3→4=铁栅门僵尸、22=BucketZombies2→3=铁桶僵尸 | CreateWall(0)、NoPlants(8)；NoPlants=[[0, 0], [1, 1], [2, 2], [3, 3], [4, 4], [4, 0], [3, 1], [1, 3], [0, 4]] | PASS |
| 14 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 6, 7, 12, 6, 7, 6, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、12=WoodZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸 | AtLeastSunNumbers(1)、ZombiesInvisible(5)；AtLeastSunNumbers=5700 | PASS |
| 15 | 20 | 18 | [1, 2, 2, 3, 9, 4, 5, 4, 5, 10, 5, 6, 5, 7, 11, 6, 7, 6, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、23=BucketZombies3→3=铁桶僵尸 | CreateWall(0)、NoPlants(8)；NoPlants=[[2, 0], [2, 1], [2, 2], [2, 3], [2, 4], [0, 0], [0, 1], [0, 2], [0, 3], [0, 4]] | PASS |
| 16 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 5, 6, 12, 5, 6, 7, 14, 7, 6, 7, 8, 7, 16] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、10=ConeZombies4→2=路障僵尸、27=DoorZombies4→4=铁栅门僵尸 | FlowerPosition(2)、CarNumbers(3)；FlowerPosition=5，CarNumbers=3 | PASS |
| 17 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 5, 6, 5, 7, 12, 6, 6, 5, 8, 14, 6, 7, 6, 8, 16] | 1=普通僵尸（精确）、12=WoodZombies3→2=路障僵尸、23=BucketZombies3→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸、6=ConeZombies3→2=路障僵尸 | AtLeastSunNumbers(1)；AtLeastSunNumbers=7500 | PASS |
| 18 | 10 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 8, 12] | 2=CommonFlagZombies→8=普通旗帜僵尸、6=ConeZombies3→2=路障僵尸、10=ConeZombies4→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、27=DoorZombies4→4=铁栅门僵尸 | UserPlantsNumbers(4)、BigZombies(7)；UserPlantsNumbers=25 | PASS |
| 19 | 10 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、23=BucketZombies3→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸 | CreateWall(0)、CarNumbers(3)、ZombiesInvisible(5)；CarNumbers=5 | PASS |
| 20 | 10 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 8, 15] | 1=普通僵尸（精确）、6=ConeZombies3→2=路障僵尸、12=WoodZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、33=DoorZombies5→4=铁栅门僵尸 | AtLeastSunNumbers(1)、NoPlants(8)；AtLeastSunNumbers=3400，NoPlants=[[4, 0], [4, 1], [4, 2], [4, 3], [4, 4], [0, 0], [0, 1], [0, 2], [0, 3], [0, 4]] | PASS |
| 21 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、12=WoodZombies3→2=路障僵尸、22=BucketZombies2→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸 | FlowerPosition(2)、SmallZombies(6)；FlowerPosition=3 | PASS |
| 22 | 10 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、27=DoorZombies4→4=铁栅门僵尸、22=BucketZombies2→3=铁桶僵尸 | CarNumbers(3)；CarNumbers=5 | PASS |
| 23 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 13, 7, 6, 7, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、10=ConeZombies4→2=路障僵尸、12=WoodZombies3→2=路障僵尸、33=DoorZombies5→4=铁栅门僵尸 | CreateWall(0)、UserPlantsNumbers(4)；UserPlantsNumbers=30 | PASS |
| 24 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 13, 7, 6, 7, 8, 15] | 1=普通僵尸（精确）、6=ConeZombies3→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、28=BucketZombies6→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸 | ZombiesInvisible(5)、NoPlants(8)；NoPlants=[[5, 0], [5, 1], [5, 2], [5, 3], [5, 4], [0, 0], [0, 1], [0, 2], [0, 3], [0, 4]] | PASS |
| 25 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、27=DoorZombies4→4=铁栅门僵尸、33=DoorZombies5→4=铁栅门僵尸 | AtLeastSunNumbers(1)；AtLeastSunNumbers=4900 | PASS |
| 26 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、10=ConeZombies4→2=路障僵尸、23=BucketZombies3→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸 | ZombiesInvisible(5)、SmallZombies(6) | PASS |
| 27 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 7, 8, 13, 7, 7, 6, 8, 14] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、22=BucketZombies2→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸 | AtLeastSunNumbers(1)、CarNumbers(3)、BigZombies(7)；AtLeastSunNumbers=5600，CarNumbers=5 | PASS |
| 28 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 6, 8, 13, 7, 7, 8, 7, 14, 7, 8, 6, 9, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、10=ConeZombies4→2=路障僵尸、16=WoodZombies→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸 | CreateWall(0) | PASS |
| 29 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 7, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸、12=WoodZombies3→2=路障僵尸、23=BucketZombies3→3=铁桶僵尸、27=DoorZombies4→4=铁栅门僵尸 | UserPlantsNumbers(4)；UserPlantsNumbers=25 | PASS |
| 30 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 5, 6, 5, 7, 12, 5, 6, 7, 8, 14, 8, 7, 6, 9, 18] | 1=普通僵尸（精确）、6=ConeZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、27=DoorZombies4→4=铁栅门僵尸、33=DoorZombies5→4=铁栅门僵尸 | FlowerPosition(2)、CarNumbers(3)、ZombiesInvisible(5)；FlowerPosition=2，CarNumbers=4 | PASS |
| 31 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 7, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、10=ConeZombies4→2=路障僵尸、23=BucketZombies3→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸 | CreateWall(0)、CarNumbers(3)；CarNumbers=5 | PASS |
| 32 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 7, 8, 13] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、22=BucketZombies2→3=铁桶僵尸、27=DoorZombies4→4=铁栅门僵尸、33=DoorZombies5→4=铁栅门僵尸 | NoPlants(8)；NoPlants=[[4, 2], [4, 3], [2, 4], [0, 2], [0, 3], [1, 1], [2, 0], [3, 1]] | PASS |
| 33 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 7, 8, 13, 7, 6, 7, 8, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、6=ConeZombies3→2=路障僵尸、12=WoodZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、35=BrickZombies2→3=铁桶僵尸 | CreateWall(0)、AtLeastSunNumbers(1)；AtLeastSunNumbers=5600 | PASS |
| 34 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 5, 6, 8, 13, 7, 6, 7, 8, 15] | 1=普通僵尸（精确）、10=ConeZombies4→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、27=DoorZombies4→4=铁栅门僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、4=BalloonZombies→1=普通僵尸 | SmallZombies(6) | PASS（告警: wave 18 有效概率和=105（非 100，引擎按有效概率质量归一化选择）） |
| 35 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 7, 7, 12, 6, 7, 7, 7, 14, 8, 7, 6, 9, 18] | 1=普通僵尸（精确）、6=ConeZombies3→2=路障僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、32=SnowZombies→14=雪人僵尸 | AtLeastSunNumbers(1)；AtLeastSunNumbers=6000 | PASS |
| 36 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 5, 6, 5, 6, 12, 5, 7, 6, 8, 14, 8, 7, 6, 9, 18] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、17=DoorZombies3→4=铁栅门僵尸、28=BucketZombies6→3=铁桶僵尸、32=SnowZombies→14=雪人僵尸 | CarNumbers(3)、UserPlantsNumbers(4)；CarNumbers=5，UserPlantsNumbers=35 | PASS |
| 37 | 30 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 5, 6, 5, 7, 12, 5, 7, 6, 8, 13, 6, 7, 6, 8, 14, 6, 8, 7, 9, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、6=ConeZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | CreateWall(0)、ZombiesInvisible(5) | PASS |
| 38 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 6, 5, 6, 8, 13, 5, 6, 7, 9, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、27=DoorZombies4→4=铁栅门僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | FlowerPosition(2)、CarNumbers(3)、BigZombies(7)；FlowerPosition=5，CarNumbers=5 | PASS |
| 39 | 20 | 18 | [1, 2, 2, 3, 5, 4, 5, 5, 7, 12, 7, 5, 6, 8, 13, 7, 8, 7, 9, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、12=WoodZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、28=BucketZombies6→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸 | CreateWall(0)、NoPlants(8)；NoPlants=[[0, 0], [1, 1], [2, 2], [1, 3], [0, 4], [3, 2], [4, 1], [4, 3], [5, 0], [5, 4]] | PASS |
| 40 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 5, 7, 6, 7, 8, 13, 7, 6, 7, 9, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸、10=ConeZombies4→2=路障僵尸、23=BucketZombies3→3=铁桶僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | AtLeastSunNumbers(1)、CarNumbers(3)；AtLeastSunNumbers=5200，CarNumbers=5 | PASS |
| 41 | 20 | 18 | [1, 2, 2, 3, 4, 5, 11, 5, 4, 5, 7, 8, 13, 7, 7, 6, 8, 7, 9, 15] | 1=普通僵尸（精确）、6=ConeZombies3→2=路障僵尸、10=ConeZombies4→2=路障僵尸、23=BucketZombies3→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | SmallZombies(6) | PASS |
| 42 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 13] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、22=BucketZombies2→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | ZombiesInvisible(5) | PASS |
| 43 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、23=BucketZombies3→3=铁桶僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | CreateWall(0)、UserPlantsNumbers(4)；UserPlantsNumbers=25 | PASS |
| 44 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 7, 8, 13, 7, 7, 6, 8, 15] | 3=LmpZombies→7=小鬼僵尸、6=ConeZombies3→2=路障僵尸、10=ConeZombies4→2=路障僵尸、22=BucketZombies2→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | AtLeastSunNumbers(1)、CarNumbers(3)；AtLeastSunNumbers=5660，CarNumbers=5 | PASS |
| 45 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 7, 8, 13, 7, 7, 6, 8, 14, 7, 8, 6, 9, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、27=DoorZombies4→4=铁栅门僵尸、33=DoorZombies5→4=铁栅门僵尸、35=BrickZombies2→3=铁桶僵尸 | CarNumbers(3)、SmallZombies(6)；CarNumbers=5 | PASS |
| 46 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 13] | 1=普通僵尸（精确）、5=ConeZombies→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、33=DoorZombies5→4=铁栅门僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | FlowerPosition(2)；FlowerPosition=3 | PASS |
| 47 | 15 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 7, 5, 6, 8, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | CreateWall(0)、AtLeastSunNumbers(1)、SmallZombies(6)；AtLeastSunNumbers=4500 | PASS |
| 48 | 20 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 5, 6, 8, 13, 7, 7, 8, 7, 15] | 1=普通僵尸（精确）、2=CommonFlagZombies→8=普通旗帜僵尸、10=ConeZombies4→2=路障僵尸、22=BucketZombies2→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | ZombiesInvisible(5)、NoPlants(8)；NoPlants=[[0, 0], [1, 1], [2, 2], [6, 2], [7, 3], [8, 4], [4, 1], [4, 3]] | PASS |
| 49 | 25 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 12, 5, 6, 5, 6, 12, 5, 7, 6, 7, 14, 6, 7, 6, 8, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、3=LmpZombies→7=小鬼僵尸、12=WoodZombies3→2=路障僵尸、33=DoorZombies5→4=铁栅门僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | CreateWall(0)、UserPlantsNumbers(4)、ZombiesInvisible(5)；UserPlantsNumbers=35 | PASS |
| 50 | 40 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 5, 5, 6, 7, 12, 5, 6, 7, 6, 13, 6, 6, 6, 6, 13, 6, 7, 7, 8, 13, 6, 7, 8, 7, 14, 7, 8, 8, 9, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、35=BrickZombies2→3=铁桶僵尸、43=GargantuarZombies→14=雪人僵尸 | AtLeastSunNumbers(1)、FlowerPosition(2)、CarNumbers(3)；AtLeastSunNumbers=20000，FlowerPosition=2，CarNumbers=5 | PASS |
| 51 | 45 | 18 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 5, 5, 5, 6, 12, 5, 6, 5, 6, 12, 6, 6, 6, 6, 13, 6, 7, 7, 6, 13, 6, 7, 7, 7, 14, 6, 7, 8, 7, 15, 7, 7, 6, 8, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、12=WoodZombies3→2=路障僵尸、23=BucketZombies3→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | CreateWall(0)、ZombiesInvisible(5) | PASS |
| 52 | 50 | 25 | [1, 2, 2, 3, 9, 5, 4, 5, 4, 11, 5, 5, 6, 5, 12, 6, 6, 7, 5, 12, 6, 6, 6, 6, 13, 6, 7, 7, 6, 13, 6, 7, 7, 7, 14, 6, 7, 8, 7, 14, 7, 6, 7, 8, 14, 7, 8, 7, 9, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸、10=ConeZombies4→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、17=DoorZombies3→4=铁栅门僵尸、23=BucketZombies3→3=铁桶僵尸、22=BucketZombies2→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | FlowerPosition(2)、UserPlantsNumbers(4)；FlowerPosition=2，UserPlantsNumbers=50 | PASS |

### 5.3 大地图世界 · 常规（52 关）

| 关卡 | 总波数 Frequency | 首波延迟 FirstFrequencyTime | 每波基础僵尸数 ZombiesNumbers | 出现的僵尸种类（原始编号 → 引擎近似类） | 特殊规则 GameType | 数据校验 |
|---:|---:|---:|---|---|---|---|
| 1 | 5 | 18 | [1, 2, 6, 8, 10] | 1=普通僵尸（精确） | 无 | PASS |
| 2 | 10 | 18 | [1, 3, 6, 6, 15, 8, 8, 8, 8, 20] | 1=普通僵尸（精确） | 无 | PASS |
| 3 | 10 | 18 | [1, 3, 6, 6, 15, 8, 8, 8, 8, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸 | 无 | PASS |
| 4 | 10 | 18 | [1, 3, 6, 6, 15, 8, 6, 6, 8, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、11=ConeZombies2→2=路障僵尸 | 无 | PASS |
| 5 | 10 | 18 | [1, 3, 6, 6, 15, 2, 8, 8, 8, 20] | 1=普通僵尸（精确）、9=NewspaperZombies→4=铁栅门僵尸 | 无 | PASS |
| 6 | 15 | 16 | [1, 2, 6, 6, 17, 8, 10, 8, 10, 20, 8, 8, 6, 8, 22] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、13=DoorZombies2→4=铁栅门僵尸 | 无 | PASS |
| 7 | 10 | 18 | [1, 2, 6, 6, 15, 8, 8, 8, 8, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、14=WoodZombies2→3=铁桶僵尸 | 无 | PASS |
| 8 | 15 | 16 | [1, 2, 6, 8, 17, 8, 10, 8, 10, 20, 8, 8, 6, 8, 22] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、13=DoorZombies2→4=铁栅门僵尸 | 无 | PASS |
| 9 | 20 | 18 | [1, 2, 4, 8, 10, 10, 12, 10, 12, 18, 10, 8, 10, 8, 16, 8, 8, 10, 10, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、11=ConeZombies2→2=路障僵尸、14=WoodZombies2→3=铁桶僵尸 | 无 | PASS |
| 10 | 20 | 18 | [1, 2, 4, 4, 10, 10, 12, 10, 12, 16, 10, 8, 10, 8, 16, 8, 12, 10, 10, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、13=DoorZombies2→4=铁栅门僵尸 | 无 | PASS |
| 11 | 15 | 18 | [1, 2, 3, 4, 10, 5, 12, 10, 12, 16, 10, 8, 10, 8, 20] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、11=ConeZombies2→2=路障僵尸、14=WoodZombies2→3=铁桶僵尸 | 无 | PASS |
| 12 | 20 | 18 | [1, 2, 3, 4, 10, 10, 12, 10, 12, 15, 10, 8, 10, 8, 17, 8, 12, 10, 10, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、14=WoodZombies2→3=铁桶僵尸、24=BucketZombies4→3=铁桶僵尸 | 无 | PASS |
| 13 | 20 | 18 | [1, 2, 3, 4, 10, 5, 12, 10, 12, 16, 10, 8, 10, 8, 17, 8, 12, 10, 10, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、24=BucketZombies4→3=铁桶僵尸 | 无 | PASS |
| 14 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 15, 10, 8, 10, 8, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、14=WoodZombies2→3=铁桶僵尸、24=BucketZombies4→3=铁桶僵尸 | 无 | PASS |
| 15 | 15 | 18 | [1, 2, 3, 3, 11, 4, 10, 8, 10, 16, 8, 8, 6, 8, 17] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、11=ConeZombies2→2=路障僵尸、17=DoorZombies3→4=铁栅门僵尸 | 无 | PASS |
| 16 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 15, 10, 8, 10, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、13=DoorZombies2→4=铁栅门僵尸、23=BucketZombies3→3=铁桶僵尸 | 无 | PASS |
| 17 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 18, 10, 8, 10, 8, 19] | 1=普通僵尸（精确）、5=ConeZombies→2=路障僵尸、14=WoodZombies2→3=铁桶僵尸、24=BucketZombies4→3=铁桶僵尸 | 无 | PASS |
| 18 | 10 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 17] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、24=BucketZombies4→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸 | 无 | PASS |
| 19 | 10 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 17] | 2=CommonFlagZombies→8=普通旗帜僵尸、11=ConeZombies2→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、24=BucketZombies4→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸 | 无 | PASS |
| 20 | 10 | 18 | [1, 2, 3, 4, 11, 10, 12, 10, 12, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、13=DoorZombies2→4=铁栅门僵尸、14=WoodZombies2→3=铁桶僵尸、24=BucketZombies4→3=铁桶僵尸 | 无 | PASS |
| 21 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 15, 14, 10, 12, 16, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸 | 无 | PASS |
| 22 | 10 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、11=ConeZombies2→2=路障僵尸、14=WoodZombies2→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸 | 无 | PASS |
| 23 | 10 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 15] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、11=ConeZombies2→2=路障僵尸、14=WoodZombies2→3=铁桶僵尸、24=BucketZombies4→3=铁桶僵尸 | 无 | PASS |
| 24 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 15, 14, 10, 12, 15, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、13=DoorZombies2→4=铁栅门僵尸、24=BucketZombies4→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸 | 无 | PASS |
| 25 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 17, 10, 5, 12, 16, 19] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、25=BucketZombies5→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸 | 无 | PASS |
| 26 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、25=BucketZombies5→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸 | 无 | PASS |
| 27 | 15 | 18 | [1, 2, 3, 4, 10, 5, 12, 8, 12, 15, 14, 10, 12, 16, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、10=ConeZombies4→2=路障僵尸、22=BucketZombies2→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸 | 无 | PASS |
| 28 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 8, 12, 15, 14, 10, 12, 16, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、11=ConeZombies2→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、31=BonesZombies→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸 | 无 | PASS |
| 29 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、13=DoorZombies2→4=铁栅门僵尸、28=BucketZombies6→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸 | 无 | PASS |
| 30 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 12, 10, 12, 14, 16, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、14=WoodZombies2→3=铁桶僵尸、24=BucketZombies4→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸 | 无 | PASS |
| 31 | 15 | 18 | [1, 2, 3, 4, 11, 10, 6, 10, 6, 15, 14, 10, 12, 16, 20] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、11=ConeZombies2→2=路障僵尸、25=BucketZombies5→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸 | 无 | PASS |
| 32 | 10 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 15] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、27=DoorZombies4→4=铁栅门僵尸、35=BrickZombies2→3=铁桶僵尸 | 无 | PASS |
| 33 | 15 | 18 | [1, 2, 4, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、6=ConeZombies3→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、25=BucketZombies5→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸 | 无 | PASS |
| 34 | 15 | 18 | [1, 2, 3, 4, 10, 5, 12, 5, 12, 15, 14, 10, 12, 16, 17] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、3=LmpZombies→7=小鬼僵尸、11=ConeZombies2→2=路障僵尸、33=DoorZombies5→4=铁栅门僵尸、34=BrickZombies→3=铁桶僵尸 | 无 | PASS |
| 35 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 12, 10, 8, 10, 8, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、34=BrickZombies→3=铁桶僵尸、32=SnowZombies→14=雪人僵尸 | 无 | PASS |
| 36 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 12, 10, 8, 10, 8, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸、32=SnowZombies→14=雪人僵尸 | 无 | PASS |
| 37 | 20 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 12, 10, 8, 10, 8, 12, 8, 12, 10, 10, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、24=BucketZombies4→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸 | 无 | PASS |
| 38 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、25=BucketZombies5→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 39 | 15 | 18 | [1, 2, 3, 4, 5, 10, 6, 10, 12, 15, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、11=ConeZombies2→2=路障僵尸、31=BonesZombies→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸 | 无 | PASS |
| 40 | 15 | 18 | [1, 2, 3, 4, 15, 5, 12, 5, 12, 10, 14, 10, 12, 16, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、13=DoorZombies2→4=铁栅门僵尸、31=BonesZombies→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 41 | 10 | 18 | [1, 2, 3, 4, 5, 10, 16, 10, 12, 20] | 4=BalloonZombies→1=普通僵尸、11=ConeZombies2→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、25=BucketZombies5→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 42 | 15 | 18 | [1, 2, 4, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 20] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 43 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 44 | 15 | 18 | [1, 2, 4, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、28=BucketZombies6→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 45 | 15 | 18 | [1, 2, 4, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、14=WoodZombies2→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 46 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、34=BrickZombies→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 47 | 15 | 18 | [1, 2, 4, 4, 11, 5, 12, 5, 12, 15, 14, 10, 12, 16, 20] | 4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸、25=BucketZombies5→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸、34=BrickZombies→3=铁桶僵尸 | 无 | PASS |
| 48 | 15 | 18 | [1, 2, 2, 4, 11, 10, 6, 10, 12, 15, 14, 10, 12, 16, 18] | 2=CommonFlagZombies→8=普通旗帜僵尸、3=LmpZombies→7=小鬼僵尸、14=WoodZombies2→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸、34=BrickZombies→3=铁桶僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 49 | 15 | 18 | [1, 2, 3, 4, 11, 5, 12, 10, 12, 12, 10, 8, 10, 10, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、33=DoorZombies5→4=铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 50 | 20 | 18 | [1, 2, 2, 4, 5, 10, 12, 10, 12, 15, 14, 10, 8, 8, 17, 10, 12, 14, 10, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |
| 51 | 25 | 18 | [1, 2, 3, 4, 11, 5, 12, 5, 12, 15, 11, 10, 12, 8, 13, 10, 12, 14, 10, 17, 12, 12, 6, 10, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、24=BucketZombies4→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |
| 52 | 20 | 18 | [1, 2, 4, 4, 11, 10, 6, 10, 6, 15, 14, 10, 12, 16, 18, 10, 12, 14, 10, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、23=BucketZombies3→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |

### 5.4 大地图世界 · 困难（52 关）

| 关卡 | 总波数 Frequency | 首波延迟 FirstFrequencyTime | 每波基础僵尸数 ZombiesNumbers | 出现的僵尸种类（原始编号 → 引擎近似类） | 特殊规则 GameType | 数据校验 |
|---:|---:|---:|---|---|---|---|
| 1 | 5 | 18 | [1, 3, 6, 10, 15] | 3=LmpZombies→7=小鬼僵尸 | 无 | PASS |
| 2 | 10 | 18 | [1, 2, 3, 8, 15, 8, 8, 8, 8, 15] | 4=BalloonZombies→1=普通僵尸 | 无 | PASS |
| 3 | 10 | 18 | [1, 2, 3, 6, 12, 8, 8, 8, 8, 15] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸 | 无 | PASS |
| 4 | 10 | 18 | [1, 3, 4, 6, 15, 8, 6, 6, 10, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、12=WoodZombies3→2=路障僵尸 | 无 | PASS |
| 5 | 10 | 18 | [1, 2, 3, 7, 10, 8, 8, 10, 8, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸 | 无 | PASS |
| 6 | 15 | 16 | [1, 2, 4, 6, 11, 8, 10, 8, 10, 15, 8, 12, 10, 14, 22] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸 | 无 | PASS |
| 7 | 10 | 18 | [1, 2, 3, 6, 15, 8, 10, 8, 12, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、17=DoorZombies3→4=铁栅门僵尸 | 无 | PASS |
| 8 | 15 | 16 | [1, 2, 4, 6, 12, 8, 10, 8, 10, 17, 12, 10, 10, 14, 22] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、6=ConeZombies3→2=路障僵尸 | 无 | PASS |
| 9 | 20 | 18 | [1, 2, 4, 6, 13, 10, 8, 10, 8, 17, 10, 12, 10, 12, 17, 10, 12, 10, 14, 22] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、10=ConeZombies4→2=路障僵尸、13=DoorZombies2→4=铁栅门僵尸 | 无 | PASS |
| 10 | 20 | 18 | [1, 2, 4, 6, 15, 10, 8, 10, 8, 17, 10, 12, 10, 12, 17, 8, 12, 10, 10, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、22=BucketZombies2→3=铁桶僵尸 | 无 | PASS |
| 11 | 20 | 18 | [1, 2, 4, 6, 15, 10, 8, 10, 8, 17, 10, 12, 10, 12, 17, 8, 12, 10, 12, 20] | 2=CommonFlagZombies→8=普通旗帜僵尸、11=ConeZombies2→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、17=DoorZombies3→4=铁栅门僵尸 | 无 | PASS |
| 12 | 20 | 18 | [1, 2, 3, 6, 15, 10, 8, 10, 8, 17, 10, 8, 10, 10, 18, 10, 12, 10, 10, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、12=WoodZombies3→2=路障僵尸、24=BucketZombies4→3=铁桶僵尸 | 无 | PASS |
| 13 | 20 | 18 | [1, 2, 3, 6, 13, 8, 10, 8, 12, 16, 10, 12, 10, 12, 18, 8, 12, 10, 10, 20] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸 | 无 | PASS |
| 14 | 20 | 18 | [1, 2, 4, 6, 11, 8, 10, 8, 10, 15, 10, 12, 10, 12, 15, 10, 12, 11, 13, 17] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、25=BucketZombies5→3=铁桶僵尸、26=BonesZombies2→3=铁桶僵尸 | 无 | PASS |
| 15 | 20 | 18 | [1, 2, 3, 4, 11, 8, 10, 8, 10, 15, 12, 10, 10, 12, 15, 8, 12, 10, 13, 18] | 3=LmpZombies→7=小鬼僵尸、26=BonesZombies2→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸 | 无 | PASS |
| 16 | 25 | 18 | [1, 2, 3, 4, 11, 8, 10, 8, 10, 15, 10, 12, 10, 12, 16, 10, 12, 10, 17, 14, 12, 10, 12, 14, 17] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸 | 无 | PASS |
| 17 | 25 | 18 | [1, 2, 4, 4, 11, 8, 10, 8, 10, 15, 10, 12, 10, 12, 16, 12, 10, 10, 12, 17, 12, 10, 12, 14, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、17=DoorZombies3→4=铁栅门僵尸、34=BrickZombies→3=铁桶僵尸 | 无 | PASS |
| 18 | 10 | 18 | [1, 2, 3, 4, 11, 8, 10, 12, 14, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、35=BrickZombies2→3=铁桶僵尸 | 无 | PASS |
| 19 | 10 | 18 | [1, 2, 3, 4, 11, 8, 10, 12, 14, 20] | 1=普通僵尸（精确）、12=WoodZombies3→2=路障僵尸、24=BucketZombies4→3=铁桶僵尸、26=BonesZombies2→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸 | 无 | PASS |
| 20 | 10 | 18 | [1, 2, 3, 6, 13, 8, 12, 10, 12, 17] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、28=BucketZombies6→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 21 | 15 | 18 | [1, 2, 3, 6, 13, 8, 12, 10, 12, 17, 14, 10, 12, 14, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、26=BonesZombies2→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 22 | 10 | 18 | [1, 2, 3, 6, 12, 10, 12, 10, 12, 17] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、10=ConeZombies4→2=路障僵尸、35=BrickZombies2→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 23 | 20 | 18 | [1, 2, 3, 7, 15, 8, 10, 8, 10, 17, 14, 12, 12, 14, 17, 10, 12, 14, 16, 18] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、14=WoodZombies2→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 24 | 20 | 18 | [1, 2, 3, 6, 15, 8, 10, 8, 10, 16, 14, 10, 12, 15, 17, 10, 12, 14, 16, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、24=BucketZombies4→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 25 | 15 | 18 | [1, 2, 3, 6, 14, 8, 10, 8, 10, 16, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、22=BucketZombies2→3=铁桶僵尸、26=BonesZombies2→3=铁桶僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 26 | 15 | 18 | [1, 2, 3, 7, 15, 10, 8, 10, 8, 17, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、3=LmpZombies→7=小鬼僵尸、26=BonesZombies2→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 27 | 20 | 18 | [1, 2, 3, 7, 14, 8, 10, 8, 10, 16, 14, 10, 12, 16, 17, 14, 14, 12, 14, 17] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、26=BonesZombies2→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 28 | 25 | 18 | [1, 2, 3, 7, 14, 8, 10, 8, 10, 16, 13, 10, 12, 14, 18, 14, 14, 12, 14, 18, 10, 12, 12, 14, 16] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、10=ConeZombies4→2=路障僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、35=BrickZombies2→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 29 | 15 | 18 | [1, 2, 4, 6, 14, 8, 10, 8, 10, 16, 14, 10, 12, 16, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、26=BonesZombies2→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 30 | 25 | 18 | [1, 2, 3, 6, 13, 8, 10, 8, 10, 15, 10, 12, 10, 12, 16, 10, 12, 11, 13, 17, 16, 14, 12, 14, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、25=BucketZombies5→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 31 | 15 | 18 | [1, 2, 4, 7, 13, 8, 10, 8, 10, 16, 14, 10, 12, 16, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、24=BucketZombies4→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 32 | 15 | 18 | [1, 2, 4, 7, 14, 8, 10, 8, 10, 17, 14, 10, 12, 16, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、11=ConeZombies2→2=路障僵尸、34=BrickZombies→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 33 | 20 | 18 | [1, 2, 4, 6, 14, 8, 10, 8, 10, 16, 15, 10, 12, 15, 17, 10, 12, 14, 12, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、26=BonesZombies2→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 34 | 20 | 18 | [1, 2, 4, 7, 13, 8, 10, 8, 10, 17, 12, 11, 12, 14, 17, 10, 12, 14, 11, 18] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、22=BucketZombies2→3=铁桶僵尸、25=BucketZombies5→3=铁桶僵尸、33=DoorZombies5→4=铁栅门僵尸、35=BrickZombies2→3=铁桶僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS（告警: wave 4 有效概率和=90（非 100，引擎按有效概率质量归一化选择）; wave 18 有效概率和=105（非 100，引擎按有效概率质量归一化选择）） |
| 35 | 25 | 18 | [1, 2, 4, 6, 13, 8, 10, 8, 10, 15, 10, 11, 10, 12, 17, 10, 12, 10, 11, 18, 16, 14, 12, 14, 19] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |
| 36 | 25 | 18 | [1, 2, 4, 7, 15, 8, 10, 8, 10, 15, 10, 12, 11, 10, 16, 10, 12, 10, 11, 17, 16, 14, 12, 14, 18] | 4=BalloonZombies→1=普通僵尸、13=DoorZombies2→4=铁栅门僵尸、33=DoorZombies5→4=铁栅门僵尸、35=BrickZombies2→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 37 | 30 | 18 | [1, 2, 3, 7, 13, 8, 10, 8, 10, 15, 10, 12, 10, 12, 17, 10, 12, 10, 11, 17, 16, 14, 12, 14, 18, 12, 15, 14, 16, 20] | 3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、23=BucketZombies3→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 38 | 20 | 18 | [1, 2, 4, 8, 13, 8, 10, 8, 10, 16, 12, 10, 12, 14, 17, 10, 12, 14, 11, 16] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、35=BrickZombies2→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 39 | 20 | 18 | [1, 3, 4, 6, 10, 8, 10, 8, 10, 15, 12, 10, 12, 16, 18, 10, 12, 14, 11, 17] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 40 | 20 | 18 | [1, 2, 4, 8, 15, 10, 8, 10, 8, 10, 14, 10, 12, 16, 13, 15, 12, 14, 11, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、31=BonesZombies→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、37=BucketDoorFlagZombies→13=铁桶铁栅门旗帜僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 41 | 20 | 18 | [1, 3, 4, 8, 10, 8, 16, 10, 12, 10, 14, 10, 16, 14, 10, 10, 12, 14, 11, 16] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 42 | 15 | 18 | [1, 2, 4, 7, 13, 8, 10, 8, 10, 16, 15, 10, 12, 16, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、34=BrickZombies→3=铁桶僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 43 | 15 | 18 | [1, 2, 4, 4, 11, 8, 10, 8, 10, 15, 11, 10, 12, 16, 18] | 4=BalloonZombies→1=普通僵尸、26=BonesZombies2→3=铁桶僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 44 | 20 | 18 | [1, 2, 4, 6, 12, 8, 10, 8, 10, 17, 12, 10, 12, 14, 17, 14, 13, 12, 14, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、33=DoorZombies5→4=铁栅门僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 45 | 25 | 18 | [1, 2, 4, 6, 12, 8, 10, 8, 10, 15, 12, 10, 11, 12, 17, 14, 13, 12, 14, 18, 10, 12, 12, 14, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、22=BucketZombies2→3=铁桶僵尸、28=BucketZombies6→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 46 | 15 | 18 | [1, 2, 4, 6, 13, 8, 10, 8, 10, 15, 12, 10, 12, 14, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、34=BrickZombies→3=铁桶僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 47 | 15 | 18 | [1, 2, 4, 6, 12, 8, 10, 8, 10, 15, 12, 10, 12, 16, 18] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、33=DoorZombies5→4=铁栅门僵尸、36=BucketDoorZombies→6=铁桶铁栅门僵尸、39=NewspaperBrickZombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 48 | 20 | 18 | [1, 2, 4, 6, 13, 8, 10, 8, 10, 15, 12, 10, 12, 16, 18, 14, 13, 14, 14, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、24=BucketZombies4→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 49 | 25 | 18 | [1, 2, 4, 6, 12, 8, 10, 8, 10, 15, 10, 12, 10, 12, 16, 10, 12, 11, 10, 17, 16, 14, 12, 13, 18] | 2=CommonFlagZombies→8=普通旗帜僵尸、4=BalloonZombies→1=普通僵尸、17=DoorZombies3→4=铁栅门僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸 | 无 | PASS |
| 50 | 40 | 18 | [1, 2, 4, 6, 12, 8, 10, 8, 10, 15, 12, 10, 12, 13, 17, 10, 12, 14, 10, 18, 12, 12, 11, 12, 16, 10, 14, 13, 12, 15, 12, 13, 10, 14, 17, 10, 12, 16, 14, 18] | 1=普通僵尸（精确）、4=BalloonZombies→1=普通僵尸、26=BonesZombies2→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、40=Brick2Door3Zombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |
| 51 | 45 | 18 | [1, 2, 3, 6, 13, 8, 10, 8, 10, 15, 13, 10, 12, 14, 17, 10, 12, 14, 10, 16, 12, 11, 10, 12, 15, 10, 14, 13, 12, 15, 12, 11, 10, 14, 17, 10, 12, 16, 14, 18, 12, 12, 13, 14, 20] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、9=NewspaperZombies→4=铁栅门僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |
| 52 | 50 | 25 | [1, 2, 4, 6, 12, 8, 10, 8, 10, 15, 12, 10, 12, 14, 17, 10, 12, 14, 10, 18, 12, 11, 12, 10, 16, 10, 14, 14, 12, 17, 12, 14, 11, 14, 18, 11, 12, 16, 14, 18, 10, 11, 12, 13, 17, 12, 14, 16, 14, 23] | 1=普通僵尸（精确）、3=LmpZombies→7=小鬼僵尸、4=BalloonZombies→1=普通僵尸、9=NewspaperZombies→4=铁栅门僵尸、15=StrongNewspaperZombies→4=铁栅门僵尸、17=DoorZombies3→4=铁栅门僵尸、25=BucketZombies5→3=铁桶僵尸、31=BonesZombies→3=铁桶僵尸、34=BrickZombies→3=铁桶僵尸、35=BrickZombies2→3=铁桶僵尸、38=Bucket4Door4Zombies→6=铁桶铁栅门僵尸、41=BonesDoor5Zombies→6=铁桶铁栅门僵尸、42=BrickDoor5Zombies→6=铁桶铁栅门僵尸、43=GargantuarZombies→14=雪人僵尸 | 无 | PASS |

## 6. 实机运行证据

测试机 macOS，窗口 1920×1200。通过 CUA 系统输入真实操作菜单、选卡、种植和开工，不用脚本改存档或内存。日志来自最终构建标准输出；`killTotal` 是跨局累计统计，不是单局击杀数。

### 6.1 最终构建（含结算日志）实机记录

最终构建启动 `run24`（进程 86172），通过菜单真实进入现代世界第一关。选卡界面曾由通关要求提示层先行拦截，点“确定”后选 5 张卡并点“开始战斗吧！”。只种了一株豌豆射手（cost 100，初始阳光全部用掉），未额外收集阳光或补种。这是刻意的低防守实测：既要证明能出怪、能造成伤害，也要证明不再把必然失败判成胜利。

数据修复（与 `run24/run.log` 第 141–156 行一致）：

```text
[LevelData] openLevelsData('resources/Text/GameDataModernWorld.reanim.compiled') rawBytes=49532
[LevelData] 'resources/Text/GameDataModernWorld.reanim.compiled' decrypted once: 49532 cipher bytes -> 24766 plain bytes, firstChar='{'
[LevelData][COMPAT] 'resources/Text/GameDataModernWorld.reanim.compiled' Level_1 is the shipped degenerate placeholder (Frequency=1, FirstFrequencyTime=1, ZombiesType=[43], ZombiesNumbers=[1]); trying complete companion 'resources/Text/GameDataModernWorld2.reanim.compiled'
[LevelData][COMPAT] repaired: effectiveFile='resources/Text/GameDataModernWorld2.reanim.compiled' ...; Level_1 placeholder ... replaced by complete companion dataset ...
[LevelData] 'resources/Text/GameDataModernWorld2.reanim.compiled' parsed OK: levels=52 schema=Extended43(new 1..43) distinctRawTypes=19 maxRawType=43
[LevelData] Level_1 ZombiesType(raw->engine)=[1:CommonZombies->CommonZombies(普通僵尸)]
[LevelData] enter level 1 'Level_1' from 'resources/Text/GameDataModernWorld2.reanim.compiled': parsed=1 playable=1 Frequency=5 FirstFrequencyTime=18 ZombiesNumbers(size=5) ZombiesType=[1:CommonZombies->CommonZombies(普通僵尸)]
```

真实种植、成波出现与数量核对（CUA 点击卡槽与草坪，非内存写入）：

```text
[Battle] mouseDown button=0 cur=(874,326) cell=(2,1) selectingPlant=1 plantId=1 inMap=1 canPlant=1
[Battle] plant planted: type=1 col=2 row=1 sunLeft=0 PlantsGroup.size=1
[Battle] spawn wave=1 zombieType=1(CommonZombies/普通僵尸) row=130 x=2130 ZombiesGroup.size=1 alive=1
[Battle] wave 1/5 of Level_1 requested=1 spawned=1 totalSpawned=1 ZombiesGroup.size=1 alive=1 time=0.0
[Battle] spawn wave=2 zombieType=1(CommonZombies/普通僵尸) row=544 x=2036 ZombiesGroup.size=2 alive=2
[Battle] spawn wave=2 zombieType=1(CommonZombies/普通僵尸) row=682 x=1894 ZombiesGroup.size=3 alive=3
[Battle] spawn wave=2 zombieType=1(CommonZombies/普通僵尸) row=406 x=2137 ZombiesGroup.size=4 alive=4
[Battle] wave 2/5 of Level_1 requested=3 spawned=3 totalSpawned=4 ZombiesGroup.size=4 alive=4 time=0.0
[Battle] wave 3/5 of Level_1 requested=5 spawned=5 totalSpawned=9 ZombiesGroup.size=8 alive=8 time=0.0
[Battle] wave 4/5 of Level_1 requested=4 spawned=4 totalSpawned=13 ZombiesGroup.size=5 alive=5 time=0.0
[Battle] result: defeat level=Level_1 reason=9 zombieType=1 x=429.7 alive=5
```

`run24` 这一局在首波起点之后由豌豆射手真实射击（每发 20，普通僵尸本体 200，10 发击杀）：

```text
[Battle] bullet hit: type=1 attack=20 zombieType=1 remainingBlood=180 headShield=0 bodyShield=0
[Battle] bullet hit: type=1 attack=20 zombieType=1 remainingBlood=160 headShield=0 bodyShield=0
...
[Battle] bullet hit: type=1 attack=20 zombieType=1 remainingBlood=20 headShield=0 bodyShield=0
[Battle] bullet hit: type=1 attack=20 zombieType=1 remainingBlood=0 headShield=0 bodyShield=0
[Battle] zombie killed: type=1 x=1664.1 killTotal=13 alive=5 ZombiesGroup.size=7
[Battle] zombie killed: type=1 x=1331.6 killTotal=14 alive=4 ZombiesGroup.size=7
[Battle] zombie killed: type=1 x=1391.1 killTotal=16 alive=2 ZombiesGroup.size=7
[Battle] zombie killed: type=1 x=1163.0 killTotal=17 alive=1 ZombiesGroup.size=2
```

击杀归因：源码中只有 `Bullet::bulletAttackHurtZombies()` 与小推车 `Car::createCarListener()` 调用 `setZombieDeath(true)`；小推车只在其触发线立即清除并令动画不可见，对应日志中的 x≈534.3/534.5 条目。x=1664.1、1331.6、1391.1、1163.0 的击杀发生在草坪内部，伴随先前的 180→…→0 扣血，因此是真实子弹击杀，不是小推车或退出屏幕。`Explode4` 缺失只影响死亡动画特效，不阻止伤害、清理与结算。

`reason=9` 是 `GameTypes::UserLose`；`GSGameResultJudgement::judgeUserIsLose()` 在存活的普通僵尸进入房屋时返回它，`Zombies::judgeZombieWin()` 进入 `breakThrough` 并退出战斗音频线程。最终日志没有 `[LevelData][ERROR]`、`Assert failed` 或异常栈。该局只种一株且第五波尚未刷出即失守，所以最终构建没有“胜利”实机记录；它证明失败结算真实工作，且仅生成 13 只时不会触发假胜利。

### 6.2 完整五波推进的实机记录

`run23` 使用同一功能实现（最终清理前的诊断构建），同样真实选 5 卡、种一株豌豆射手；这一局存活更久，走完了全部 5 波。随机只数由引擎 `base + rand()%base` 决定，所以与 `run24` 的逐波只数不同但均在合法范围：

```text
[Battle] wave 1/5 of Level_1 requested=1 spawned=1 totalSpawned=1 ZombiesGroup.size=1 alive=1 time=0.0
[Battle] wave 2/5 of Level_1 requested=4 spawned=4 totalSpawned=5 ZombiesGroup.size=5 alive=5 time=0.0
[Battle] wave 3/5 of Level_1 requested=3 spawned=3 totalSpawned=8 ZombiesGroup.size=7 alive=7 time=0.0
[Battle] wave 4/5 of Level_1 requested=5 spawned=5 totalSpawned=13 ZombiesGroup.size=5 alive=5 time=0.0
[Battle] wave 5/5 of Level_1 requested=13 spawned=13 totalSpawned=26 ZombiesGroup.size=17 alive=17 time=0.0
```

`run23` 同样出现 `bullet hit` 扣血至 0 与远离小推车的 `zombie killed`。一株豌豆独木难支，随后正常失败回地图，没有进入胜利结算。两局相互补充：一局证明五波配置均可刷出；最终构建一局证明真实植物伤害、持续防守与显式失败结果。**未声称实机验证过胜利结算或高阶新版僵尸的原始行为。**

> 取证说明：`/tmp/pvz_run23/run.log`、`/tmp/pvz_run24/run.log` 是本机运行产物，不纳入版本库；上面保留原始诊断行。复现时构建产物位于 `PlantsVsZombies/build-mac/bin/Debug/PlantsVsZombies.app`，从 `open -n ... --stdout /tmp/pvz_run24/run.log` 的日志即可检索 `[LevelData][COMPAT]`、`[Battle] wave`、`[Battle] bullet hit`、`[Battle] result`。


## 7. 回归命令与剩余边界

```bash
cd PlantsVsZombies/build-mac && cmake --build . -j$(sysctl -n hw.ncpu)   # exit 0
python3 scripts/verify_level_data.py                                      # exit 0
clang++ -std=c++11 -I PlantsVsZombies/Classes -I PlantsVsZombies/cocos2d -I PlantsVsZombies/cocos2d/cocos -I PlantsVsZombies/cocos2d/cocos/platform -I PlantsVsZombies/cocos2d/cocos/editor-support -I PlantsVsZombies/cocos2d/extensions -I PlantsVsZombies/cocos2d/external -I PlantsVsZombies/cocos2d/external/json -I PlantsVsZombies/cocos2d/external/glfw3/include/mac tests/plant_registry_status_test.cpp -o /tmp/pr2_test/new_test && /tmp/pr2_test/new_test
```

- 现有离线 C++ 单测面向植物注册表/状态效果，不含 Cocos 运行时；本轮关卡兼容层主要由全量 Python 校验与真机日志覆盖。
- 剩余保真度限制：新版本高阶僵尸被近似成旧 14 类，不能宣称 43 种新版能力已还原；本次只验证现代世界普通第一关与全表结构/可实例化性。两局真机都因只种一株豌豆而耗尽防守失败，证明不会假胜利；胜利分支仅做“全部波已生成 + 清场 + 计数守卫”的代码审阅，本次未实机打出胜利结算。

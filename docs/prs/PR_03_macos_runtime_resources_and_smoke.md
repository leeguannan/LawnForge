# PR #3: macOS 运行时资源管线与冒烟通关修复

- **分支名**：`fix/macos-runtime-smoke`
- **基线分支**：PR #2 合并后的 `main`（28886b5）
- **目标**：让通过 PR #1 编译出来的 `.app` 能在 macOS 上跑通完整流程：加载界面 → 主菜单 → 选卡界面 → 第 1 关战场，修复由 Windows 专有资源格式（加密 CCZ、GBK 文本清单、.ogg/.lz 音频）导致的启动崩溃与贴图/动画缺失。
- **红线约束**：继续只做跨平台运行适配，不改玩法数值、不改 `cocos2d/` 整目录、平台 API 用 `#if CC_TARGET_PLATFORM` 隔离、文本保持无 BOM UTF-8 LF。

---

## 一、根因清单（来自本机运行与崩溃报告）

| # | 现象 | 根因 |
|---|------|------|
| 1 | `Assert failed: Cocos2D: CCZ file is encrypted but key part 0 is not set` | 资源目录里还有 7 个隐藏扩展名的 CCZp 文件（Images/System/*.png、Text/*.reanim.compiled 等）未解密 |
| 2 | `SpriteFrameCache: Frame 'cocos2dx_Logo.png' isn't found` | 代码里写的是 `cocos2dx_Logo.png`，plist 里的帧名是 `Cocos2dx_Logo.png`（大小写不一致） |
| 3 | 启动后 `std::bad_alloc`，栈在 `LoadingScene::update` 的 `Label::setString` | `language/language.json` 是 JSON 不是 plist，原 `loadingText()` 用 `getValueVectorFromFile` 读不到任何文案，`getGameText().find("点击开始")` 解引用 `end()` |
| 4 | 选卡界面缺少 `SeedPacket_Larger.png` | PlantsCard.plist 里没有该帧（只有 SeedPacket1/2/3.png），代码 3 处直接引用导致空 sprite |
| 5 | `SunFlower_2` 卡片/野外贴图缺失、`[Warning] animation key 'SunFlower_2' not found` | 注册表沿用旧硬编码名 `SunFlower_2`，资源包里帧名与 Spine 键都是 `SunFlower` |
| 6 | 第 1 关战场 `EXC_BAD_ACCESS`，栈在 `SPSBackgroundLayer::createPreviewZombie` | `GSZombiesAppearControl` 按关卡数据随机选僵尸时返回了不在 `ZombiesType` 枚举里的编号，`createDifferentZombies` 的 switch 没有 default，返回未初始化的野指针 |
| 7 | `PlayMusic` 在缺键时 `find()->second` 解引用 `end()` | `prohibit` 不在 MusicPath.xml 中，`World_1.cpp:578` 直接读 iterate 结果 |

---

## 二、改动明细

### 2.1 资源适配脚本（`scripts/`）
1. **新增 `scripts/pvr_unpack.py`**：把 CCZp（xxtea 加密，1024 词 keystream）转为 CCZ!；`--key` / `--dry-run` / `--check` 均可复用；按魔数遍历整个 Resources 目录（不再依赖扩展名）。
2. **扩展 `scripts/fix_mac_audio.py`**：`SOURCE_EXTENSIONS = (".ogg", ".lz")`，先把加密清单 `.reanim.compiled` 解密为明文再转码，最终 115 个音频转 mp3，并用正则改写 `MusicPath.xml` 属性值（只替换已产出 mp3 的条目），修复带点文件名（如 `mainmusic.mo3.1.lz`）比较逻辑。

### 2.2 文本/清单加载（`LoadingScene.h/.cpp`）
- 新增 `loadTextPlist(path)`：按 `cocos2d::Value::Type::MAP` / `STRING` 校验 plist 字典并写入 `gameText`；新增 `loadLanguageJson(path)`：用 rapidjson 解析 `language.json`（去 BOM，按 `UserDefault GAMELANGUAGE` 取语言，缺省 `"中文"`），实测载入 356 条。
- `loadingText()` 先读 `resources/Text/GameText.xml`、`PlantsText.xml`，再遍历 `TextPath.xml`；`ensureWorldDataKeys()` 补 `GAMEWORLD_1DATAS` / `_DIF` → `GameDataModernWorld` / `GameDataModernWorldDif`，并为 `SunFlower_2` 写入 AnimationPath 别名指向 `SunFlower`。
- `loadingAnimation()`：当 `animationData` 已有对应的目标数据时直接复用别名键，避免别名重复解析；`About.txt` 缺失回退空白 Sprite。

### 2.3 帧名与动画键回退
- `SPSSpriteLayer.cpp` / `GSButtonLayer.cpp`：`SeedPacket_Larger.png` → `SeedPacket1.png`。
- `SPSSpriteLayer::createPlantsImage` 与 `Plants::imageInit`：帧名缺失且以 `_2` 结尾时回退到去掉 `_2` 的帧名（`SunFlower_2.png` → `SunFlower.png`），注册表字面值保持不变（离线测试与 `validateIntegrity` 的旧硬编码基准表不受影响）。
- `SPSSpriteLayer::createPlantsAnimation`：Spine 键缺失时记录 `CCLOG` 并返回 `nullptr`，调用方据此跳过（不再调用空的 `SkeletonAnimation::create()`）。
- `GSPauseLayer.cpp`：直接解引用 `raptor` 键改为 `find` 判空。
- `LoadingScene.cpp`：帧名大小写修正 `Cocos2dx_Logo.png`。

### 2.4 音频与音乐播放
- `PlayMusic.cpp` 三处 `find` 加 `end()` 判空 + `CCLOG`；`World_1.cpp` 的 `prohibit` 改走 `PlayMusic::playMusic("prohibit", 1)`（缺键返回 -1）。

### 2.5 僵尸类型健壮性
- `Zombies.h/.cpp`：新增 `static bool isValidZombiesType(ZombiesType)` 覆盖 14 种可实例化类型。
- `GSZombiesAppearControl.cpp`：按概率表选类型时跳过非法编号并保留首个合法候选作为兜底；`getZombiesNumbersForAppearFrequency` 越界/为 0 返回 0。
- `GSAnimationLayer.cpp` / `SPSBackgroundLayer.cpp`：`Zombies*` 初始化为 `nullptr`，`createZombies` 对 `nullptr` 记录警告并跳过，预览僵尸跳过并 `continue`。

### 2.6 资源清单忽略规则
- `.gitignore` 用通配 `PlantsVsZombies/Resources/resources/*` 忽略解包后的混合大小写资源目录，只保留原仓库说明文件；`PlantsVsZombies/Resources/language/language.json` 入库。

---

## 三、验证记录

- 构建：`cd PlantsVsZombies/build-mac && cmake --build . -j8`，0 error。
- 离线单元测试：`clang++ -std=c++11 … ../tests/plant_registry_status_test.cpp -o /tmp/pr2_test/new_test && ./new_test` → `ALL TESTS PASSED`（注册表与状态系统无回归）。
- 运行冒烟（`open -n PlantsVsZombies.app --stdout /tmp/pvz_run13/run.log`）：
  - 加载界面显示"点击开始"，语言载入 356 条，115 个音频 PCM 载入；
  - 新建存档 `tester` → 冒险模式 → 现代世界 → 第 1 关，日志不再出现 `bad_alloc` / 野指针崩溃；
  - 日志仅余非阻断告警：`About.txt not found, using empty sprite`、`ClippingNode warning: _stencil is nil.`、`GLFWError #65544`（环境）、个别 `Unsupported zombies type skipped`。
  - 进入战场后向日葵卡片贴图回退为 `SunFlower.png` 并正常显示，流程可回到地图并更新关卡进度。

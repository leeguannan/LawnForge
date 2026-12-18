# PR #1: macOS Apple Silicon (M3 16GB) 移植与可编译运行底座

- **分支名**：`feat/macos-m3-port`
- **基线分支**：`master`（原仓库 `https://github.com/ErLinErYi/PlantsVsZombies`）
- **目标平台**：macOS on Apple Silicon (M3 / 16GB)，采用 `x86_64` 目标架构 + Rosetta 2 运行，复用仓库内置 macOS 预编译静态库
- **红线约束**：本 PR **只做跨平台编译与运行移植**，严禁修改任何既有游戏玩法、数值或删除业务场景；严禁定义 `DLLTEST` 宏；严禁替换整个 `PlantsVsZombies/cocos2d/` 目录。

---

## 一、任务背景与上下文

原仓库为 Windows Visual Studio 2017/2019 工程，存在以下阻塞项导致无法直接在 MacBook Air M3 编译：
1. `PlantsVsZombies/cocos2d/external/*/prebuilt/mac/*.a` 全部为 `x86_64`（部分含 `i386`），不含 `arm64`。
2. `PlantsVsZombies/CMakeLists.txt` 仍为 `cocos new` 默认模板，未收录 `Classes/` 真实源码。
3. `Classes/` 中有 115 个源码文件为 GB18030/GBK 编码，且含中文枚举标识符（如 `OptionsSence.cpp` 中的 `OptionScene_CheckBox::显示信息`），Apple Clang 会直接报错。
4. 多处未用 `#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32` 隔离的 Win32 API 与 `libvlc.lib` 依赖。
5. 存在 MSVC 私有语法（将右值临时对象绑定到非 `const` 引用）。
6. macOS CoreAudio (`AudioDecoder.mm`) 不支持 `.ogg` 音频，且默认读取加密配置 `.reanim.compiled`。

---

## 二、精确执行步骤

### Step 1：环境检查
在终端确认工具链齐备：
```bash
xcode-select -p
softwareupdate --install-rosetta --agree-to-license || true
brew list cmake ninja python3 ffmpeg || brew install cmake ninja python3 ffmpeg
```

### Step 2：新增工具脚本并执行全仓 UTF-8 转码
新增 `scripts/convert_utf8.py` 并运行，将 `PlantsVsZombies/Classes/` 下所有 `.h`/`.cpp`/`.hpp`/`.c` 转为 **无 BOM UTF-8 + LF 换行**（跳过 `Classes/Based/vlc/`）：

```python
#!/usr/bin/env python3
import os

ROOT = "PlantsVsZombies/Classes"
converted = 0

for dirpath, dirnames, filenames in os.walk(ROOT):
    if "vlc" in dirnames:
        dirnames.remove("vlc")
    for fn in filenames:
        if not fn.endswith((".h", ".cpp", ".hpp", ".c")):
            continue
        path = os.path.join(dirpath, fn)
        raw = open(path, "rb").read()
        if raw.startswith(b"\xef\xbb\xbf"):
            raw = raw[3:]
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError:
            text = raw.decode("gb18030")
            converted += 1
        text = text.replace("\r\n", "\n")
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)

print(f"Converted {converted} non-UTF8 files to UTF-8.")
```

**强制检查**：运行后验证 `Classes/`（除 `vlc/`）中非 UTF-8 文件数量为 `0`。

### Step 3：逐文件应用跨平台源码补丁

#### 3.1 `PlantsVsZombies/proj.ios_mac/mac/main.cpp`
- 将 `#include "AppDelegate.h"` 更新为 `#include "Based/AppDelegate.h"`（保留 `AppDelegate app; return Application::getInstance()->run();`）。
- Win32 入口 `Classes/PlantsVsZombies.h/.cpp` 仅在 CMake 中排除，不做删除以保持对 Windows 构建的兼容。

#### 3.2 `PlantsVsZombies/Classes/Based/UserInformation.h` & `.cpp`
- **`UserInformation.h`**（原 L131, L192）：
  - 引入 `#include <cstdint>`。
  - 将 `static DWORD getScreenDisplayFrequency();` 改为 `static uint32_t getScreenDisplayFrequency();`。
  - 将 `static DWORD _screenDisplayFrequency;` 改为 `static uint32_t _screenDisplayFrequency;`。
- **`UserInformation.cpp`**（原 L15, L298-309）：
  - 将静态成员定义类型改为 `uint32_t`。
  - 使用平台宏隔离 `EnumDisplaySettings`：
    ```cpp
    uint32_t UserInformation::getScreenDisplayFrequency()
    {
    #if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32
        if (!_screenDisplayFrequency ||
            Global::getInstance()->userInformation->getIsSelectFullScreen() == cocos2d::ui::CheckBox::EventType::UNSELECTED)
        {
            DEVMODE dm;
            dm.dmSize = sizeof(DEVMODE);
            ::EnumDisplaySettings(nullptr, ENUM_CURRENT_SETTINGS, &dm);
            _screenDisplayFrequency = static_cast<uint32_t>(dm.dmDisplayFrequency);
        }
    #else
        if (!_screenDisplayFrequency)
        {
            _screenDisplayFrequency = 60;
        }
    #endif
        return _screenDisplayFrequency;
    }
    ```

#### 3.3 `PlantsVsZombies/Classes/Based/GlobalVariable.cpp`
- 在 `Global::checkAnimationInterval()`（原 L49-60）中：
  - 使用 `#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32` 包裹 `MessageBoxW(Director::getInstance()->getOpenGLView()->getWin32Window(), ...)`。
  - `#else` 分支改为 `CCLOG("[Warning] Low average FPS detected: %.1f", _sumAnimationInterval);` 并重置 `_frequence = 0;`（避免每帧刷屏或阻塞主循环）。
- 确认 `Classes/Based/GlobalVariable.h` 中 `#define MYRELEASE 0`。

#### 3.4 `PlantsVsZombies/Classes/Scenes/LoadingScene/LoadingScene.cpp`
- **`LoadingScene::changeFiles()`**（原 L575-590）：
  - 用 `#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32 ... #endif` 包裹 `MultiByteToWideChar`、`wchar_t`、`SetFileAttributes` 代码块。
- **`LoadingScene::calculateFileNumbers()`**（原 L433-447）：
  - 改为自适应加载：若 `FileUtils::getInstance()->isFileExist("resources/Text/TextPath.xml")` 为真，优先读取明文 `*.xml`（`IsEncryption = false`）；否则回退读取加密 `*.reanim.compiled`（`IsEncryption = true`）。

#### 3.5 `PlantsVsZombies/Classes/Based/LevelData.cpp`
- **`OpenLevelData::openLevelsData(const string& worlddata)`**：
  - 增加明文 JSON 兼容：如果 `str` 去除前导空白后首字符为 `'{'`，直接调用 `_document->Parse<rapidjson::kParseDefaultFlags>(str.c_str())`；否则保留原有 `decrypt(str, passWords)` 分支。
  - 同步在 `scripts/pvz_crypto.py` 新增离线加解密工具，便于后续查看/编辑 `.reanim.compiled` 与加密关卡 JSON：
    - 解密：`plain[j] = ((cipher[2*j] - 'x') << 4) + ((cipher[2*j+1] - 'z') & 0x0f)`
    - 加密：`cipher[2*j] = ((plain[j] >> 4) & 0x0f) + 'x'`, `cipher[2*j+1] = (plain[j] & 0x0f) + 'z'`

#### 3.6 `PlantsVsZombies/Classes/Based/VideoPlayer.h` & `.cpp`
- 用 `#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32` 包裹 `#include "Based/vlc/vlc.h"`、`#pragma comment (lib, "libvlc.lib")`、`#pragma comment (lib, "libvlccore.lib")` 及全部 `libvlc_*` 实现。
- 在 `#else` 分支提供非 Win32 Stub：
  - `using libvlc_time_t = int64_t;`
  - 所有公开成员方法（`play`, `stop`, `pause`, `draw`, `changeVideoState`, `setVideoTime`, `getVideoTime`, `setPrecent`, `getPrecent`, `setVolume`, `getVolume`, `instance`）保留一致签名并返回安全默认值，确保 `GameEasterEggs.cpp` 零修改编译链接通过。

#### 3.7 `PlantsVsZombies/Classes/Scenes/MainMenuScene/UpdateClient.cpp`
- 将 L116 的 `system(str.c_str());` 包裹在 `#if CC_TARGET_PLATFORM == CC_PLATFORM_WIN32` 内。

#### 3.8 修复 Apple Clang 严格 C++ 语法错误
- **`Classes/Scenes/SelectPlantsScene/SPSSpriteLayer.h:32` & `SPSSpriteLayer.cpp`**：
  - 将 `void createPlantsAnimation(..., Vec2& vec2, ...)` 改为 `const Vec2& vec2`。
- 全量编译时若 Clang 报告其他非标准语法（缺失 `#include <algorithm>`/`<cmath>`/`<cstring>`、非 `const` 引用绑定右值、控制流末尾缺少 `return`），一并按标准 C++11 修复并在 PR 中列出清单。

### Step 4：重写 `PlantsVsZombies/CMakeLists.txt`
完整替换 `PlantsVsZombies/CMakeLists.txt`：
- `cmake_minimum_required(VERSION 3.5)`
- `if(APPLE)` 强制设置 `CMAKE_OSX_ARCHITECTURES "x86_64"`，追加 `-DCC_TARGET_OS_MAC -DUSE_FILE32API -DGL_SILENCE_DEPRECATION`
- 锁定 `-std=c++11 -stdlib=libc++ -Wno-deprecated-declarations -Wno-reorder -Wno-invalid-offsetof`
- 关闭测试与 Lua/JS 目标（`BUILD_CPP_TESTS=OFF`, `BUILD_CPP_EMPTY_TEST=OFF`, `BUILD_LUA_LIBS=OFF`, `BUILD_JS_LIBS=OFF`），开启 `BUILD_EDITOR_SPINE=ON`
- 使用 `file(GLOB_RECURSE ... CONFIGURE_DEPENDS)` 收集 `Classes/*.cpp` 与 `Classes/*.h`，过滤排除：
  - `Classes/PlantsVsZombies.cpp` / `.h`
  - `Classes/Based/libpvz.h`
  - `Classes/Based/vlc/.*`
- macOS 追加 `proj.ios_mac/mac/main.cpp`，配置 `MACOSX_BUNDLE` 并将 `Resources` 拷贝到 `$<TARGET_BUNDLE_CONTENT_DIR:${APP_NAME}>/Resources`。

### Step 5：新增 macOS 音频格式检查与转码脚本
新增 `scripts/fix_mac_audio.py`：
- 扫描 `PlantsVsZombies/Resources/resources/` 下的 `.ogg` 文件；
- 若存在 `.ogg`，调用 `ffmpeg -y -i input.ogg -ar 44100 -b:a 128k output.mp3` 转换，并输出（或自动更新）`MusicPath.xml` 中对应的扩展名映射。

### Step 6：更新 `.gitignore`
确保以下路径不被提交到 Git：
- `PlantsVsZombies/build-mac/`
- `PlantsVsZombies/build/`
- `PlantsVsZombies/Resources/resources/images/`、`music/`、`animations/`、`fonts/`（避免提交受版权保护的第三方大体积素材文件，仅保留 README/说明与脚本）。

---

## 三、本地验证命令

```bash
cd PlantsVsZombies
mkdir -p build-mac && cd build-mac
cmake -G Ninja \
  -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
  -DCMAKE_OSX_ARCHITECTURES=x86_64 \
  -DCMAKE_BUILD_TYPE=Debug \
  ..
cmake --build . -j$(sysctl -n hw.ncpu)

# 架构校验
file ./PlantsVsZombies.app/Contents/MacOS/PlantsVsZombies

# 运行冒烟测试（确保已放置资源包）
./PlantsVsZombies.app/Contents/MacOS/PlantsVsZombies
```

---

## 四、验收标准（Definition of Done）

- [x] `Classes/` 下所有业务源码均为 UTF-8（无 BOM）且统一 LF 换行。
- [x] `cmake --build .` 在 MacBook Air M3 上 **0 error** 生成 `PlantsVsZombies.app`。
- [x] `file` 命令确认产物为 `Mach-O 64-bit executable x86_64`。
- [ ] 放入资源包后，程序正常启动并通过：`LoadingScene` → `MainMenu` → `SelectWorldScene` → `SelectPlantsScene` → `GameScene`。（受版权保护的资源包未上传至上流仓库，待自备后验证）
- [ ] 中文 UI 文字、Spine 动画、BGM/音效、窗口/全屏切换、空格暂停、1x/2x 倍速、存读档均正常，无崩溃。（同上，待资源包）
- [x] 未对 `cocos2d/` 引擎做破坏性改动（仅 8 个文件做 macOS SDK/Clang 编译兼容修复，见下节）。
- [x] PR 描述中附上：完整编译命令与输出摘要、修改文件清单、运行截图或控制台日志。

---

## 五、实际落地结果（macOS M3 / Apple Clang 21 实测）

### 5.1 工具链

Xcode 26.x 自带 Apple Clang（`x86_64-apple-darwin` 目标）、CMake、Ninja。

### 5.2 编译命令

```bash
cd PlantsVsZombies
mkdir -p build-mac && cd build-mac
cmake .. -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_BUILD_TYPE=Debug
cmake --build . -j8
```

输出摘要（第 18 轮全量构建）：

```text
build_exit=0
errors=0
warnings=83   # 绝大多数为第三方/平台废弃 API 警告，未开 -Werror
产物: build-mac/bin/Debug/PlantsVsZombies.app/Contents/MacOS/PlantsVsZombies (21,620,520 bytes)
file: Mach-O 64-bit executable x86_64
otool -L: 仅链接 Cocoa / OpenGL / OpenAL / AudioToolbox / QuartzCore / ApplicationServices / IOKit / Foundation / libiconv / libc++ / libSystem 等系统库，无第三方 dylib
```

增量构建复核：`ninja: no work to do.`

### 5.3 冒烟运行

```text
GLFWError #65544 (Cocoa Failed to retrieve display name) → 非致命
gl.version: 2.1 Metal - 90.5
gl.renderer: Apple M3
cocos2d: fullPathForFilename: No file found at resources/Text/TextPath.xml
cocos2d: fullPathForFilename: No file found at resources/Text/TextPath.reanim.compiled
```

结论：OpenGL 上下文在 Apple M3 上正常创建；后续资源缺失属预期（上流仓库未上传受版权保护的资源包，见 `PlantsVsZombies/Resources/resources/资源说明（重要）.txt`）。

### 5.4 代码修改清单

**编码与换行（工具脚本自动，95 个仅编码变更文件）**

- `scripts/convert_utf8.py`：GB18030 → UTF-8（无 BOM）+ LF，跳过 `Classes/Based/vlc/`。
- `scripts/fix_mac_audio.py`：`.ogg` → `.mp3`（44.1kHz/128kbps CBR）与 `MusicPath.xml` 映射同步。
- `scripts/pvz_crypto.py`：`.reanim.compiled` 和解密关卡 JSON 的离线加解密工具。

**CMake 重写（`PlantsVsZombies/CMakeLists.txt`）**

- `if(APPLE)` 锁定 `CMAKE_OSX_ARCHITECTURES=x86_64`、`-DCC_TARGET_OS_MAC`、`-DUSE_FILE32API`、`-DGL_SILENCE_DEPRECATION`。
- 追加 `-std=c++11 -Wno-deprecated-declarations -Wno-reorder -Wno-invalid-offsetof -Wno-error=argument-outside-range`（Apple Clang 21 对 bullet 内联 SIMD 的 warning-as-error 的兼容开关）。
- `BUILD_CPP_TESTS/BUILD_CPP_EMPTY_TEST/BUILD_LUA_LIBS/BUILD_JS_LIBS=OFF`，`BUILD_EDITOR_SPINE=ON`。
- `GLOB_RECURSE` 收集 `Classes/*.cpp|*.h`，过滤 `PlantsVsZombies.cpp/.h`、`Based/libpvz.h`、`Based/vlc/.*`；macOS 追加 `proj.ios_mac/mac/main.cpp`、`MACOSX_BUNDLE`、拷贝 `Resources`。
- 追加 include 目录：`cocos/editor-support`（spine）、`extensions`（cocos-ext.h）、`external/glfw3/include/mac`。

**业务源码（Classes/，Apple Clang 严格 C++ / 64 位修正）**

- `Based/UserInformation.h/.cpp`：`DWORD` → `uint32_t`，`EnumDisplaySettings` 用 `CC_PLATFORM_WIN32` 隔离，非 Win32 恒 60Hz。
- `Based/GlobalVariable.cpp`：`MessageBoxW` 用 `CC_PLATFORM_WIN32` 包裹，非 Win32 打日志并重置计数。
- `Based/LevelData.cpp`：明文 JSON 兼容（首字符 `{` 直接解析）。
- `Based/VideoPlayer.h/.cpp`：Win32 下 `libvlc` 全部隔离，非 Win32 提供 Stub，签名保持一致。
- `Based/Dialog.h/.cpp`：`label()` 的 `Vec2&` → `const Vec2&`。
- `Based/UserWinRequirement.h`：去掉多余限定 `UserWinRequirement::UserWinRequirement::create`。
- `Based/UserData.h/.cpp`：`char*` key/value 参数全部改 `const char*`；rapidjson `AddMember` 的 `size()`（size_t）在 64 位下构造歧义 → `static_cast<int>`。
- `Scenes/LoadingScene/LoadingScene.cpp`：`MultiByteToWideChar`/`SetFileAttributes` 用 Win32 宏隔离；明文/加密资源自适应；`wglSwapIntervalEXT` 换 `glfwSwapInterval`。
- `Scenes/MainMenuScene/UpdateClient.h/.cpp`：`system()` 用 Win32 宏隔离；`createButton` 的 `Vec2&` → `const Vec2&`。
- `Scenes/MainMenuScene/InputDataScene.h/.cpp`、`QuitScene.h/.cpp`：`createButtons`/`createDataButton` 的 `Vec2&` → `const Vec2&`。
- `Scenes/MainMenuScene/OptionsSence.h/.cpp`：`createCheckBox`/`createSlider` 的 `Vec2&` → `const Vec2&`；`wglSwapIntervalEXT` 换 `glfwSwapInterval`。
- `Scenes/SelectPlantsScene/SPSSpriteLayer.h/.cpp`：`createPlantsAnimation` 的 `Vec2&` → `const Vec2&`；`sortPlantsCard` 迭代器解引用修正为 `card->cardTag`。
- `Scenes/WorldScene/World_1.cpp`：控制流里的 `void` 三元表达式改为 `if/else if`。
- `Zombies/Zombies.cpp`：`setZombieAttributeForGameType` 的三元表达式改为 `if/else if`。
- `proj.ios_mac/mac/main.cpp`：`#include "AppDelegate.h"` → `#include "Based/AppDelegate.h"`。
- `README.md`：补充移植状态说明。

**引擎 cocos2d 最小兼容修复（8 个文件，均为编译期 SDK/Clang 兼容，不改行为）**

- `cocos/2d/CCFontAtlas.cpp`：`iconv_close(_iconv)` / `iconv(_iconv, ...)` 显式 `reinterpret_cast<iconv_t>(_iconv)`，解决 Apple SDK 中 `_iconv` 类型（void* / iconv_t）不变的问题。
- `cocos/audio/apple/AudioCache.h`：补 `#include <functional>`。
- `cocos/audio/apple/AudioEngine-inl.h`：补 `#include <list>`。
- `cocos/audio/mac/CDAudioManager.m`、`CDXMacOSXSupport.h/.mm`：改名避免与 macOS SDK `AudioSession.h` 冲突的 `kAudioSessionProperty_OtherAudioIsPlaying` / `kAudioSessionProperty_AudioRoute` 枚举（加 `CD` 前缀）及 `AudioSessionGetProperty` → `CDAudioSessionGetProperty`。
- `cocos/platform/desktop/CCGLViewImpl-desktop.h`：`MessageBoxW(glfwGetWin32Window(window), ...)` 用 `CC_PLATFORM_WIN32` 包裹（原代码在 macOS 上直接引用了 Win32 API）。

### 5.5 限制

- 上流仓库不包含受版权保护的 `images/music/animations/fonts` 资源包；`Resources/resources/` 仅有说明文件。因此 LoadingScene 之后的真机冒烟测试与 `.ogg` 转码脚本需自备资源包后执行。
- 目标架构为 `x86_64`，依赖 Rosetta 2 在 Apple Silicon 上运行；未构建原生 arm64（预编译静态库无 arm64 片段）。

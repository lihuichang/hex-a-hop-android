# Hex-A-Hop for Android

`Hex-A-Hop`（Tom Beaumont, 2005）的 Android 移植版。六边形走格子解谜：踩碎所有绿色格子过关，没有时间限制。

- 原版源码：`hex-a-hop-1.1.0`（C++ / SDL 1.2）
- 本工程：原生 NDK + SDL2，游戏逻辑与 `data/` 资源全部沿用原版，仅替换平台层并补充触屏操作

## 相关链接

- 游戏官网（介绍）：<https://hexahop.sourceforge.net/about.html>
- 官方下载页：<https://hexahop.sourceforge.net/downloads.html>
- 原始源码包 / 二进制下载：<https://sourceforge.net/projects/hexahop/files/>
- 开发版代码仓库：<https://sourceforge.net/p/hexahop/code/>
- 制作名单与素材致谢：<https://hexahop.sourceforge.net/credits.html>

本工程的 `data/` 资源取自原版 1.1.0 发行包；如需自行获取，请到上面的下载页下载源码包，再拷贝其中的 `data/` 目录。

## 许可与版权

- 原版 `Hex-A-Hop` 版权所有 (C) 2005 Tom Beaumont，以 **GNU GPL v2**（或更新版本）发布。
- 本移植版是其衍生作品，代码部分同样以 **GNU GPL v2** 发布，完整许可文本见 [COPYING](COPYING)。
- 若要分发编译好的 APK，请一并提供本工程源码（或附上获取源码的方式），以符合 GPLv2 要求。
- 字体：`app/src/main/assets/data/font_cn.ttf` 是 [Noto Sans SC](https://fonts.google.com/noto/specimen/Noto+Sans+SC) 的子集，遵循 SIL Open Font License 1.1，© 2014-2021 Adobe / Google。仅做了字形子集裁剪，未修改字形。

### 音乐与音效（注意：不全是 GPL）

原版 `data/*.ogg` 每首歌/每个音效旁边都有同名 `.ogg.xml` 记录作者与授权，**它们不是 GPL**：

| 文件 | 授权 | 作者 |
| --- | --- | --- |
| `music-ending-nonfree.ogg`、`music-game-nonfree.ogg`、`music-game-nonfree-1.ogg` | CC BY-NC-SA 3.0（**禁止商业使用**） | remaxim |
| `sound-builder/collapse/found-antiice/found-jump/lift-down/lift-up/spinner-nonfree.ogg` | CC Sampling Plus 1.0 | Freesound.org |
| `sound-death.ogg`、`sound-laser.ogg` | CC BY 3.0 | Michel Baradari |
| `sound-used-antiice.ogg` | CC BY 3.0 | Sander M |
| `sound-used-jump.ogg` | CC BY-SA 3.0 | Tomasz Mazurek |
| `sound-crack/explode-big/explode-small/floater-enter/ice/trampoline/win.ogg` | Public Domain Dedication | remaxim / Stephen Cameron / Ari Mustonen |

也就是说：代码是 GPLv2，但整包**不能商用**，且再分发时要保留上述署名与各自许可。公开发布（例如 GitHub 仓库）时请照抄本节，或把 `data/*.ogg.xml` 一起保留。

> 为缩小安装包体积，本移植把三首音乐重新编码为约 64 kbps Vorbis（原始为 94–138 kbps），仅码率变化，作者与授权不变。


## 目录结构

```
app/src/main/jni/src/
  game/            原版游戏逻辑（hex_puzzzle.cpp、menus.h、level_list.h 等，基本未改动）
  platform/        Android 平台层，替代原版的 gfx.cpp / text.cpp / sfx.cpp
    gfx_android.cpp   SDL2 窗口、主循环、软件面渲染、触摸映射、黑边虚拟按键
    text_stb.cpp      stb_truetype 文字渲染（UTF-8）
    audio_android.cpp stb_vorbis + SDL2 混音
app/src/main/assets/data/   原版 data 资源 + font_cn.ttf
app/src/main/java/org/hexahop/HexAHopActivity.java  SDLActivity 子类、资源解压、触摸转发
```

## 构建

需要 JDK 17、Android SDK（compileSdk 36）、NDK 28、CMake 3.22。

```powershell
$env:JAVA_HOME='<jdk-17>'
$env:ANDROID_HOME='<Android SDK>'
.\gradlew.bat assembleDebug
```

APK 输出：`app/build/outputs/apk/debug/app-debug.apk`

## Release 签名

签名信息从**用户环境变量**读取，仓库里不保存任何密码：

| 变量名 | 说明 |
| --- | --- |
| `SIGN_KEY_FILE` | keystore 路径（.jks） |
| `SIGN_KEY_ALIAS` | 密钥别名 |
| `SIGN_KEY_PWD` | 密钥口令 |
| `SIGN_STORE_PWD` | 可选，keystore 口令；未设置时与 `SIGN_KEY_PWD` 相同 |

```powershell
.\gradlew.bat assembleRelease
# 输出：app/build/outputs/apk/release/app-release.apk
& "<Android SDK>\build-tools\36.0.0\apksigner.bat" verify --print-certs app\build\outputs\apk\release\app-release.apk
```

环境变量缺失时 release 构建产物不签名（仍可编译），不会报错。

## 相对原版的移植改动

- **图形**：SDL 1.2 软件面改用 SDL2。保留原版 640x480 ARGB8888 软件面，每帧 `SDL_UpdateTexture` 上屏，`SDL_RenderSetLogicalSize` 做 4:3 等比缩放。
- **文字**：去掉 SDL_ttf，改用 `stb_truetype` 直接画进软件面，支持 UTF-8。
- **音频**：替换 SDL_mixer 为 `stb_vorbis` + SDL2 音频回调，保留原版淡入淡出、切歌与暂停语义。
- **输入**：触摸 → 鼠标事件。点击任意格子朝最近的六个方向走一步；按住可连走。
- **黑边虚拟按键**：左右黑边分别放六向方向盘（左上）与菜单键、撤销键；黑边内除按键外不响应，系统返回手势/返回键照常可用（返回键打开暂停菜单）。
- **界面**：菜单、帮助、结算、关卡名全部中文化，按键提示改为触摸操作说明。
- **数据与存档**：`assets/data` 首次启动解压到 `files/data`（用 `.version` 标记版本）；存档仍在 `files/.hex-a-hop`。

## 已知限制

- 选关地图的横向平移上限沿用原版设计：最多到“已解锁关卡的右边界”，进度越多可看范围越大。
- 仅适配横屏手机（landscape），平板/折叠屏按 4:3 居中显示。

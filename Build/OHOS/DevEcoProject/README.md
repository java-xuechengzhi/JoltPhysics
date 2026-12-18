# Jolt Physics Samples — 鸿蒙版（完整移植）

这是把 Jolt Physics 官方 `Samples.exe`（交互式物理示例界面）**原样移植**到 HarmonyOS NEXT（鸿蒙 7 / API 26）的工程。

## 移植原则

`Samples/SamplesApp.cpp` 和 `Samples/Tests/**` 下的全部物理示例（约 150 个）**一行未改**，渲染、UI、物理、输入逻辑全部复用官方源码。只新增了平台适配层。

## 工程位置

本目录 `Build/OHOS/DevEcoProject/` 就是完整的 DevEco Studio 工程，直接用 DevEco Studio 打开即可。它自包含：

- `entry/src/main/cpp/libs/<abi>/*.a`：预编译好的原生静态库（arm64-v8a 真机 + x86_64 模拟器），**已随仓库提交**
- `entry/src/main/cpp/include/`：Jolt + TestFramework 头文件
- `entry/src/main/resources/rawfile/Assets/`：字体、UI、模型、赛道等素材
- `entry/src/main/resources/rawfile/Jolt/Shaders/`：Vulkan 预编译 shader（.spv）
- `entry/src/main/ets/pages/Index.ets`：XComponent 承载界面

源码适配在仓库的 `Jolt/`、`TestFramework/`、`Samples/` 中；OHOS 交叉编译脚本在 `Build/OHOS/CMakeLists.txt` + `ohos_napi.cpp`。

## 运行方式（拉下来就能跑）

1. 用 DevEco Studio（API 26 / HarmonyOS 7）打开本目录 `Build/OHOS/DevEcoProject`
2. **自动签名**：File → Project Structure → Signing Configs，勾选 `Automatically generate signature`，用华为账号登录（工程里的 signingConfigs 为空，需在 DevEco 里生成一次本机证书）
3. 连接鸿蒙 7 设备或模拟器，点运行
4. 界面上用**下拉框**选择场景（145 个），点「启动」进入；想换场景直接选新的再点「启动」（会自动切换）

操作：单指旋转/点击，长按拖拽物体，双指拖动平移，双指捏合缩放，双指点击返回菜单；顶部按钮有暂停/单步/重置/菜单。

## 对 Jolt 源码做的改动（均为新增 OHOS 分支，不影响原平台）

| 文件 | 改动 |
| --- | --- |
| `Jolt/Core/Core.h` | 新增 `JPH_PLATFORM_OHOS`（`__OHOS__` 在 `__linux__` 之前判断），breakpoint 分支纳入 OHOS |
| `Jolt/Core/Semaphore.h` | OHOS 走 pthread 分支 |
| `Jolt/Compute/VK/ComputeSystemVKImpl.cpp` | OHOS 用 `dlopen` 加载 `libvulkan.so` |
| `TestFramework/Window/ApplicationWindowOHOS.{h,cpp}` | 新增：XComponent surface → OHNativeWindow，线程安全事件队列，触摸手势（照搬 Android 版） |
| `TestFramework/Input/OHOS/KeyboardOHOS.{h,cpp}` | 新增：键盘输入 |
| `TestFramework/Input/OHOS/MouseOHOS.{h,cpp}` | 新增：鼠标/触摸输入 |
| `TestFramework/Application/Application.cpp` | 三处平台分支 + UI scale，加入 OHOS |
| `TestFramework/Application/EntryPoint.h` | 新增 OHOS 入口 `ohos_samples_main()` |
| `TestFramework/Renderer/VK/RendererVK.cpp` | OHOS surface：`vkCreateSurfaceOHOS` + `VK_OHOS_surface` 扩展 + surface 重建回调 |
| `TestFramework/Utils/AssetStream.{h,cpp}` | OHOS 用可设置的基础路径读取沙箱里的素材 |
| `TestFramework/Utils/Log.cpp` | OHOS 用 hilog |
| `TestFramework/TestFramework.cmake` | OHOS 源文件与链接库（vulkan/native_window/ace_napi/hilog/rawfile/ace_ndk） |
| `Samples/Samples.cmake` | OHOS 构建为共享库 |
| `Samples/SamplesApp.cpp` | shader 基础路径加 OHOS 分支（仅此一行；其余完全未动） |

## 重新编译原生库

```bash
CM="/c/Program Files/Huawei/DevEco Studio/sdk/default/openharmony/native/build-tools/cmake/bin/cmake.exe"
TOOL="/c/Program Files/Huawei/DevEco Studio/sdk/default/openharmony/native/build/cmake/ohos.toolchain.cmake"
NINJA="/c/Program Files/Huawei/DevEco Studio/sdk/default/openharmony/native/build-tools/cmake/bin/ninja.exe"
"$CM" -S "D:/git3/JoltPhysics/Build/OHOS" -B "D:/git3/JoltPhysics/Build/OHOS/build_arm64" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$TOOL" -DCMAKE_MAKE_PROGRAM="$NINJA" -DOHOS_ARCH=arm64-v8a -DCMAKE_BUILD_TYPE=Release
"$CM" --build "D:/git3/JoltPhysics/Build/OHOS/build_arm64" --target Samples
```

把产物 `libSamples.so` 改名为 `libsamples.so` 放入 `entry/libs/<abi>/` 后在 DevEco 里重新构建 HAP。

## 已知限制

- 签名使用本机调试证书（bundleName `com.example.myapplication`）。真机若报 UDID 不匹配，需在 DevEco 里对该设备重新自动签名。
- 模拟器需先在 DevEco 里下载 HarmonyOS 7 系统镜像（命令行下载可能不完整）。
- 场景选择改为下拉框（`SceneOptions.ets` 从 RTTI 自动生成 145 项），选中后点「启动」，通过 `nativeStart(scene)` 以 `Samples <name>` 命令行启动对应示例。
- 切换场景需先「退出」再重新「启动」（重启渲染线程）。
- 修复了素材路径：rawfile/Assets 内容解压到沙箱根目录，使 `Shaders/VK/*.spv` 等路径正确；否则会黑屏。


## 移动端适配（可用性优化）

- 字体：OHOS 的 UI scale 从 3.0 改为 1.0（`Application.cpp`），场景内说明文字不再巨大重叠。
- 触控按钮：顶部新增「暂停/继续」「单步」「重置」「菜单」按钮，通过 `nativeKey(EKey)` 把 PC 快捷键（P/O/R/ESC）注入到示例，无需键盘。
- 触摸手势：单指旋转/点击，长按拖拽物体，双指拖动平移，双指点击返回菜单，**双指捏合缩放场景**。
- 双指缩放：ArkTS `PinchGesture` 检测捏合，通过 `nativeZoom(delta)` 注入到 `MouseOHOS::GetZoom()`，`Application::UpdateCamera` 沿视线方向推进/后退相机实现缩放（捏合放大、捏小缩小）。
- 场景内菜单是 Jolt 官方示例自带的英文菜单（各平台一致，未改动示例功能）。

## 真机已验证

HarmonyOS 7 真机上：资产解压成功、渲染线程稳定运行、场景正常渲染（FPS 正常）、字体正常大小、控制按钮生效。

## 已验证

在 HarmonyOS 7 真机上: 资产解压成功、渲染线程稳定运行、场景正常渲染（FPS 正常）、字体正常、控制按钮生效。

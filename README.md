# Scene · Y02

适用于有道 Y02（RK3562）的 Falcon 横屏设置面板。只调渲染帧率，不改分辨率。需要本机 Global.execShell 及系统权限，不会自动获取权限，也不需要联网。

![Y02 帧率页实拍截屏](docs/display.png)

| 选项 | 行为与边界 |
| --- | --- |
| 屏幕帧率 | 30 / 45 / 60 帧。调用 `miniapp_cli setRenderConfig max_fps`，高亮的是上次成功提交的值，不是实测 FPS。不会改变面板时序，也不限制独立视频层。 |
| 笔头防误触 | 根据系统屏幕标记，在熄屏时独占 `led_control` 的按压事件，亮屏时释放。不会禁用底层硬件唤醒，刚切换屏幕时可能有短暂延迟。 |
| 组合截屏 | 开启后同时按 Home 和电源，完全松开后可再次使用。保存到 `/userdisk/Pictures/shot_YYYYMMDD_HHMMSS_001.png`，同秒重名自动顺延。不拦截原系统按键，可能同时返回桌面、熄屏或触发其他快捷键。 |
| CPU 锁频 | 408 / 600 / 816 / 1008 / 1200 / 1416 MHz。仅允许当前频率表及原策略范围内的值，写回检查上下限。选「系统」恢复首次锁频前的范围。高频增加耗电，实际频率仍受温控约束。 |
| 休眠断网（实验） | 原厂 / 30 分钟 / 停用深睡，需再次点同一项确认。控制的是**整机自动深睡**，不是单独的无线开关。停用会增加待机耗电。 |

### 休眠规则

该固件从最后一次输入起计时：600 秒自动熄屏，1200 秒请求深睡。原厂差值为 **10 分钟**，而非 30 分钟。30 分钟模式把触发点改成自动熄屏时间加 1800 秒；手动电源键熄屏不重新定义计时起点。原生脚本负责关闭蓝牙和 Wi-Fi，USB、播放、下载或通话等可能阻止深睡。已经启动的睡眠流程不受影响。

仅识别匹配的 Y02 配置。重载时短暂将内存中的规则副本绑定到系统配置路径，向原守护进程发送 SIGUSR1，观察读取关闭事件后解除绑定；另有独立进程看护清理。不改写原配置，不安装启动项。**不要在应用策略的同时修改系统熄屏时间。** 没有独立的策略读回 API，界面仅显示上次请求或原厂值；外部重载、系统熄屏设置改变或重启可能使请求失效。选择「原厂」恢复系统规则。不确定时请保持原厂设置。

### 安装与恢复

从 [Releases](https://github.com/Guzhuooo/PenDial/releases) 获取 AMR，或从 [Actions](https://github.com/Guzhuooo/PenDial/actions) 下载并解压 PenDial-AMR。下面用 `PenDial.amr` 作为本地文件名：

```sh
adb push PenDial.amr /tmp/PenDial.amr
adb shell miniapp_cli install /tmp/PenDial.amr
adb shell miniapp_cli start 8003562000028060 index
# 用实际文件名替换示例，仅取指定截图
adb pull /userdisk/Pictures/shot_20261225_080000_001.png ./
```

本机实际要求位置参数 `index`，带 `--` 会尝试加载错误页面。首次打开会校验并释放 CI 编译的程序到私有临时目录 `/tmp/pendial-run`。输入功能开启时助手在离开页面后继续运行，两项都关闭后自动退出。设置不跨重启。升级或卸载前请先关闭两项输入功能、恢复系统 CPU 和原厂深睡，按需重新选择帧率。卸载不会清除用户截图，也不会自动撤回当前会话中的系统更改。

### 构建

Ubuntu 22.04，GCC/G++ AArch64 交叉工具链，Node 20.18.0 和 `aiot-vue-cli@1.0.32`。无需上传厂商 SDK、系统库或设备数据。原生部分是独立 ELF，不是由 Falcon 加载的 JSAPI 动态库。

```sh
sudo apt-get install g++-aarch64-linux-gnu
npm install -g aiot-vue-cli@1.0.32
npm test
bash build.sh
npm run build
npm run package
```

Windows 可将 CI 的 y02-aarch64 解压为 `build/pendial`，跳过交叉编译步骤。打包器核对 manifest、版本、图标、脚本和内嵌 ELF。真机证据及待验证项见 [设备画像](docs/y02.md)。

# 标点助手

在 Windows 上使用微软拼音时，按住 Shift 再按方括号，程序根据当前输入框的中英文状态输出标点。

| 快捷键 | 中文模式 | 英文模式 |
| --- | --- | --- |
| Shift + [ | 「 | { |
| Shift + ] | 」 | } |

## 下载与使用

1. 打开 [v1.0.0 下载页](https://github.com/gitlibingchen/desktop-tools/releases/tag/punctuation-assistant-v1.0.0)，下载 Windows x64 压缩包。
2. 把「标点助手.exe」解压到固定目录，双击运行。首次启动会为当前用户开启登录自启动。
3. 点击任务栏通知区域的「」图标打开菜单。图标可能位于折叠区域。

| 菜单项 | 作用 |
| --- | --- |
| 启用直角引号 | 取消勾选后释放两个快捷键，再次勾选即可恢复 |
| 开机自启动 | 控制当前用户登录时是否运行，关闭后重启程序会保留选择 |
| 打开文件所在位置 | 打开 EXE 所在目录 |
| 退出 | 关闭本次运行，保留自启动设置 |
| 彻底移除 | 确认后清除自启动和设置并退出，随后可手动删除 EXE |

## 工作方式与兼容性

程序通过 RegisterHotKey 注册两个系统级快捷键。触发时读取当前输入框的输入法模式，通过 WM_CHAR 发送字符。托盘图标根据系统主题和尺寸绘制。

已在 Windows 11 x64 的微软拼音下测试。某些编辑器的自动配对依赖原始按键事件，使用这两个快捷键时可能表现不同。遇到应用快捷键冲突时可在托盘菜单中暂停。

当前用户的设置位于 HKCU\Software\CornerQuoteKeys。登录启动项位于 HKCU\Software\Microsoft\Windows\CurrentVersion\Run 下的 CornerQuoteKeys。旧版用户可先退出旧程序，再将新版放在旧版同一目录运行。

## 本地构建

使用 Windows x64、PowerShell 和 [Zig 0.13.0](https://ziglang.org/download/#release-0.13.0)。将 zig.exe 加入 PATH，在本目录运行以下命令。

~~~powershell
.\build.ps1
~~~

也可使用参数 -Zig 指定 zig.exe 的完整路径。构建脚本先生成文件图标，编译版本资源，再链接应用。中间文件写入 build，最终程序位于 dist\标点助手.exe。

- [主程序](src/main.cpp) 处理快捷键、输入法、托盘菜单和自启动。
- [图标绘制](src/icon.h) 供托盘和[文件图标生成器](src/make-icon.cpp)共用。
- [版本资源](resources/app.rc) 定义 Windows 文件属性。

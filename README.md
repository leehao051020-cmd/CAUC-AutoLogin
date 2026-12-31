# CAUCLogin

中国民航大学宿舍网自动登录工具，适用于 Windows 10 / 11 x64 的 `CAUC-DORM` 无线网络。使用 C++17 和 Windows 原生 API 编写，登录时无需打开浏览器。

这是个人项目，与学校官方无隶属关系。请仅使用自己的账号，并遵守校园网使用规定。

> **使用前请注意**  
> 学校当前的 Dr.COM 接口通过 HTTP 传递账号和密码，请求网址中会包含凭据。网络设备、代理或服务器可能记录这些内容。网络名称和页面标识无法证明服务器身份。请仅在可信的校园网中使用，反馈问题时不要公开请求网址、抓包文件或含个人信息的截图。

## 首次设置

1. 从 GitHub Releases 下载 Windows 压缩包并解压，或按照下文从源码编译。把 `CAUCLogin.exe` 放在固定位置。
2. 连接 `CAUC-DORM`，在 Windows 的 Wi-Fi 设置中勾选「自动连接」。
3. 双击程序，按学校网页登录时的格式填写账号和密码，点击「保存并启用开机登录」。
4. 点击「用已保存账号登录」检查当前状态。如果已在线，程序会跳过提交，此时无法验证新密码是否正确。

之后每次登录 Windows，程序都会在后台等待网络就绪，最长约两分钟。只有识别到宿舍网、确认未在线且学校认证配置匹配时，才会提交一次登录请求。程序随后查询在线状态并退出，不会持续监控掉线。

## 管理登录

| 需求 | 操作 |
| --- | --- |
| 查看最近结果 | 再次打开程序，查看窗口底部 |
| 修改密码或移动程序 | 从新位置打开，重新填写账号密码并保存 |
| 临时停用 | 点击「停用开机登录」，保留凭据 |
| 移除程序 | 点击「停用并删除凭据」，再删除程序文件 |
| 认证页要求额外验证 | 打开 [学校认证页](http://192.168.100.200/) 手动完成 |

凭据保存在当前 Windows 用户的凭据管理器中，目标名为 `CAUCLogin/192.168.100.200`。启动项位于当前用户的 `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`，名称为 `CAUCLogin.Dorm`。程序在 `HKCU\Software\CAUCLogin` 下记录最近一次检查的时间和结果。

## 从源码编译

安装 Visual Studio 2022 或 Build Tools 的「使用 C++ 的桌面开发」组件及 Windows SDK。在 **x64 Native Tools Command Prompt for VS 2022** 中进入仓库根目录，执行以下命令。

```bat
build.cmd
```

脚本会编译 [src/CAUCLogin.cpp](src/CAUCLogin.cpp)，运行离线自检，并将程序输出到 `build\CAUCLogin.exe`。自检使用虚拟数据，不读取本机凭据，也不访问网络。

## 诊断

在包含 `CAUCLogin.exe` 的文件夹中打开 PowerShell，运行下列命令查看退出码。

```powershell
(Start-Process .\CAUCLogin.exe -ArgumentList '--self-test' -Wait -PassThru).ExitCode
(Start-Process .\CAUCLogin.exe -ArgumentList '--check' -Wait -PassThru).ExitCode
```

`--self-test` 返回 0 表示离线自检通过。`--check` 只读取网络状态和学校页面配置，不读取凭据或提交登录请求。

| `--check` 退出码 | 含义 |
| --- | --- |
| 0 | 校园网已在线 |
| 20 | 已连接宿舍网，尚未认证 |
| 21 | 未识别到宿舍网络 |
| 22 | 无法访问学校配置或配置已变更 |
| 23 | 无法识别认证状态 |

如果开机后没有运行，请检查任务管理器中的启动应用。若检查失败，请确认浏览器能否打开认证页，并检查 VPN 或代理是否影响校园网访问。

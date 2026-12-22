# JL 温湿度巡检车实车调试交接文档

当前分支、USB 架空验收结果和地面标定待办见[当前实车交接](real-car-handoff.md)。下文保留基准版本的准备步骤与验收表。

**项目** 第三题《智能环境巡检车（温湿度监测）》

**开发分支** `codex/inspection-car`

**固件基准** `f36492208d03165a3d72d4e479ba70fa97162904`

**开发环境** ESP32-S3、ESP-IDF 5.5.4、C++

源码已经完成 ESP32-S3 全量编译，应用固件为 247,744 字节。桌面模拟检查通过了计时、三档、点位流程、统计、报警、急停和屏幕故障停车逻辑。接下来需要你拿实车完成接线、烧录、传感器采集和地面标定，记录真实测试结果。当前距离、占空比和报警阈值均属于试车初值。

## 1. 获取工程与准备环境

- 仓库地址：[basstrank/JL 开发分支](https://github.com/basstrank/JL/tree/codex/inspection-car)。在 Windows 上建议将工程放在纯英文路径，如 D:/Projects/JL。
- 安装 Git、VS Code 和 ESP-IDF 5.5.4（ESP32-S3 目标）。优先使用已装好的 ESP-IDF 终端，安装配置可参考 [Espressif Windows 安装指南](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/get-started/windows-setup.html)。
- 打开 ESP-IDF 终端，执行下面命令确认工具链和版本。

```powershell
git --version
idf.py --version
python --version
```

首次克隆仓库时运行以下命令。

```powershell
git clone -b codex/inspection-car https://github.com/basstrank/JL.git
cd JL
```

如果电脑已有 JL 仓库，在仓库目录执行以下命令。

```powershell
git status
git fetch origin
git switch --track origin/codex/inspection-car
```

如果已有同名本地分支，使用 `git switch codex/inspection-car`、`git pull --ff-only`。若原有分支有未提交的修改，先保存到自己的分支。拉取完成后创建个人调试分支（首次执行）：

```powershell
git switch -c feature/real-car-debug
idf.py build
```

首次构建可能需要几分钟，出现 Project build complete 即可。若已有错误目标的旧工程配置，先确认处于本项目目录，再用 `idf.py set-target esp32s3` 后重新 build。仓库也提供基准版本的预编译固件包，具体使用方法见第 4 节。

## 2. 硬件核对与 DHT11 接线

准备 ESP32-S3 小车、两只电机及驱动板、SSD1306 OLED、三针 DHT11 模块、杜邦线、原配电源/电池及 USB 数据线。卷尺或直尺用于实测距离。固件离线运行，MAX98357 扬声器可暂不接入。

断开电池和 USB 后接线。先确认原有车轮、OLED 的接线与下表对应，已有接好的线按实物核对即可。

| 部件 | 程序默认引脚 | 核对事项 |
| --- | --- | --- |
| 左电机前进/后退 | GPIO12 / GPIO13 | 电机驱动输入 |
| 右电机前进/后退 | GPIO14 / GPIO21 | 电机驱动输入 |
| OLED | SDA 41、SCL 42 | SSD1306 128×64，0x3C |
| BOOT | GPIO0 | 主板自带按键，低电平有效 |
| RGB LED | GPIO48 | 主板自带 WS2812，用于报警 |
| DHT11 DATA | GPIO10 | 新增接线，先确认空闲 |

对照 DHT11 模块上 VCC、DATA、GND 的丝印逐针连接，不根据杜邦线颜色判断。

| DHT11 针脚 | 接到小车 |
| --- | --- |
| VCC | 如模块规格明确支持 3.3V，接主板 3V3。否则按模块规格供电，并处理 DATA 电平。 |
| DATA | GPIO10 对应的 S（信号）针，使用 3.3V 逻辑电平 |
| GND | GND，传感器与主控共地 |

ESP32-S3 GPIO 不应直接接入 5V DATA 信号。如果 DHT11 模块使用 5V 且 DATA 被上拉至 5V，需要合适的双向电平转换。模块有上拉电阻时先核对连接，缺少上拉时按器件要求将 DATA 上拉至正确的逻辑电压。参考 [ESP32-S3 数据手册](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf)。如果 GPIO10 已经被占用，选用其他确实空闲的引脚，并修改 main/config.hpp 中 kDhtPin。

检查是否有错插、电源反接或短路。传感器固定在车体通风位置，线缆避开车轮。首次测试把车轮架在稳固的支架上，移开手和衣物，按原配小车供电方案操作。

## 3. 备份原固件与首次烧录

以下命令使用 COM8 举例，应替换成设备管理器中实际显示的端口。插入 USB 数据线后，在设备管理器「端口（COM 和 LPT）」中观察新增的串口；若有多个端口，拔插一次核对。烧录期间保持连接稳定，同一端口只供一个程序使用。

本工程会更新应用、引导程序及分区表。首次烧录前先保留原车完整 Flash 内容。关闭 VS Code 中占用串口的监听窗口，车轮继续架空。在 ESP-IDF 终端运行以下命令。

```powershell
python -m esptool --chip esp32s3 -p COM8 flash_id
python -m esptool --chip esp32s3 -p COM8 -b 460800 read_flash 0 ALL ../original_car_backup.bin
Get-Item ../original_car_backup.bin
Get-FileHash ../original_car_backup.bin -Algorithm SHA256
```

基准工程配置为 16 MB Flash，必须先确认实际芯片与容量。若检测为 16 MB，完整备份应为 16,777,216 字节。备份失败或容量不符时，先排查端口、连接及芯片配置；如遇加密或读保护，保留错误日志，不尝试绕过。原车固件备份保存在仓库外，避免把原有网络配置公开。命令使用已验证环境中的 esptool 4.x 语法，参考 [官方读写命令文档](https://docs.espressif.com/projects/esptool/en/release-v4/esp32s3/esptool/basic-commands.html)。

首次使用单独的 `build-bench` 目录构建联调固件。此构建保持电机引脚为低电平，用于验证传感器、显示屏和按键。

```powershell
idf.py -B build-bench -D JL_BENCH_TEST=ON build
idf.py -B build-bench -p COM8 flash monitor
```

成功时串口应出现 Hash of data verified 或校验成功信息。上电后约 2.2 秒，联调固件会尝试读取一次 DHT11，串口以 `Bench DHT11 check` 报告结果。随后等待 OLED 出现 NORMAL READY，串口应有 `Motor output: disabled (bench test)` 和 `Ready: short=gear, double=start, long=stop`。退出串口监视器用 Ctrl+]。

如果出现 Failed to connect，检查供电、数据线、COM 号和串口占用。需要手动进入下载模式时，保持车轮架空，按住 BOOT，短按 RST，松开 BOOT，再尝试烧录；烧录完成后复位并确认进入程序。正常使用时不要把 RST 当作巡检按键。

## 4. 预编译固件（备用）

仓库 firmware/f364922-esp32s3.zip 包含同一基准提交的 bootloader、partition-table、应用固件、flash_args 和 SHA-256 校验清单。应用大小为 247,744 字节。若本地 SDK 暂未配置好，也可以先使用此包验证基准程序。

预编译固件默认 kEnableMotors=true，必须先确认实际主控为 ESP32-S3、16 MB Flash，以及引脚对应无误，完成第 3 节备份并架空车轮。解压至独立目录，从该目录使用已有的 esptool 4.x 执行下列命令。

```powershell
python -m esptool --chip esp32s3 -p COM8 -b 460800 write_flash "@flash_args"
```

改变引脚、速度、时间或报警阈值以后，需要重新编译源码并烧录新的固件，以便测试所修改的参数。日常调试建议走第 3 节的 idf.py 流程。

## 5. 按键、OLED 和温湿度验证

初始档位是 NORMAL。短按 BOOT 循环 NORMAL → FAST → SLOW → NORMAL。双击启动，第二次短按须在约 350ms 的双击窗口内。长按约 800ms 强制停车并回到待命，完成后可再次双击开始新一轮。

| 档位 | 初始 PWM 占空比 | 每点基础停留 |
| --- | ---: | ---: |
| SLOW | 60% | 8 s |
| NORMAL | 70% | 6 s |
| FAST | 80% | 4 s |

保持使用联调固件。双击 BOOT，小车仍停在支架上，OLED 显示 SIM MOVE，随后 STAY，按 P1、P2、P3 顺序切换。检查 LEFT X S 倒计时逐秒更新。停留期间，TEMP 显示摄氏温度，HUM 显示相对湿度（%RH）。传感器采样间隔至少 2.2 s。

若看到 DHT11 WAIT，稍等下一次采样；若持续 DHT11 RETRY，按第 8 节排查。正常一轮结束屏幕显示 DONE 和 POINTS 3 VALID 3（各点均至少有一次有效采样时）。

统计规则是每个点最后一次有效读数参与计算。记录串口三个点的最后有效读数，手算最大值、最小值与平均值，对照 T MIN/MAX、T AVG、H MIN/MAX、H AVG。无效点单独记录，不能将其当成零值参与平均。

报警测试步骤

- 初始温度上限 30℃，湿度上限 70%RH。任一有效读数超过上限，OLED 显示 ALERT: HIGH T/H，板载 RGB LED 闪红。
- 在车轮架空的停留阶段，观察环境湿度或轻轻向传感器哈气提高湿度，避免液滴、湿手或水汽凝结在电路板上。必要时在 config.hpp 临时设定贴近室内读数的测试阈值，重新编译烧录。
- 检查串口 alarm=ON 和 LED/OLED 告警。如果有有效读数回到正常范围，应显示 alarm=OFF 并清除告警。测试结束后在代码中恢复约定的报警阈值。

## 6. 电机方向验证与地面标定

确认采集和显示都正常后，在默认构建目录执行 `idf.py build` 和 `idf.py -p COM8 flash monitor`，烧录启用电机的固件。先架空双轮，双击启动，确认左右轮都向车头前进方向转动，到点均停转。若只有一侧转反，检查接线，并按实际情况修改 kReverseLeft 或 kReverseRight（true 表示反向）。不要带电拔插电机线。

在架空状态下，运行时长按 BOOT 检查提前停止，随后测试电机自动停止及重启。通过后取下 USB 线或安全固定线缆，在平整空旷地面用电池测试。驾驶中远离台阶、桌边、人员和障碍物，出现异常立即停电。

main/config.hpp 内的 kPoints 初始行驶时间如下，各行代表从上一个点到当前点的时间（P1 从起点出发）。此表未经过地面标定。

| 点位 | 慢速（ms） | 标准（ms） | 快速（ms） |
| --- | ---: | ---: | ---: |
| P1 | 600 | 500 | 450 |
| P2 | 850 | 750 | 650 |
| P3 | 1050 | 900 | 800 |

标定步骤

- 用胶带标出起点与三个期望停靠位置，确保运行空间足够。正式路线也可以使用三个自定距离。
- 同一档、同一初始时长测至少 3 次直行距离，取平均。记录速度和每段实际行驶时间。若小车跑偏，先检查左右轮、电源和地面，必要时小幅调整 kLeftTrim、kRightTrim。
- 对每段按「新时长 = 原时长 × 目标距离 ÷ 实测平均距离」估算初值，逐步调整 kPoints 中相应档的时间。没有明显位移时先检查电机供电和方向，不用零距离计算。
- 修改一个参数后重新编译烧录，再重复测量。三档都应能完成三次停靠。运行期间长按验证急停。
- kPoints 中最后一项 stay_ms 为该点附加停留时间，默认 0；三档的基础停留保持 8、6、4 秒。调试阶段需要变化时，将最终值写入源代码并说明原因。

## 7. 实车验收与记录表

按以下顺序完成测试，并将真实串口、照片及视频交给 PPT 和答辩同学。

| 验收项目 | 预期现象 | 实测记录 |
| --- | --- | --- |
| 上电待命 | NORMAL READY，电机停止 | 待填写 |
| 短按 | 三档循环切换 | 待填写 |
| 双击 | P1、P2、P3 按序运行 | 待填写 |
| 停车计时 | 三档分别 8/6/4 秒，逐秒显示 | 待填写 |
| DHT11 | 温湿度有效、随环境变化 | 待填写 |
| 统计 | 点位总数及有效数正确，极值/均值可核对 | 待填写 |
| 阈值报警 | 高温或高湿告警，恢复后清除 | 待填写 |
| 长按急停 | 约 800ms 长按后停止，回到待命 | 待填写 |
| 地面巡检 | 三点依次停车，全程自动结束 | 待填写 |

每档完成一次全程后填写下表。距离、时长和温湿度请使用实际测量值。

| 档位/点位 | 实测距离1/2/3（cm） | 平均距离（cm） | 最终时长（ms） |
| --- | --- | --- | --- |
| SLOW / P1 | | | |
| SLOW / P2 | | | |
| SLOW / P3 | | | |
| NORMAL / P1 | | | |
| NORMAL / P2 | | | |
| NORMAL / P3 | | | |
| FAST / P1 | | | |
| FAST / P2 | | | |
| FAST / P3 | | | |

数据记录表（每轮复制一份并注明档位、日期、固件版本）。

| 巡检点 | 最后有效温度（℃） | 最后有效湿度（%RH） | 停留时长（s） | 报警/备注 |
| --- | --- | --- | --- | --- |
| P1 | | | | |
| P2 | | | | |
| P3 | | | | |
| 最高/最低/平均 | | | | 有效点数 |

至少保留一段连续录像（启动、前进、停车倒计时、温湿度显示、下一点、完成），一段急停测试，OLED 统计与报警照片、真实串口输出，以及上述实测参数。串口日志中，Start patrol、Move to、Arrived、Recorded point、Patrol complete 分别对应启动、行驶、到点、记录数据和完成。

## 8. 故障排查

| 现象 | 优先检查 |
| --- | --- |
| idf.py 不是命令 | 使用 ESP-IDF 5.5.4 终端，检查版本与工具链环境 |
| 串口不存在/连接失败 | 换 USB 数据线/接口，核对 COM，退出 monitor，必要时进入下载模式 |
| OLED 不亮 | 断电检查 VCC/GND、GPIO41/42、0x3C 地址与屏幕型号；倒置调整 kOledRotate180 |
| DHT11 一直 RETRY | 查串口的 GPIO10 诊断。`no sensor response` 优先核对传感器供电、共地、实际信号针和插接。`DATA held low` 或 `DATA stayed low` 优先检查是否接到地或缺少上拉。响应、数据脉冲或校验错误时检查上拉和线路接触。 |
| 电机不转 | 检查串口是否显示 `Motor output: enabled`，并核对电机供电、驱动线路和占空比 |
| 走错方向/明显跑偏 | 先架空检查双轮正向，核对 kReverseLeft/Right 与左右轮修正值 |
| 频繁复位或电池发热 | 立即停电，检查电池、电机堵转、错接或供电压降 |
| DONE 但 VALID 少于 3 | 至少有点位未得到有效采样，以串口日志定位，修好后完整重测 |
| OLED 通信失败 | 串口会提示错误并停车；断电检查接线后复位 |
| 无 LED 告警 | 检查传感器读数是否超过阈值、OLED ALERT 与 alarm=ON、GPIO48 RGB 型号 |

## 9. 回传调试结果

参数位于 main/config.hpp，硬件驱动在 main/hardware.hpp 和 hardware.cpp，巡检与统计在 main/inspection.hpp 和 inspection.cpp，程序入口在 main/main.cpp。正常调试优先修改配置文件。

将最终参数和必要修复保存在自己的分支，重新编译确认通过，再提交。分支首次推送时执行以下命令。

```powershell
git status
git diff
idf.py build
git add main/config.hpp
git commit -m "完成实车巡检参数标定"
git push -u origin feature/real-car-debug
```

如果另有修复，在 git add 时显式指定实际修改的文件。通过 GitHub Pull Request 把实车验证后的变更提请小组评审，提交说明写清实际接线、测试档位、标定值、通过项和遗留问题。将验收照片、视频及真实数据交给负责报告和答辩的组员。仓库公开，上传的日志及资料要确认无账号、密码、原车固件备份等敏感内容。

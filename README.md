# JL 智能环境巡检车

课程题目三，智能环境巡检车（温湿度监测）。基于 ESP32-S3、ESP-IDF 5.5.4 和 C++，离线运行。小车按点位表行驶，停车倒计时期间读取 DHT11，完成后显示温湿度统计。短按切档、双击启动、长按急停。

## 交接资料

- [当前交接文档和实车验收记录](docs/real-car-handoff.md)
- [实车调试步骤和标定表](docs/handoff.md)
- [关闭电机的联调版固件](firmware/JL-ESP32S3-16MB-bench.zip) · [启用电机的行驶版固件](firmware/JL-ESP32S3-16MB-drive.zip)
- [原始交接文档（Word）](docs/实车调试交接文档.docx) · [基准固件 `f364922`](firmware/f364922-esp32s3.zip)

## 获取与编译

在 ESP-IDF 5.5.4 终端中执行。Windows 上建议使用纯英文工程路径。

```powershell
git clone -b feature/real-car-debug https://github.com/basstrank/JL.git
cd JL
idf.py build
```

已经克隆仓库的同学可以执行：

```powershell
git fetch origin feature/real-car-debug:refs/remotes/origin/feature/real-car-debug
git switch --track origin/feature/real-car-debug
idf.py build
```

已有本地 `feature/real-car-debug` 时，切换到该分支后执行 `git pull --ff-only origin feature/real-car-debug`。切换前先保存未提交的改动。

首次联调请先按[交接文档的烧录步骤](docs/handoff.md#3-备份原固件与首次烧录)确认串口和 Flash 容量，备份原固件并架空车轮。用单独的构建目录生成关闭电机输出的固件。

```powershell
idf.py -B build-bench -D JL_BENCH_TEST=ON build
idf.py -B build-bench -p COMx flash monitor
```

把 `COMx` 换成设备管理器显示的串口。联调固件上电后先输出 `Bench DHT11 check`，随后以 `Motor output: disabled (bench test)` 确认电机输出关闭并进入待命。传感器与显示通过检查后，使用默认的 `idf.py build` 和 `idf.py -p COMx flash monitor` 编译并烧录行驶版。

## 硬件与引脚

GPIO 配置集中在 `main/config.hpp`。下表的电机、OLED 和 BOOT 引脚沿用课程 qebabe-xiaoche 主板配置。本车实测 DHT11 使用扩展板左侧 `IO10` 行的 `S` 信号针。其他小车接线前请核对引脚是否空闲。

| 设备 | 端口 |
| --- | --- |
| TC1508 电机驱动左前、左后 | GPIO12、GPIO13 |
| TC1508 电机驱动右前、右后 | GPIO14、GPIO21 |
| SSD1306 128×64 OLED | SDA GPIO41、SCL GPIO42，I2C 地址 0x3C |
| BOOT 按键 | GPIO0，低电平有效 |
| DHT11 三脚模块 | DATA GPIO10，GND 共地，VCC 按模块规格接入适合的供电 |
| 主板 RGB LED（WS2812） | GPIO48，阈值报警时红色闪烁 |

DHT11 模块的三个针脚按模块丝印 VCC、DATA、GND 识别，断电后接线。DATA 必须是 3.3 V 安全逻辑电平。如果模块需要 5 V 供电，要检查 DATA 上拉电压并使用适当的电平转换，禁止直接向 ESP32-S3 GPIO 输入 5 V。传感器和主控应共地，DATA 需有适当上拉。OLED 如果显示倒置，可改 `kOledRotate180`。

现有 MAX98357 和扬声器可作为后续语音/提示音扩展；本版本使用板载 RGB LED 和 OLED 进行阈值报警，无需接音频模块。固件本身无需 Wi-Fi。

## 巡检操作

| BOOT 操作 | 功能 |
| --- | --- |
| 短按 | 待命或完成时循环选择 SLOW、NORMAL、FAST 三档 |
| 双击（两次短按之间约 350 ms 以内） | 启动一轮巡检，共 3 点 |
| 运行时长按约 800 ms | 急停，回待命 |
| 完成后双击 | 清空上一轮记录，启动新一轮 |

三档初始速度分别为 60%、70%、80%，各点基础停留分别为 8 s、6 s、4 s。
小车启动后依次前进到 P1、P2、P3，在每个点停车。倒计时进入最后一秒时显示剩余 1 s，超时则自动进入下一个点。OLED 第一行显示档位与 READY/MOVING/STAY/DONE 状态，第二行显示点位、进度与剩余秒数。停留时展示温度（C）及相对湿度（%RH），完成时显示温湿度最低值、平均值、最高值及有效采样点数。

DHT11 每隔至少 2.2 s 采样一次，校验和错误或超时会通过 OLED 及串口提示并在停留期间重试。每个点最后一个有效样本参加统计，未得到有效数据的点不会被伪造为 0。报警初值为温度大于 30 ℃或湿度大于 70%RH，OLED 显示 ALERT，板载 RGB LED 闪红；恢复正常后清除。

## 模块划分

| 文件 | 主要职责 |
| --- | --- |
| `main/config.hpp` | 引脚、档位、点位表、标定时间、阈值 |
| `main/hardware.hpp/.cpp` | Key、Motion、Dht11、Display、Alarm |
| `main/inspection.hpp/.cpp` | Timer、EnvSample、Stats、InspectionTask，走停状态机 |
| `main/main.cpp` | 初始化设备，循环扫描按键并推进任务 |

通过系统单调时钟计时，主循环按 10 ms 节奏运行。每次巡检点的行驶与停留时间均由 Timer 判断，无整段延时。DHT11 读取只在停车期间进行，使用有界时序等待。

## 交给实车调试的同学

- 首次烧录先架空车轮，核对 OLED 和按键响应，确认双轮前进方向一致，必要时修改 `kReverseLeft` / `kReverseRight`。
- 使用 `build-bench` 调试传感器及 OLED。小车仍按走停时间演练，行驶阶段的 OLED 标示 `SIM MOVE`。
- 在平整场地测量不同速度档的直行距离，至少测三次取平均。把实际行驶时间写入 `kPoints` 的三档参数。当前时间为试车初值，尚未完成物理标定。
- 检查 DHT11 数据有效后，对传感器轻轻哈气观察湿度变化；在合适的测试阈值下验证 LED 报警，恢复正常后观察报警取消。
- 完整走一轮，记录每点温湿度、完成数和有效样本数，中途长按 BOOT 验证停车。串口日志包含每段时长、到点、采样、报警和统计结果，可用于排查问题。
- 固件在每次出发前及运行中的画面刷新时检查 OLED 通信。发现故障后停车，断电检查接线后复位。地面测试需远离台阶、人员和障碍物。
- GPIO、方向、行驶标定及传感器读数均以实车测试为准。

## 小组协作

从主分支或最新已评审的分支创建自己的任务分支。调整参数、修复问题后编译，再通过 Pull Request 合并，避免多人同时覆盖同一文件。分工和实测数据由各小组成员补充。

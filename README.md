# JL 智能环境巡检车

云衍无人小车挑战赛题目三。工程使用 ESP32-S3、ESP-IDF 和 C++。当前版本验证工具链和程序入口，启动时会输出 `Smart inspection car firmware ready.`。

## 获取与编译

从 GitHub 克隆工程后，在 ESP-IDF 终端进入 `JL` 目录。当前验证使用 ESP-IDF 5.5.4，工程默认目标为 `esp32s3`。

```powershell
git clone https://github.com/basstrank/JL.git
cd JL
idf.py build
```

连接实车后，把 `COMx` 换成设备管理器显示的串口，可烧录并查看启动日志。

```powershell
idf.py -p COMx flash monitor
```

## 小组分工

| 模块 | 建议分支 | 首项任务 |
| --- | --- | --- |
| 电机与行驶 | `feature/motor` | 核对电机驱动型号和引脚，验证前进与停车 |
| 按键与巡检流程 | `feature/patrol` | 约定到站、停车和急停接口，实现三档停留与巡检状态机 |
| OLED 显示 | `feature/oled` | 核对 I2C 引脚，显示站点和倒计时 |
| 温湿度采集 | `feature/dht11` | 确认 DHT11 到位后，验证到站采样 |
| 整车测试 | `feature/integration` | 记录单站、全程和急停的验收结果 |

从 `main` 新建任务分支，编译通过后发起 Pull Request。先联调单站停车和倒计时，再验证多站巡检。GPIO、停靠参数和串口号以各组员手上的实车为准。

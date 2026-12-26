# STM32 智能避障小车

共同起点为 [V2.3 转后扫描与沿板纠偏](Car/README.md)。本版已通过 Keil 编译，全程实车验收待完成。

- 用 Keil µVision 和 Arm Compiler 5 打开 [主工程](Car/V02_Follow.uvprojx)，执行 Rebuild。芯片为 STM32F103C8T6，下载和调试使用 J-Link SWD。
- 烧录前先导出要保留的 Flash 日志。使用 Car/ReadCar.cmd 时核对本机 JLink.exe 路径，安装 Python 3。复位约 3 秒后小车会起步，首次测试请架空车轮。
- [接线](Docs/硬件接线.md) · [期末要求](Docs/期末考试要求.md) · [历史实测](Docs/小车实测经验.md) · [合作规范](AGENTS.md)
- Tests 下有转弯与贴墙标定工程。浏览器打开 Tools/route.html 查看路线，场地坐标为估算值。

每人使用自己的 dev/用户名 分支。基于同学的提交试改时，按合作规范另建工作树，原目录保留。

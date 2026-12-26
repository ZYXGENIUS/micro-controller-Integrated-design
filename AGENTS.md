# 合作规范

两人可各自用 AI 开发完整方案。人工和 AI 操作均遵守以下约定。

## Agent 开发指南

- 开始时阅读当前工作树的 [项目说明](README.md) 和 [固件说明](Car/README.md)。目标是让 STM32F103C8T6 小车按 [期末要求](Docs/期末考试要求.md) 避障并到达终点。
- 默认修改当前工作树的 `Car/`，用 Keil µVision 打开同一目录的 `V02_Follow.uvprojx`。专项测试使用 `Tests/`。不要跨工作树修改源码或使用另一份工程的固件。
- 修改前核对 [硬件接线](Docs/硬件接线.md) 和 `Car/config.h`。调参时记录原值、新值和预期效果，尽量每次只改一组相关参数。
- 修改固件后用 Keil Rebuild，报告分支、改动、编译结果和待实测项。无法编译时说明原因。烧录前先保存需要的 Flash 日志，注意复位后小车会自动起步。
- 收到“基于同学版本微调”时，按下文新建试验工作树，报告路径、分支和来源提交。仅比较版本时使用 git fetch 和 git diff，保留当前工作区。

## 日常开发

- 开始前运行 git status -sb 和 git worktree list，确认目录与分支。保留未提交修改。
- main 保存共同起点和双方认可的稳定版。每人主工作树使用 dev/自己的GitHub用户名。仓库所有者使用 dev/ZYXGENIUS。
- 同学首次克隆后从 origin/main 创建个人分支，例如 git switch -c dev/alice origin/main，再执行 git push -u origin HEAD。已有远端个人分支时用 git switch --track origin/dev/alice。
- 每次试车前提交可复现的代码，试车后记录提交号、参数、现象和下一步。区分已编译、已实测和已跑完全程。只提交相关文件，执行 git push 分享进度。
- 不改写他人分支，不强推。双方确认实测结果后通过 Pull Request 合入 main。

## 基于同学的版本微调

在主工作树执行以下命令。示例中 alice 为同学，ZYXGENIUS 为自己。交换角色时替换用户名，每次试验使用新的分支名和目录名。

~~~sh
git fetch origin
git log -1 --oneline origin/dev/alice
git worktree add --no-track -b trial/ZYXGENIUS/alice-01 ../car-alice-01 origin/dev/alice
cd ../car-alice-01
git status -sb
~~~

在新目录打开 AI 和 Car/V02_Follow.uvprojx。修改、编译、提交后用 git push -u origin HEAD 发布试验分支。工作树固定从拉取时的提交开始，同学后续推送不会自动改变它。

保留改进时回到自己的主工作树，确认工作区干净。需要完整方案时合并试验分支，只取个别修改时用 git cherry-pick 加提交号并检查依赖。再次编译和实测。试验结束后确认提交已保存，从主目录执行 git worktree remove ../car-alice-01，遇到未提交修改先停下。

## 固件约定

实车调参前阅读 Docs/小车实测经验.md。核对 STM32F103C8T6、启动文件、存储配置、引脚和定时器通道。下载和调试使用 J-Link SWD。变更接线时同步更新文档。不要提交编译产物、个人界面设置或原始 Flash 转储。

# 项目编码与 GitHub 同步约定

用户已要求：每次编码先同步 GitHub 最新代码，在此基础上修改；完成后提交并推送。该约定适用于本仓库后续编码任务。

1. 开始修改前检查当前分支、远端、工作区和暂存区。先执行 `git fetch origin --prune`，再把当前目标分支同步到其远端最新版本；可快进时使用 `git merge --ff-only` 或 `git pull --ff-only`。
2. 保留已有未提交改动。必要时备份、暂存或使用独立工作树；不要直接覆盖他人的改动。遇到远端目录调整或并行修改时，先整合再编码，不用旧文件覆盖新功能。
3. 完成本次修改后，运行相关构建、测试及 `git diff --check`。只暂存本次任务的源码、必要配置、文档和测试；不提交临时日志、缓存、凭据、本机构建产物或未要求公开的数据。
4. 检查暂存差异后创建说明明确的 commit，并推送当前目标分支至对应 GitHub 远端。提交、推送已有用户授权，不重复要求确认；有实际权限或分支保护限制时如实说明。
5. 推送前若远端有新提交，先合并或变基本次尚未发布的提交，复核受影响部分再推送。禁止为了绕过冲突使用强制推送、删除远端提交或破坏性重置。
6. 推送后核对远端提交哈希，向用户提供提交链接以及验证结果。若构建、测试或推送失败，不报告为成功。

## 当前 Fork 协作方式

- `origin`：`https://github.com/yongfeng200/Ultrasound-Intelligent-Watch.git`，用于同步原项目。
- `fork`：`https://github.com/GuoYukunz/Ultrasound-Intelligent-Watch.git`，当前账号可写的 Fork。
- 当前账号未获原仓库直接写入权限；用户已选择将修复推送到 Fork，再向原仓库 `main` 提交 PR。
- 后续编码同时检查 `origin/main` 与当前分支的远端更新，整合原项目新提交后再修改；验证完成推送 Fork 的任务分支，并创建或更新对应 PR。

## 修复版入口与验证

- 独立修复工程：`firmware/sonar_tof_fix`，入口 `target/main.c`。
- 原完整开发包内的 26、27 号工程有各自用途；不要把独立修复版直接覆盖到它们上面。
- 板端构建：`./tools/build_tof_fix.ps1 -Toolchain '<工具链目录>/bin'`。
- 计算回归：`gcc -std=c99 -O2 -Wall -Wextra -Werror -I firmware/sonar_tof_fix/UserInc tests/sonar_math_test.c firmware/sonar_tof_fix/UserSrc/SonarFrameMath.c -o tests/sonar_math_test.exe`，然后运行该程序。
- 日志回归：`python -m unittest discover -s tests -p 'test_*.py'`。
- 上位机：构建 `WaterFlowDemo/WaterFlowDemo.csproj` 到 `TofFix` 配置，运行生成的程序并传入 `--selftest`。

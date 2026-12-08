# 逆流飞行时间：软件修复版与上板验收

版本：`26-tof-fix1-20261207`。基于 GitHub `main` 的 `3b1cc1576f4eb607acfecdfc72134da20c9e19ce`，修改工程为 `firmware/sonar_tof_fix`，入口仍是 `target/main.c`。

2026-12-08 提交时已同步远端 `445da61`。该更新加入完整开发包，重构了 26 号工程并加入 27 号诊断工程。为保留这些更新，本修复版作为 `firmware/sonar_tof_fix` 独立工程提交，沿用此前 26 号修复实现；完整开发包内的 26、27 号源码不作覆盖。上位机修复合并到最新 `WaterFlowDemo`，保留 SONAR27 解析。

本版是软件修复与诊断版本；仿真数据不作为实测结果。

## 修正内容

1. **结果读取时序**：结果中断只清中断位。主循环先把 F/B 的 12 个结果和各 3 个状态字复制到 RAM，再写 ResRead 释放硬件结果。完整性、错误路径都释放，防止巡航卡住。所有后续诊断均使用同一份快照。
2. **计算一致性**：两个方向各用自己的后校准值；起始时刻按有符号 15.17 处理；整数换算为 ps，各扣起始时刻，固定取索引 3–8 的 6 个 hit 求平均。`dtof = mean_b - mean_f`。不再使用原先“共享校准、除以 8、乘 4/3、差大则退回 hit0”的混合路径。
3. **周期歧义处理**：取消固定 2000000 ps 零点和减去 964000 ps 的修饰。逐 hit 的间隔和线性残差检查可识别丢周期/局部错位；整组跳变使用时间连续性检查。锁定后任一方向均值变化超过 300000 ps，则置位 BRANCH，停止进入有效测量流，原始值仍全部输出，不会连续拒绝几次后自动接受新的周期分支。
4. **上位机**：按序号去重，相同数值的新序号保留；启动标识重置序号；v2 校验 `Tr−Tf=DTOF`；无序号的 F/B 必须在同一行；串口半行必须等到终止符；断开清缓冲。旧 v1 仍兼容，不强制其原本不一致的 DTOF 恒等式。

连续 3 组通过一致性检查仅表示相对稳定，不能证明选中了正确首波。整组从启动时就偏一个周期，仍可能通过。300 ns 步进门限、700–1300 ns hit 间隔范围是诊断设置，不是物理定律；快速真实流量变化也可能触发 BRANCH。此版本不自动猜测应该加减几个周期。

为专门验证问题 1，本版默认关闭周期测温和板端流量换算，避免测温重启清除周期状态；温补、LSE、管内径问题没有在本任务中解决。中间 6 点均值不能直接沿用 hit0 的绝对时间/零点标定。上位机的流量显示仍属于其原有参数公式演示，不能用于证明精度。

## 文件与编译

- 板端二进制：`firmware/sonar_tof_fix/build/TofFix/sonar_tof_fix.bin`
- 板端源码：同工程的 `UserSrc/UserMeasure.c`、`UserSrc/SonarFrameMath.c`、`UserInc/SonarConfig.h`、`target/ls1d_std_Interrupt.c` 和 `target/main.c`。
- 上位机：`WaterFlowDemo/bin/TofFix/WaterFlowDemo.exe`。
- 命令行编译：在仓库根目录执行 `./tools/build_tof_fix.ps1 -Toolchain '<工具链目录>\bin'`。也可打开 `firmware/sonar_tof_fix/sonar_tof_fix.code-workspace`，在 EIDE 中配置工具链后构建；其 Debug 产物为 `build/Debug/sonar_tof_fix.bin`。命令行输出单独放在 TofFix，不覆盖旧 Debug 产物。
- 上位机测试：`WaterFlowDemo.exe --selftest`，结果在同目录 `selftest.log`。
- EIDE 的烧录脚本需先设置 `SONAR_OPENOCD_BIN` 环境变量，指向同时包含 `openocd.exe`、`la-link.cfg`、`ls1d100.cfg` 的目录，再启动 VS Code；构建命令本身不会烧录。
- 计算回归：`gcc -std=c99 -O2 -Wall -Wextra -Werror -I firmware/sonar_tof_fix/UserInc tests/sonar_math_test.c firmware/sonar_tof_fix/UserSrc/SonarFrameMath.c -o tests/sonar_math_test.exe`，然后运行该 exe。
- 日志工具测试：`python -m unittest discover -s tests -p 'test_*.py'`。测试中的数据均为合成输入，不是开发板实测。

老厂商代码仍有既存编译警告，保留在 `build_tof_fix.log`；新计算模块以 `-Wall -Wextra -Werror` 单独测试。编译通过不等于上板通过。

## 串口协议

115200，8N1。先开始保存原始文本，再复位。启动行给出固件、阈值、门控、32 脉冲、12 hit、两端各去 3 点。

```text
SONAR_BOOT,版本,threshold=780,gate=54-84,pulses=32,hits=12,trim=3
SONAR_TOF,seq,mean_f_ps,mean_b_ps,start_f_ps,start_b_ps,dtof_ps,mean_end_f_ps,mean_end_b_ps,dtof_end_ps,flags
SONAR_HIT,seq,F或B,index,raw_hex,tdc_signed_15_17,end_ps,start_ps,tof_ps,cal_hex,ptr_hex
SONAR_DATA,seq,dtof_ps,mean_f_ps,mean_b_ps
SONAR_FILTER,seq,raw_dtof_ps,median_dtof_ps,valid
SONAR_REJECT,seq,PTR或CAL_RAW或CAL,诊断字段…
```

每个可换算序号一条 TOF 和 F/B 各 12 条 HIT；只有 flags=0 才发 DATA。序号包含被拒帧，跳号不代表漏传，需结合 REJECT 判断。`FILTER` 的中值不可用来判断原始周跳消失；`SIG` 的 pp 已改为扣除等间隔趋势后的残差极差，SQ 只作 0/100 结构检查，不是回波幅度或绝对正确率。脉宽模式关闭，wf/wb=0。

flags 是按位组合：

| 位值 | 含义 | 处理 |
|---|---|---|
| 1 | 启动稳定性观察 | 继续采集原始数据 |
| 2 / 4 | F / B hit 间隔或残差异常 | 检查对应 12 点，拒绝有效输出 |
| 8 | 整组时间变化存在周期歧义 | 保留原始数据；检查原因后手动复位重新观察 |
| 16 | 起始时刻或 TOF 越界 | 不解释本行占位均值；检查原始数据和校准 |

## 上板验收顺序

1. 在可停测的板子上测试此 BIN；备份当前要继续使用的程序。此任务没有执行烧录。先保持原门控 **54–84 µs**、阈值 **780**、32 脉冲、12 hit 不变。
2. 满管、排气、静水至少收集 **100 个有完整 TOF/HIT 的序号**；再在稳定流水下采同样长度。异常和拒帧都保留，不能只导出 DATA 或只看上位机平滑曲线。
3. 运行 `python tools/analyze_tof_log.py 原始串口.txt --out audit.json`。先看 `audit_errors` 是否为空，核对中间 6 点均值以及两个恒等式：`dtof=mean_b−mean_f`、`dtof_end−dtof=start_b−start_f`。报告同时给出硬件拒帧、flags、未折叠的时差标准差和逆流周期跳变候选。964000 ps 仅用于候选识别。
4. 若剩余 B 方向整组跳变，但每组内部 12 点间隔稳定，优先检查首波选取；若只有部分 hit 错位或缺 hit，检查回波质量和门控。校准异常应先处理，不能直接判成首波问题。
5. **阈值尚无经验证的最佳值。** 在 `SonarConfig.h` 中一次只改阈值，保持同一管段、水温、流况和门控，每档至少采 100 组；依据完整帧率、B 分支变化及逐 hit 分布选稳定区间，再用另一批数据复测。门控调整另做一轮，只能依据实测首波到达范围和波列位置设边界，不能为了让曲线平稳截掉某个周期。不得将筛掉大量帧后的平稳当作改善。
6. 软件验收：所有完整、范围正常的帧恒等式成立；异常帧不进入 DATA；不重序号、不混方向。物理验收：在声明的测试工况、阈值和门控下，原始 B 数据的整周期分支变化确实消失或减少，且完整帧率没有靠丢弃数据换来。绝对首波和流量准确度仍需波形/实流对照验证。

现有 11 月 14 日、11 月 28 日的两份测量表没有逐 hit、校准和起始时刻字段，不能用本版重新算出可信的“改善后实测数据”。需要以上新原始日志才能完成物理效果验收。

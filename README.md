# Ultrasound-Intelligent-Watch
超声波智能水表，最终希望投入市场

**读取绿板串口**　[JP11 独立单向转发固件与操作指南](firmware/jp11_bridge/README.md)适用于黑色 LS1D100 超龙开发板。黑板从 UART1 接收绿板字节，经 UART0 和板载 CH340N 发往电脑。烧录会替换黑板当前运行的程序，先保留恢复镜像。

逆流飞行时间软件修复版位于 [`firmware/sonar_tof_fix`](firmware/sonar_tof_fix)，构建与诊断说明见 [README_TOF_FIX.md](README_TOF_FIX.md)。该工程独立于完整开发包中的 26、27 号例程。

using System;
using System.Globalization;
using System.IO;
using System.Text;

namespace WaterFlowDemo
{
    /// <summary>
    /// 无硬件自检：验证串口行解析、去重、公式和整段样例日志。
    /// 运行 WaterFlowDemo.exe --selftest，结果写入 selftest.log，退出码 0 表示全部通过。
    /// </summary>
    public static class SelfTest
    {
        private static int _pass;
        private static int _fail;
        private static StringBuilder _log;

        public static int Run()
        {
            _pass = 0;
            _fail = 0;
            _log = new StringBuilder();
            _log.AppendLine("WaterFlowDemo 自检  " + DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss", CultureInfo.InvariantCulture));
            _log.AppendLine("------------------------------------------------------------");

            ParserTests();
            MeterTests();
            AcquisitionRegressionTests();
            MathTests();
            TemperatureTests();
            SampleSequenceTest();

            _log.AppendLine("------------------------------------------------------------");
            _log.AppendLine(string.Format(CultureInfo.InvariantCulture, "结果：{0} 通过 / {1} 失败", _pass, _fail));

            try
            {
                File.WriteAllText(Path.Combine(AppContext.BaseDirectory, "selftest.log"), _log.ToString(), new UTF8Encoding(false));
            }
            catch (Exception)
            {
            }
            return _fail == 0 ? 0 : 1;
        }

        private static void Check(string name, bool passed)
        {
            if (passed)
            {
                _pass++;
                _log.AppendLine("[PASS] " + name);
            }
            else
            {
                _fail++;
                _log.AppendLine("[FAIL] " + name);
            }
        }

        private static void ParserTests()
        {
            SonarLineParser parser = new SonarLineParser();
            SonarFrame frame;

            SonarParseResult result = parser.TryParse("SONAR_DATA,805, 864087, 68508424, 69668912", out frame);
            Check("SONAR_DATA：逗号后带空格也能解析",
                result == SonarParseResult.Frame && frame.Sequence == 805
                && frame.ForwardPs == 68508424 && frame.BackwardPs == 69668912);

            result = parser.TryParse("[10:44:08.384]收←◆SONAR_DATA,807, -625632, 69532240, 68690552", out frame);
            Check("SSCOM 时间戳前缀被剥离",
                result == SonarParseResult.Frame && frame.Sequence == 807 && frame.BackwardPs == 68690552);

            SonarLineParser legacy = new SonarLineParser();
            result = legacy.TryParse("DTOF=906061 , Mtime = 864087", out frame);
            Check("只有 DTOF 行时不急于出帧", result == SonarParseResult.None);
            result = legacy.TryParse("tof_f =68508424 , tof_b =69668912", out frame);
            Check("旧格式 tof_f/tof_b 回退解析",
                result == SonarParseResult.Frame && frame.ForwardPs == 68508424 && frame.BackwardPs == 69668912);

            SonarLineParser dedupe = new SonarLineParser();
            dedupe.TryParse("SONAR_DATA,1, 100, 1000000, 1001000", out frame);
            result = dedupe.TryParse("tof_f =1000000 , tof_b =1001000", out frame);
            Check("同一帧两种格式只计一次", result == SonarParseResult.Duplicate || result == SonarParseResult.None);

            result = new SonarLineParser().TryParse("SONAR_DATA,2,0,0,0", out frame);
            Check("全 0 数据判为无效", result == SonarParseResult.Invalid);

            SonarLineParser diagnostic = new SonarLineParser();
            result = diagnostic.TryParse("[12:00:00]SONAR27_CALC,200,73200000,74300000,4294844211,4294844266,1100000,136000,964000", out frame);
            Check("SONAR27_CALC 诊断行解析且保留相位字段",
                result == SonarParseResult.Frame && frame.IsDiagnostic && frame.Sequence == 200
                && frame.ForwardPs == 73200000 && frame.BackwardPs == 74300000
                && frame.RawDtofPs == 1100000 && frame.PhaseDtofPs == 136000
                && frame.CyclePs == 964000 && frame.DiagnosticUsesAbsoluteTime
                && frame.StartForwardPs == -123085 && frame.StartBackwardPs == -123030);
            result = diagnostic.TryParse("SONAR27_CALC,200,73200000,74300000,4294844211,4294844266,1100000,136000,964000", out frame);
            Check("重复诊断帧按序号去重", result == SonarParseResult.Duplicate);
            result = new SonarLineParser().TryParse("SONAR27_CALC,201,73200000,74300000,1,2,1100000,136000,0", out frame);
            Check("诊断周期为零时拒绝帧", result == SonarParseResult.Invalid);

            SonarLineParser hitParser = new SonarLineParser();
            string[] sample = new string[]
            {
                "SONAR27,320,F,3,74714193,74519178,71067024,4294719326,71314992,7975798,50531340",
                "SONAR27,320,F,4,75895918,75572439,72071496,4294719326,72319464,7975798,50531340",
                "SONAR27,320,F,5,76944507,76620224,73070736,4294719326,73318712,7975798,50531340",
                "SONAR27,320,F,6,77993117,77666731,74068760,4294719326,74316736,7975798,50531340",
                "SONAR27,320,F,7,79041706,78714516,75068008,4294719326,75315976,7975798,50531340",
                "SONAR27,320,F,8,79957065,79762545,76067488,4294719326,76315464,7975798,50531340",
                "SONAR27,320,B,3,74978239,74665584,71206648,4294719326,71454624,7975798,50531340",
                "SONAR27,320,B,4,76026762,75717385,72209728,4294719326,72457696,7975798,50531340",
                "SONAR27,320,B,5,77075295,76768578,73212216,4294719326,73460192,7975798,50531340",
                "SONAR27,320,B,6,78123942,77812833,74208096,4294719326,74456072,7975798,50531340",
                "SONAR27,320,B,7,79172640,78853986,75201016,4294719326,75448992,7975798,50531340",
                "SONAR27,320,B,8,80221138,79907308,76205552,4294719326,76453512,7975798,50531340"
            };
            for (int i = 0; i < sample.Length - 1; i++) result = hitParser.TryParse(sample[i], out frame);
            result = hitParser.TryParse(sample[sample.Length - 1], out frame);
            Check("SONAR27 hit 3–8 双向齐备后自动计算帧且读取正确的起点列",
                result == SonarParseResult.Frame && frame.IsDiagnostic && frame.Sequence == 320
                && frame.ForwardPs == 73816890 && frame.BackwardPs == 73955181
                && frame.StartForwardPs == -247970 && frame.StartBackwardPs == -247970
                && frame.RawDtofPs == 138291 && frame.PhaseDtofPs == 138291);
            result = hitParser.TryParse("SONAR27,320,B,9,0,0,0,-247970,77000000,1,50531340", out frame);
            Check("从 hit 重建后，余下 hit 不再出帧", result == SonarParseResult.Duplicate && frame == null);

            const string calc = "SONAR27_CALC,320,73816890,73955181,-247970,-100000,138291,138291,964000,73568920,73855181,286261";
            result = hitParser.TryParse(calc, out frame);
            Check("已按 hit 重建的序号不被迟到的 CALC 重复计数", result == SonarParseResult.Duplicate);
            SonarLineParser calcFirst = new SonarLineParser();
            result = calcFirst.TryParse(calc, out frame);
            Check("新诊断帧的两个时差口径分开，允许负起始偏移",
                result == SonarParseResult.Frame && !frame.DiagnosticUsesAbsoluteTime
                && frame.RawDtofPs == 138291 && frame.StartForwardPs == -247970
                && frame.AbsoluteBackwardPs - frame.AbsoluteForwardPs == 286261);
            int extraFrames = 0;
            foreach (string hitLine in sample)
                if (calcFirst.TryParse(hitLine, out frame) == SonarParseResult.Frame) extraFrames++;
            Check("先到 CALC 后，同序号的逐 hit 都不会覆盖诊断帧", extraFrames == 0);
            result = calcFirst.TryParse("[12:00:00]SONAR27_BOOT", out frame);
            result = calcFirst.TryParse(calc.Replace(",320,", ",1,"), out frame);
            Check("板子重启后接受重新从 1 开始的序号", result == SonarParseResult.Frame && frame.Sequence == 1);
            result = calcFirst.TryParse("SONAR27_ERR,2,PTR,resptr=0x8103000c", out frame);
            Check("SONAR27 错误行不会混入飞行时间帧", result == SonarParseResult.None);
            result = new SonarLineParser().TryParse(calc.Replace(",286261", ",138291"), out frame);
            Check("拒绝两个时差口径不一致的 CALC 行", result == SonarParseResult.Invalid);
            result = new SonarLineParser().TryParse("SONAR27,321,B,3,0,0,0,-100000,-1,1,50531340", out frame);
            Check("无效的中间 hit 不参与重建", result == SonarParseResult.Invalid);
            result = new SonarLineParser().TryParse("SONAR27,321,B,2,0,0,0,-100000,-1,1,50531340", out frame);
            Check("无效的边缘 hit 正常丢弃", result == SonarParseResult.None);

            result = new SonarLineParser().TryParse("PTR=8103000c T0=1 hitF=12 hitB=0 stF=3 stB=129", out frame);
            Check("调试噪声行被忽略", result == SonarParseResult.None);
        }

        private static void MeterTests()
        {
            int mv;
            Check("METER_READY 中的 vbat_mv 可读取",
                MeterLineParser.TryReadVbatMv(
                    "METER_READY,vbat_mv=3720,period_min=60,log_cap=4095,log_count=12,log_next=12,log_ready=1",
                    out mv) && mv == 3720);
            Check("METER_LOG 中的 vbat_mv 可读取",
                MeterLineParser.TryReadVbatMv(
                    "METER_LOG,2026-12-15 16:00,total_ml=1234,vbat_mv=3650,temp_x10=251", out mv)
                && mv == 3650);
            Check("运行中周期 METER_VBAT 行可读取",
                MeterLineParser.TryReadVbatMv("METER_VBAT,vbat_mv=3700", out mv) && mv == 3700);
            Check("ADC 上电扫描行不当作电池电压",
                !MeterLineParser.TryReadVbatMv("METER_VBAT,ADC1,raw=2345,adc_mv=1888", out mv));
            Check("非 METER 行不误报电压",
                !MeterLineParser.TryReadVbatMv("SONAR_DATA,1,100000,60000000,60100000", out mv));
        }

        private static void AcquisitionRegressionTests()
        {
            SonarLineParser p = new SonarLineParser();
            SonarFrame f;
            p.TryParse("SONAR_DATA,1,100000,60000000,60100000", out f);
            Check("相同数值的新序号保留",
                p.TryParse("SONAR_DATA,2,100000,60000000,60100000", out f) == SonarParseResult.Frame);
            Check("重复序号即使数值变化也不重复计数",
                p.TryParse("SONAR_DATA,2,1064000,60000000,61064000", out f) == SonarParseResult.Duplicate);
            Check("迟到旧序号不重放",
                p.TryParse("SONAR_DATA,1,100000,60000000,60100000", out f) == SonarParseResult.Duplicate);
            p.TryParse("SONAR_READY,baud=115200,format=SONAR,v2", out f);
            Check("复位后序号允许重新从1开始",
                p.TryParse("SONAR_DATA,1,100000,60000000,60100000", out f) == SonarParseResult.Frame);
            Check("v2必须满足Tr-Tf等于DTOF",
                p.TryParse("SONAR_DATA,2,100000,60000000,6010000", out f) == SonarParseResult.Invalid);
            Check("额外字段或粘包拒绝",
                p.TryParse("SONAR_DATA,2,100000,60000000,60100000,garbage", out f) == SonarParseResult.Invalid);
            p = new SonarLineParser();
            Check("无序号的单独F行不缓存", p.TryParse("tof_f=60000000", out f) == SonarParseResult.Invalid);
            Check("后到B行不能拼接旧F", p.TryParse("tof_b=61000000", out f) == SonarParseResult.Invalid);
            Check("损坏F字段不能借用B字段的等号",
                p.TryParse("tof_f BAD,tof_b=60100000", out f) == SonarParseResult.Invalid);
            Check("同一行B在前也正确解析",
                p.TryParse("tof_b=60100000,tof_f=60000000", out f) == SonarParseResult.Frame && f.ForwardPs == 60000000);
            p.TryParse("SONAR_BOOT,26-tof-fix1", out f);
            Check("启动标识后不回退旧格式", p.TryParse("tof_f=60000000,tof_b=60100000", out f) == SonarParseResult.None);
            using (SerialLink serial = new SerialLink())
            {
                int lines = 0;
                string line = null;
                serial.LineReceived += delegate(string value) { lines++; line = value; };
                serial.Append("SONAR_DATA,1,100000,60000000,601");
                Check("末字段不完整时不发出帧", lines == 0);
                serial.Append("00000\r");
                serial.Append("\n");
                Check("分块串口数据在终止符处完整发出一次",
                    lines == 1 && line == "SONAR_DATA,1,100000,60000000,60100000");
                serial.Append("SONAR_DATA,2,100000,60000000,60");
                serial.Close();
                serial.Append("SONAR_DATA,3,100000,60000000,60100000\n");
                Check("断开时清除半行缓冲", lines == 2 && line.StartsWith("SONAR_DATA,3,"));
            }
        }

        private static void MathTests()
        {
            double velocity = FlowMath.VelocityMs(27.001, 27.053, 40, 45, 0, 0);
            Check(string.Format(CultureInfo.InvariantCulture, "demo 示例 Tf=27.001/Tr=27.053/L=40/θ=45 → {0:0.000000} m/s", velocity),
                Math.Abs(velocity - 2.0135) < 0.001);

            double zeroed = FlowMath.VelocityMs(27.001, 27.053, 40, 45, 52.0, 0);
            Check("扣掉 52ns 零点后流速为 0", Math.Abs(zeroed) < 1e-6);

            double reversed = FlowMath.VelocityMs(27.053, 27.001, 40, 45, 0, 0);
            Check("逆流时流速为负", reversed < -2.0);

            double soundSpeed = FlowMath.SoundSpeedMs(40, 27.026, 27.026, 0);
            Check(string.Format(CultureInfo.InvariantCulture, "等效声速 {0:0.0} m/s ≈ 1480", soundSpeed),
                Math.Abs(soundSpeed - 1480.0) < 2.0);

            double withDelay = FlowMath.VelocityMs(68.601120, 68.727616, 62, 45, 0, 27.5);
            Check(string.Format(CultureInfo.InvariantCulture, "扣除 d=27.5µs 后流速 {0:0.000} m/s", withDelay),
                Math.Abs(withDelay - 3.273) < 0.02);

            double cWithDelay = FlowMath.SoundSpeedMs(62, 68.601120, 68.727616, 27.5);
            Check(string.Format(CultureInfo.InvariantCulture, "扣除 d 后实测声速 {0:0.0} m/s", cWithDelay),
                Math.Abs(cWithDelay - 1506.2) < 1.0);

            double q15 = FlowMath.FlowM3h(3.286, 15);
            Check(string.Format(CultureInfo.InvariantCulture, "DN15 流量 {0:0.000} m³/h", q15),
                Math.Abs(q15 - 2.090) < 0.01);

            double q12 = FlowMath.FlowM3h(3.286, 12);
            Check(string.Format(CultureInfo.InvariantCulture, "DN12 流量 {0:0.000} m³/h", q12),
                Math.Abs(q12 - 1.338) < 0.01);

            double q194 = FlowMath.FlowM3h(3.286, 19.4);
            Check(string.Format(CultureInfo.InvariantCulture, "DN19.4 流量 {0:0.000} m³/h", q194),
                Math.Abs(q194 - 3.497) < 0.01);

            bool threw = false;
            try
            {
                FlowMath.VelocityMs(0, 27.053, 40, 45, 0, 0);
            }
            catch (ArgumentException)
            {
                threw = true;
            }
            Check("时间为 0 时抛出参数异常", threw);

            threw = false;
            try
            {
                FlowMath.VelocityMs(27.001, 27.053, 40, 90, 0, 0);
            }
            catch (ArgumentException)
            {
                threw = true;
            }
            Check("夹角 90° 被拒绝", threw);
        }

        private static void TemperatureTests()
        {
            TemperatureParser parser = new TemperatureParser();
            TemperatureReading reading;

            bool ok = parser.TryParse("TEMP,stsF=1204,resF=8000,stsB=1205,resB=8002", out reading);
            Check("TEMP 旧格式回退（resF）",
                ok && reading.HasRaw && reading.Raw == 8000 && !reading.HasValue);

            ok = new TemperatureParser().TryParse("TEMPC,raw=73532188,uncalibrated", out reading);
            Check("TEMPC 原始值行",
                ok && reading.HasRaw && reading.Raw == 73532188 && !reading.HasValue);

            ok = new TemperatureParser().TryParse("TEMPC,raw=73532188,t=33.6", out reading);
            Check("TEMPC 带固件温度",
                ok && reading.HasRaw && reading.HasValue && Math.Abs(reading.ValueC - 33.6) < 1e-9);

            ok = new TemperatureParser().TryParse("TEMP,port=0,dir=0,ld=0,ul=0,stsF=2118,stsB=2119,resF=2124,resB=73534307", out reading);
            Check("TEMP 新格式取 resB−stsB",
                ok && reading.HasRaw && reading.Raw == 73532188);

            ok = new TemperatureParser().TryParse("TEMP,25.3", out reading);
            Check("TEMP,25.3 直接温度", ok && reading.HasValue && Math.Abs(reading.ValueC - 25.3) < 1e-9);

            ok = new TemperatureParser().TryParse("TEMP_C=26.1", out reading);
            Check("TEMP_C=26.1 直接温度", ok && reading.HasValue && Math.Abs(reading.ValueC - 26.1) < 1e-9);

            ok = new TemperatureParser().TryParse("TEMP,timeout", out reading);
            Check("TEMP,timeout 识别", ok && reading.Timeout);

            ok = new TemperatureParser().TryParse("TEMPCODE,v1", out reading);
            Check("TEMPCODE 标记", ok && reading.Marker);

            ok = new TemperatureParser().TryParse("SCAN,ld=0,ul=0,stsF=1,resF=2", out reading);
            Check("SCAN 调试行忽略", !ok);

            double celsius = TemperatureCalibration.RawToCelsius(8000, 0, 0, 10000, 25);
            Check(string.Format(CultureInfo.InvariantCulture, "两点标定 8000 → {0:0.0}°C", celsius),
                Math.Abs(celsius - 20.0) < 1e-9);

            double defaults = TemperatureCalibration.RawToCelsius(73532188,
                TemperatureDefaults.Raw0, TemperatureDefaults.Temp0C,
                TemperatureDefaults.Raw1, TemperatureDefaults.Temp1C);
            Check(string.Format(CultureInfo.InvariantCulture, "固件默认标定 73532188 → {0:0.00}°C", defaults),
                Math.Abs(defaults - 33.65) < 0.05);

            Check("两点原始值相同时转换无效",
                double.IsNaN(TemperatureCalibration.RawToCelsius(8000, 5, 0, 5, 25)));

            double c0 = WaterTemperature.SoundSpeedMs(0);
            double c20 = WaterTemperature.SoundSpeedMs(20);
            double c25 = WaterTemperature.SoundSpeedMs(25);
            Check(string.Format(CultureInfo.InvariantCulture, "0°C 声速 {0:0.0} m/s", c0), Math.Abs(c0 - 1402.4) < 1.0);
            Check(string.Format(CultureInfo.InvariantCulture, "20°C 声速 {0:0.0} m/s", c20), Math.Abs(c20 - 1482.4) < 1.0);
            Check(string.Format(CultureInfo.InvariantCulture, "25°C 声速 {0:0.0} m/s", c25), Math.Abs(c25 - 1496.7) < 1.0);

            double path = WaterTemperature.PathMm(c20, 68.601120, 68.727616, 0);
            Check(string.Format(CultureInfo.InvariantCulture, "20°C 反推声程 {0:0.0} mm", path), Math.Abs(path - 101.8) < 0.5);

            double velocity = WaterTemperature.VelocityMs(c20, 68.601120, 68.727616, 45, 0, 0);
            Check(string.Format(CultureInfo.InvariantCulture, "温度法流速 {0:0.000} m/s", velocity), Math.Abs(velocity - 1.93) < 0.03);

            double pathDelay = WaterTemperature.PathMm(1506.16, 68.601120, 68.727616, 27.5);
            Check(string.Format(CultureInfo.InvariantCulture, "反推声程（扣 d）{0:0.00} mm", pathDelay),
                Math.Abs(pathDelay - 62.0) < 0.3);

            double vTempDelay = WaterTemperature.VelocityMs(1506.16, 68.601120, 68.727616, 45, 0, 27.5);
            Check(string.Format(CultureInfo.InvariantCulture, "温度法（扣 d）{0:0.000} m/s", vTempDelay),
                Math.Abs(vTempDelay - 3.273) < 0.02);
        }

        private static void SampleSequenceTest()
        {
            string[] lines = new string[]
            {
                "SONAR_READY,baud=115200,format=SONAR,v1",
                "[10:44:07.653]收←◆",
                "DTOF=906061 , Mtime = 864087",
                "tof_f =68508424 , tof_b =69668912",
                "SONAR_DATA,805, 864087, 68508424, 69668912",
                "[10:44:07.914]收←◆",
                "DTOF=124440 , Mtime = 118675",
                "tof_f =69497912 , tof_b =69657760",
                "SONAR_DATA,806, 118675, 69497912, 69657760",
                "[10:44:08.123]收←◆",
                "DTOF=-656023 , Mtime = -625632",
                "tof_f =69532240 , tof_b =68690552",
                "SONAR_DATA,807, -625632, 69532240, 68690552",
                "[10:44:08.384]收←◆timeout 8103000c",
                "PTR=8103000c T0=1 hitF=12 hitB=0 stF=3 stB=129",
                "[10:44:08.639]收←◆",
                "DTOF=116058 , Mtime = 110682",
                "tof_f =69502088 , tof_b =69464724",
                "SONAR_DATA,806, 110682, 69502088, 69464724"
            };

            SonarLineParser parser = new SonarLineParser();
            int frames = 0;
            SonarFrame last = null;
            SonarFrame frame;
            for (int i = 0; i < lines.Length; i++)
            {
                if (parser.TryParse(lines[i], out frame) == SonarParseResult.Frame)
                {
                    frames++;
                    last = frame;
                }
            }

            Check(string.Format(CultureInfo.InvariantCulture, "整段样例按序号解析出 3 帧（实际 {0}）", frames), frames == 3);
            Check("迟到806不覆盖807", last != null && last.Sequence == 807 && last.BackwardPs == 68690552);

            if (last != null)
            {
                double velocity = FlowMath.VelocityMs(last.ForwardPs / 1e6, last.BackwardPs / 1e6, 40, 45, 0, 0);
                _log.AppendLine(string.Format(CultureInfo.InvariantCulture,
                    "       最后一帧 Tf={0:0.000000}μs Tr={1:0.000000}μs → v={2:0.000} m/s（L=40mm,θ=45°）",
                    last.ForwardPs / 1e6, last.BackwardPs / 1e6, velocity));
            }
        }
    }
}

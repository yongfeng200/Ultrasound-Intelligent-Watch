using System;
using System.Globalization;

namespace WaterFlowDemo
{
    /// <summary>解析 28 号整机层的 METER_* 行。</summary>
    public static class MeterLineParser
    {
        /// <summary>
        /// 读取 vbat_mv。可匹配 METER_READY / METER_LOG / 周期上报的 METER_VBAT。
        /// 上电扫描的 METER_VBAT,ADC0/ADC1 行只有 adc_mv，不会返回 true。
        /// </summary>
        public static bool TryReadVbatMv(string rawLine, out int millivolts)
        {
            millivolts = 0;
            if (rawLine == null)
            {
                return false;
            }

            string line = rawLine.Trim();
            if (line.Length == 0
                || line.IndexOf("METER", StringComparison.OrdinalIgnoreCase) < 0)
            {
                return false;
            }

            const string tag = "vbat_mv=";
            int index = line.IndexOf(tag, StringComparison.OrdinalIgnoreCase);
            if (index < 0)
            {
                return false;
            }

            int start = index + tag.Length;
            int end = start;
            while (end < line.Length && char.IsDigit(line[end]))
            {
                end++;
            }
            if (end == start)
            {
                return false;
            }

            int value;
            if (!int.TryParse(line.Substring(start, end - start), NumberStyles.None,
                CultureInfo.InvariantCulture, out value) || value < 0 || value > 65535)
            {
                return false;
            }
            millivolts = value;
            return true;
        }
    }
}

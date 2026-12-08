using System;
using System.Globalization;

namespace WaterFlowDemo
{
    public enum SonarParseResult
    {
        None = 0,
        Frame = 1,
        Duplicate = 2,
        Invalid = 3
    }

    public sealed class SonarFrame
    {
        public long Sequence { get; set; }
        public bool HasSequence { get; set; }
        public double ForwardPs { get; set; }
        public double BackwardPs { get; set; }
        public long Dtof { get; set; }
        public bool HasDtof { get; set; }
        public bool IsDiagnostic { get; set; }
        public double DiagnosticForwardPs { get; set; }
        public double DiagnosticBackwardPs { get; set; }
        public double StartForwardPs { get; set; }
        public double StartBackwardPs { get; set; }
        public long RawDtofPs { get; set; }
        public long PhaseDtofPs { get; set; }
        public long CyclePs { get; set; }
        public bool DiagnosticUsesAbsoluteTime { get; set; }
        public long? AbsoluteForwardPs { get; set; }
        public long? AbsoluteBackwardPs { get; set; }
        public DateTime ReceivedAt { get; set; }
    }

    /// <summary>解析 26 的正式帧格式、旧格式以及 27 的诊断计算行。</summary>
    public sealed class SonarLineParser
    {
        private bool _hasSequence;
        private bool _sequencedMode;
        private bool _validateIdentity;
        private long _lastSequence;

        public void Reset()
        {
            _hasSequence = false;
            _sequencedMode = false;
            _validateIdentity = false;
            _lastSequence = 0;
            _lastDiagnosticSequence = -1;
            _hitSequence = -1;
            _diagnosticCyclePs = DefaultDiagnosticCyclePs;
            Array.Clear(_hitTofPs, 0, _hitTofPs.Length);
            Array.Clear(_hitStartPs, 0, _hitStartPs.Length);
        }
        private const int DiagnosticHitCount = 12;
        private const int DiagnosticTrim = 3;
        private const long DefaultDiagnosticCyclePs = 964000;

        private long _lastDiagnosticSequence = -1;
        private long _diagnosticCyclePs = DefaultDiagnosticCyclePs;
        private readonly long?[,] _hitTofPs = new long?[2, DiagnosticHitCount];
        private readonly long?[] _hitStartPs = new long?[2];
        private long _hitSequence = -1;

        public SonarParseResult TryParse(string rawLine, out SonarFrame frame)
        {
            frame = null;
            if (rawLine == null)
            {
                return SonarParseResult.None;
            }

            string line = rawLine.Trim();
            if (line.Length == 0)
            {
                return SonarParseResult.None;
            }

            // A reset starts a new sequence namespace. Numeric equality is not a duplicate.
            if (line.IndexOf("SONAR_BOOT,", StringComparison.OrdinalIgnoreCase) >= 0
                || line.IndexOf("SONAR_READY,", StringComparison.OrdinalIgnoreCase) >= 0)
            {
                Reset();
                _sequencedMode = true;
                _validateIdentity = line.IndexOf(",v2", StringComparison.OrdinalIgnoreCase) >= 0
                    || line.IndexOf("26-tof-fix1", StringComparison.OrdinalIgnoreCase) >= 0;
                return SonarParseResult.None;
            }

            string payload = CutToTag(line);
            if (payload == null)
            {
                return SonarParseResult.None;
            }

            if (payload.StartsWith("SONAR27_BOOT", StringComparison.OrdinalIgnoreCase))
            {
                _lastDiagnosticSequence = -1;
                _hitSequence = -1;
                _diagnosticCyclePs = DefaultDiagnosticCyclePs;
                return SonarParseResult.None;
            }
            if (payload.StartsWith("SONAR27_READY,", StringComparison.OrdinalIgnoreCase))
            {
                _lastDiagnosticSequence = -1;
                _hitSequence = -1;
                _diagnosticCyclePs = DefaultDiagnosticCyclePs;
                foreach (string part in payload.Split(','))
                {
                    long cycle;
                    if (part.StartsWith("cycle_ps=", StringComparison.OrdinalIgnoreCase)
                        && TryDiagnosticInteger(part.Substring(9), out cycle) && cycle > 0)
                        _diagnosticCyclePs = cycle;
                }
                return SonarParseResult.None;
            }
            if (payload.StartsWith("SONAR27_CALC,", StringComparison.OrdinalIgnoreCase))
            {
                return ParseDiagnostic(payload, out frame);
            }
            if (payload.StartsWith("SONAR27,", StringComparison.OrdinalIgnoreCase))
            {
                return ParseSonarHit(payload, out frame);
            }
            if (payload.StartsWith("SONAR_DATA", StringComparison.OrdinalIgnoreCase))
            {
                return ParseSonarData(payload, out frame);
            }
            if (payload.StartsWith("tof_f", StringComparison.OrdinalIgnoreCase)
                || payload.StartsWith("tof_b", StringComparison.OrdinalIgnoreCase))
            {
                return ParseTofLine(payload, out frame);
            }
            return SonarParseResult.None;
        }

        private SonarParseResult ParseSonarHit(string payload, out SonarFrame frame)
        {
            frame = null;
            string[] parts = payload.Split(',');
            long sequence, startPs, tofPs;
            int hit;
            if (parts.Length < 9 || !TryDiagnosticSequence(parts[1], out sequence)
                || (parts[2].Trim() != "F" && parts[2].Trim() != "B")
                || !int.TryParse(parts[3].Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out hit)
                || hit < 0 || hit >= DiagnosticHitCount)
                return SonarParseResult.Invalid;

            if (sequence <= _lastDiagnosticSequence) return SonarParseResult.Duplicate;
            if (hit < DiagnosticTrim || hit >= DiagnosticHitCount - DiagnosticTrim) return SonarParseResult.None;
            if (!TryDiagnosticStart(parts[7], out startPs)
                || !TryDiagnosticInteger(parts[8], out tofPs)
                || !IsPlausible(tofPs, tofPs))
                return SonarParseResult.Invalid;

            if (sequence < _hitSequence) return SonarParseResult.None;
            if (_hitSequence != sequence)
            {
                _hitSequence = sequence;
                Array.Clear(_hitTofPs, 0, _hitTofPs.Length);
                Array.Clear(_hitStartPs, 0, _hitStartPs.Length);
            }
            int dir = parts[2].Trim() == "F" ? 0 : 1;
            if (_hitStartPs[dir].HasValue && _hitStartPs[dir].Value != startPs) return SonarParseResult.Invalid;
            _hitStartPs[dir] = startPs;
            _hitTofPs[dir, hit] = tofPs;

            long sumF = 0, sumB = 0;
            for (int j = DiagnosticTrim; j < DiagnosticHitCount - DiagnosticTrim; j++)
            {
                if (!_hitTofPs[0, j].HasValue || !_hitTofPs[1, j].HasValue) return SonarParseResult.None;
                sumF += _hitTofPs[0, j].Value;
                sumB += _hitTofPs[1, j].Value;
            }
            long forward = sumF / (DiagnosticHitCount - 2 * DiagnosticTrim);
            long backward = sumB / (DiagnosticHitCount - 2 * DiagnosticTrim);
            long raw = backward - forward;
            long phase = FoldPhase(raw, _diagnosticCyclePs);
            long sf = _hitStartPs[0].Value, sb = _hitStartPs[1].Value;
            return BuildDiagnosticFrame(sequence, forward, backward, sf, sb, raw, phase,
                _diagnosticCyclePs, false, forward + sf, backward + sb, out frame);
        }

        private SonarParseResult ParseDiagnostic(string payload, out SonarFrame frame)
        {
            frame = null;
            string[] parts = payload.Split(',');
            long sequence, raw, phase, cycle, forward, backward, startForward, startBackward;
            bool legacy = parts.Length == 9;
            if ((!legacy && parts.Length != 12)
                || !TryDiagnosticSequence(parts[1], out sequence)
                || !TryDiagnosticInteger(parts[2], out forward) || !TryDiagnosticInteger(parts[3], out backward)
                || !TryDiagnosticStart(parts[4], out startForward) || !TryDiagnosticStart(parts[5], out startBackward)
                || !TryDiagnosticInteger(parts[6], out raw) || !TryDiagnosticInteger(parts[7], out phase)
                || !TryDiagnosticInteger(parts[8], out cycle) || cycle <= 0 || !IsPlausible(forward, backward))
                return SonarParseResult.Invalid;

            if (sequence <= _lastDiagnosticSequence) return SonarParseResult.Duplicate;
            long absF, absB, absDtof;
            if (!legacy)
            {
                if (!TryDiagnosticInteger(parts[9], out absF) || !TryDiagnosticInteger(parts[10], out absB)
                    || !TryDiagnosticInteger(parts[11], out absDtof)
                    || raw != backward - forward || phase != FoldPhase(raw, cycle)
                    || absF != startForward + forward || absB != startBackward + backward || absDtof != absB - absF)
                    return SonarParseResult.Invalid;
            }
            else
            {
                absF = forward;
                absB = backward;
            }
            _diagnosticCyclePs = cycle;
            return BuildDiagnosticFrame(sequence, forward, backward, startForward, startBackward,
                raw, phase, cycle, legacy, absF, absB, out frame);
        }

        private SonarParseResult BuildDiagnosticFrame(long sequence, long forward, long backward,
            long startForward, long startBackward, long raw, long phase, long cycle,
            bool legacy, long absF, long absB, out SonarFrame frame)
        {
            _lastDiagnosticSequence = sequence;
            frame = new SonarFrame
            {
                Sequence = sequence,
                HasSequence = true,
                ForwardPs = forward,
                BackwardPs = backward,
                Dtof = raw,
                HasDtof = true,
                IsDiagnostic = true,
                DiagnosticForwardPs = forward,
                DiagnosticBackwardPs = backward,
                StartForwardPs = startForward,
                StartBackwardPs = startBackward,
                RawDtofPs = raw,
                PhaseDtofPs = phase,
                CyclePs = cycle,
                DiagnosticUsesAbsoluteTime = legacy,
                AbsoluteForwardPs = absF,
                AbsoluteBackwardPs = absB,
                ReceivedAt = DateTime.Now
            };
            return SonarParseResult.Frame;
        }

        private static long FoldPhase(long raw, long cycle)
        {
            long phase = raw % cycle;
            if (phase >= (cycle + 1) / 2) phase -= cycle;
            if (phase < -(cycle / 2)) phase += cycle;
            return phase;
        }

        private static bool TryDiagnosticInteger(string value, out long result)
        {
            int parsed;
            bool ok = int.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out parsed);
            result = parsed;
            return ok;
        }

        private static bool TryDiagnosticSequence(string value, out long result)
        {
            uint parsed;
            bool ok = uint.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out parsed);
            result = parsed;
            return ok;
        }

        private static bool TryDiagnosticStart(string value, out long result)
        {
            if (TryDiagnosticInteger(value, out result)) return true;
            uint unsigned;
            // The old firmware printed a signed TDC start through %u.
            if (!uint.TryParse(value, NumberStyles.Integer, CultureInfo.InvariantCulture, out unsigned)) return false;
            result = unchecked((int)unsigned);
            return true;
        }

        private SonarParseResult ParseSonarData(string payload, out SonarFrame frame)
        {
            frame = null;
            string[] parts = payload.Split(',');
            if (parts.Length != 5)
            {
                return SonarParseResult.Invalid;
            }

            long sequence;
            long dtof;
            double forward;
            double backward;

            if (!long.TryParse(parts[1].Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out sequence)
                || !long.TryParse(parts[2].Trim(), NumberStyles.Integer, CultureInfo.InvariantCulture, out dtof)
                || !double.TryParse(parts[3].Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out forward)
                || !double.TryParse(parts[4].Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out backward))
            {
                return SonarParseResult.Invalid;
            }

            if (sequence < 0 || !IsPlausible(forward, backward))
            {
                return SonarParseResult.Invalid;
            }
            if (_validateIdentity && backward - forward != dtof) return SonarParseResult.Invalid;

            SonarParseResult parsed = BuildFrame(sequence, true, forward, backward, out frame);
            if (frame != null)
            {
                frame.Dtof = dtof;
                frame.HasDtof = true;
            }
            return parsed;
        }

        private SonarParseResult ParseTofLine(string payload, out SonarFrame frame)
        {
            frame = null;

            // Once sequenced protocol appears, do not fall back after an arbitrary timeout.
            if (_sequencedMode)
            {
                return SonarParseResult.None;
            }
            // Separate unsequenced F/B lines cannot be paired reliably after a lost line.
            double forward = ExtractNumber(payload, "tof_f");
            double backward = ExtractNumber(payload, "tof_b");
            if (!IsPlausible(forward, backward)) return SonarParseResult.Invalid;
            return BuildFrame(0, false, forward, backward, out frame);
        }

        private SonarParseResult BuildFrame(long sequence, bool hasSequence, double forward, double backward, out SonarFrame frame)
        {
            frame = null;
            DateTime now = DateTime.Now;

            if (hasSequence && _hasSequence && sequence <= _lastSequence)
            {
                return SonarParseResult.Duplicate;
            }

            if (hasSequence)
            {
                _hasSequence = true;
                _sequencedMode = true;
                _lastSequence = sequence;
            }

            frame = new SonarFrame();
            frame.Sequence = sequence;
            frame.HasSequence = hasSequence;
            frame.ForwardPs = forward;
            frame.BackwardPs = backward;
            frame.ReceivedAt = now;
            return SonarParseResult.Frame;
        }

        private static bool IsPlausible(double forwardPs, double backwardPs)
        {
            // 68µs 量级 → 6.8e7 ps；上限放到 1e9 ps(1ms)，下限 1e4 ps(10ns)
            return FlowMath.IsFinite(forwardPs) && FlowMath.IsFinite(backwardPs)
                && forwardPs >= 1e4 && forwardPs <= 1e9
                && backwardPs >= 1e4 && backwardPs <= 1e9;
        }

        /// <summary>
        /// 截断 SSCOM 的时间戳前缀（[10:44:07.653]收←◆）等噪声，只保留从标签开始的内容。
        /// </summary>
        private static string CutToTag(string line)
        {
            string[] tags = new string[] { "SONAR27", "SONAR_DATA,", "tof_f", "tof_b" };
            int first = -1;
            for (int i = 0; i < tags.Length; i++)
            {
                int index = line.IndexOf(tags[i], StringComparison.OrdinalIgnoreCase);
                if (index >= 0)
                {
                    if (first < 0 || index < first) first = index;
                }
            }
            return first < 0 ? null : line.Substring(first);
        }

        private static double ExtractNumber(string text, string tag)
        {
            int tagIndex = text.IndexOf(tag, StringComparison.OrdinalIgnoreCase);
            if (tagIndex < 0)
            {
                return double.NaN;
            }
            int equalIndex = tagIndex + tag.Length;
            while (equalIndex < text.Length && char.IsWhiteSpace(text[equalIndex])) equalIndex++;
            if (equalIndex >= text.Length || text[equalIndex] != '=')
            {
                return double.NaN;
            }

            int index = equalIndex + 1;
            while (index < text.Length && (text[index] == ' ' || text[index] == '\t'))
            {
                index++;
            }

            int start = index;
            if (index < text.Length && (text[index] == '+' || text[index] == '-'))
            {
                index++;
            }
            while (index < text.Length && char.IsDigit(text[index]))
            {
                index++;
            }
            int after = index;
            while (after < text.Length && char.IsWhiteSpace(text[after])) after++;
            if (after < text.Length && text[after] != ',') return double.NaN;
            if (index == start)
            {
                return double.NaN;
            }

            double value;
            if (!double.TryParse(text.Substring(start, index - start), NumberStyles.Integer, CultureInfo.InvariantCulture, out value))
            {
                return double.NaN;
            }
            return value;
        }
    }
}

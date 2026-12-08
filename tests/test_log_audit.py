"""Synthetic protocol fixtures, not measurements from a development board."""
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('audit', Path(__file__).parents[1] / 'tools/analyze_tof_log.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


def fixture():
    lines = ['SONAR_BOOT,synthetic-test-not-measured',
             'SONAR_TOF,1,65302000,65402000,-20000,30000,100000,65282000,65432000,150000,0']
    for d, start, offset in [('F', -20000, 0), ('B', 30000, 100000)]:
        for i in range(12):
            tof = 60000000 + i * 964000 + offset
            lines.append(f'SONAR_HIT,1,{d},{i},00000001,0,{tof+start},{start},{tof},00001000,03030c0c')
    lines.append('SONAR_DATA,1,100000,65302000,65402000')
    return lines


class AuditTests(unittest.TestCase):
    def test_complete(self):
        report = module.audit('\n'.join(fixture()))
        self.assertEqual(report['audit_errors'], [])
        self.assertEqual(report['complete_hit_frames'], 1)

    def test_missing_hit(self):
        lines = fixture()
        del lines[3]
        self.assertTrue(module.audit('\n'.join(lines))['audit_errors'])

    def test_duplicate_and_corrupt(self):
        lines = fixture()
        lines.append(lines[-1])
        self.assertTrue(module.audit('\n'.join(lines))['audit_errors'])
        lines = fixture()
        lines[-1] = 'SONAR_DATA,1,1,65302000,65402000'
        self.assertTrue(module.audit('\n'.join(lines))['audit_errors'])

    def test_reboot_namespace(self):
        report = module.audit('\n'.join(fixture() + fixture()))
        self.assertEqual(report['audit_errors'], [])
        self.assertEqual(report['complete_hit_frames'], 2)


if __name__ == '__main__':
    unittest.main()

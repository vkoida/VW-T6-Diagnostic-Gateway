import unittest,json
from dpf_history import parse_pressure
class PressureTest(unittest.TestCase):
    def test_channels(self):
        d=dict(firmware="2.3.11",ecu_part="04L906056KG",ecu_software="6168",pid="73",raw_hex="41730127100000",positive_expected_length=True)
        self.assertEqual(parse_pressure(json.dumps(d))[0][3],1000)
        d.update(pid="7A",raw_hex="417A01FF9C00000000")
        self.assertEqual(parse_pressure(json.dumps(d))[0][3],-10)
        d["raw_hex"]="417A00FF9C00000000"
        self.assertIsNone(parse_pressure(json.dumps(d))[0][3])

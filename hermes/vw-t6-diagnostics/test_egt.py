import unittest,json
from dpf_history import parse_egt
class EgtTest(unittest.TestCase):
    def test_observed_frame(self):
        d=dict(firmware="2.3.9",pid="78",ecu_part="04L906056KG",ecu_software="6168",raw_hex="41780F047E022601E7018B",positive_expected_length=True)
        rows=parse_egt(json.dumps(d))
        self.assertEqual(len(rows),4)
        for r,v in zip(rows,[75,15,8.7,-.5]):self.assertAlmostEqual(r[3],v)
        d["raw_hex"]="417801047E022601E7018B"
        self.assertEqual([r[5] for r in parse_egt(json.dumps(d))],[1,0,0,0])
        d["raw_hex"]="4178";self.assertEqual([r[5] for r in parse_egt(json.dumps(d))],[0,0,0,0])

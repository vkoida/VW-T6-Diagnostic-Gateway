import json, tempfile, unittest
from pathlib import Path
from dpf_history import parse,open_db,summary
class DpfTest(unittest.TestCase):
    def event(self):
        return dict(firmware="2.3.3",ecu_part="04L906056KG",ecu_software="6168",experimental=True,name="dpf_ash",did="406C",response_hex="62406C1AF0",candidate_value=68.96,unit="g",valid=True,scale=.01,offset=0,uptime_ms=123)
    def test_parse(self):
        d=self.event();self.assertEqual(parse(json.dumps(d))[3],68.96)
        d["did"]="FFFF";self.assertIsNone(parse(json.dumps(d)))
    def test_invalid(self):
        d=self.event();d["valid"]=False;self.assertIsNone(parse(json.dumps(d))[3])
        d["valid"]=True;d["response_hex"]="7F2231";self.assertIsNone(parse(json.dumps(d)))
    def test_signed_measured(self):
        d=self.event();d.update(firmware="2.4.6",name="dpf_soot_measured",did="208C",response_hex="62208CFF04",candidate_value=-2.52)
        self.assertAlmostEqual(parse(json.dumps(d))[3],-2.52)
        d.update(firmware="2.4.5",candidate_value=652.84)
        self.assertAlmostEqual(parse(json.dumps(d))[3],-2.52)
        d["response_hex"]="62208CFFFF"
        self.assertIsNone(parse(json.dumps(d))[3])
    def test_summary(self):
        with tempfile.TemporaryDirectory() as p:
            with open_db(Path(p)/"history.db") as db:
                db.execute("INSERT INTO samples(observed,name,raw,value,unit,valid,scale,offset,uptime) VALUES(?,?,?,?,?,?,?,?,?)",parse(json.dumps(self.event())))
                self.assertEqual(summary(db,24)["parameters"]["dpf_ash"]["valid_samples"],1)
if __name__=="__main__":unittest.main()

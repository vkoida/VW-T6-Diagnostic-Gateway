import tempfile,unittest,json
from pathlib import Path
from scan_archive import archive,compare
class ScanArchiveTest(unittest.TestCase):
    def test_archive(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"sample.json";d={"schema":"t6_vehicle_scan_v1","report_id":"aa-bb","status":"finished","identity_matches":True,"ecu_part_hex":"30344C3930363035364B47","ecu_software_hex":"36313638","modules":[]}
            p.write_text(json.dumps(d));a=archive(p,Path(t)/"archive")
            self.assertEqual(Path(a["file"]).read_bytes(),p.read_bytes())
            with self.assertRaises(FileExistsError):archive(p,Path(t)/"archive")
            self.assertEqual(compare(p,p)["rows"],[])

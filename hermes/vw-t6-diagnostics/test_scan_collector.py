import json,tempfile,unittest
from pathlib import Path
from unittest.mock import patch,MagicMock
from scan_collector import collect_once
class CollectorTest(unittest.TestCase):
    def test_finished_only_and_dedup(self):
        d={"schema":"t6_vehicle_scan_v1","report_id":"aa-bb","status":"finished","identity_matches":True,"ecu_part_hex":"30344C3930363035364B47","ecu_software_hex":"36313638","targets_completed":1,"targets_total":1,"modules":[]}
        with tempfile.TemporaryDirectory() as t,patch("scan_collector.build_opener") as op:
            response=op.return_value.open.return_value.__enter__.return_value
            response.read.return_value=json.dumps(d).encode()
            self.assertTrue(Path(collect_once(t,"test")["file"]).exists())
            self.assertEqual(collect_once(t,"test")["status"],"already_saved")
            d["status"]="running";response.read.return_value=json.dumps(d).encode()
            self.assertEqual(collect_once(t,"test")["status"],"no_finished_report")
            self.assertEqual(len(list(Path(t).glob("*.json"))),1)
            self.assertEqual(op.return_value.open.call_args.args[0].get_method(),"GET")

import tempfile,unittest,json,os
from pathlib import Path
from vehicle_health import build
class HealthTest(unittest.TestCase):
    def test_partial_and_change(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)
            self.assertEqual(build(p)["unknown"],10)
            def write(id,ts,dtcs):
                d={"schema":"t6_vehicle_scan_v1","report_id":id,"status":"finished","scope":"individual_module_scan","identity_matches":True,"ecu_part_hex":"30344C3930363035364B47","ecu_software_hex":"36313638","targets_completed":1,"targets_total":1,"modules":[{"address":"02","candidate_label":"Transmission","responded":True,"reads":{"F187":{"ascii":"0BT300046J"},"F189":{"ascii":"5301"},"F19E":{"ascii":"EV_TCMDQ500021"},"19022F":{"status":"positive","requested_status_mask":47,"status_availability_mask":255,"dtcs":dtcs}}}]}
                f=p/(id+".json");f.write_text(json.dumps(d));os.utime(f,(ts,ts))
            write("aa-bb",100,[{"dtc_hex":"123456","status_byte":9}])
            write("cc-dd",200,[])
            h=build(p,300)
            self.assertEqual(h["unknown"],9)
            self.assertEqual(h["no_matching_dtc"],1)
            self.assertEqual(h["changes"][0]["kind"],"no_longer_reported")
            self.assertEqual(h["last_full"],None)

import tempfile,unittest
from pathlib import Path
from trip_recorder import open_db,Recorder,report,BASE
class TripTest(unittest.TestCase):
    def test_trip_and_compare(self):
        with tempfile.TemporaryDirectory() as d:
            with open_db(Path(d)/"v.sqlite3") as db:
                r=Recorder(db)
                def feed(n,v,t,ret=False):r.feed(BASE+"telemetry/"+n,str(v).encode(),ret,t)
                feed("rpm",800,1000,True);self.assertIsNone(r.tid)
                feed("ecu_voltage",12.1,1001);feed("rpm",800,1002);feed("ecu_voltage",14.2,1003);feed("rpm",2000,1010)
                feed("rpm",0,1020);feed("rpm",850,1040);self.assertEqual(r.tid,1)
                feed("rpm",0,1050);r.tick(1170);self.assertIsNone(r.tid)
                feed("rpm",900,1180);feed("ecu_voltage",13.8,1181);r.feed(BASE+"status",b"offline",False,1190)
                self.assertEqual(report(db,"last_trip")["id"],2)
                self.assertAlmostEqual(report(db,"compare_trips",ids=[1,2])["parameters"]["ecu_voltage"]["sample_mean_delta"],-.4)
                self.assertEqual(db.execute("SELECT count(*) FROM samples WHERE trip_id IS NULL").fetchone()[0],1)
                self.assertEqual(report(db,"trip",ids=[1])["parameters"]["rpm"]["max"],2000)
    def test_restart_and_missing(self):
        with tempfile.TemporaryDirectory() as d:
            with open_db(Path(d)/"v.sqlite3") as db:
                r=Recorder(db);r.feed(BASE+"telemetry/rpm",b"900",False,1000)
                r=Recorder(db);self.assertEqual(report(db,"last_trip")["end_reason"],"recorder_restart")
                r.feed(BASE+"telemetry/rpm",b"900",False,2000);r.tick(2180)
                self.assertEqual(report(db,"last_trip")["end_reason"],"rpm_missing_timeout")

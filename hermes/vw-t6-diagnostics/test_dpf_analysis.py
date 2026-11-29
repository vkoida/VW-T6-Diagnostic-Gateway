import datetime as dt, json, sqlite3, tempfile, unittest
from pathlib import Path
from dpf_analysis import analyze,worksheet
class AnalysisTest(unittest.TestCase):
    def test_trend(self):
        db=sqlite3.connect(":memory:")
        db.execute("CREATE TABLE samples(id INTEGER PRIMARY KEY, observed TEXT,name TEXT,raw TEXT,value REAL,unit TEXT,valid INTEGER,scale REAL,offset REAL)")
        now=dt.datetime(2026,1,1,tzinfo=dt.timezone.utc)
        for seconds,value,scale in [(60,10,.01),(30,12,.01)]:
            db.execute("INSERT INTO samples(observed,name,raw,value,unit,valid,scale,offset) VALUES(?,?,?,?,?,?,?,?)",((now-dt.timedelta(seconds=seconds)).isoformat(),"dpf_ash","62",value,"g",1,scale,0))
        r=analyze(db,24,now)["parameters"]["dpf_ash"]
        self.assertEqual(r["net_change"],2);self.assertTrue(r["recent_valid_event"])
        db.execute("UPDATE samples SET scale=1 WHERE value=12")
        self.assertIsNone(analyze(db,24,now)["parameters"]["dpf_ash"]["net_change"])
        self.assertIsNone(analyze(db,24,now)["parameters"]["dpf_soot_calc"]["latest_candidate"])
        db.close()
    def test_legacy_signed_history(self):
        db=sqlite3.connect(":memory:")
        db.execute("CREATE TABLE samples(id INTEGER PRIMARY KEY, observed TEXT,name TEXT,raw TEXT,value REAL,unit TEXT,valid INTEGER,scale REAL,offset REAL)")
        now=dt.datetime(2026,1,1,tzinfo=dt.timezone.utc)
        db.execute("INSERT INTO samples(observed,name,raw,value,unit,valid,scale,offset) VALUES(?,?,?,?,?,?,?,?)",(now.isoformat(),"dpf_soot_measured","62208CFF04",652.84,"g",1,.01,0))
        self.assertAlmostEqual(analyze(db,24,now)["parameters"]["dpf_soot_measured"]["latest_candidate"],-2.52)
        self.assertEqual(db.execute("SELECT value FROM samples").fetchone()[0],652.84)
    def test_worksheet(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/"w.json";p.write_text(json.dumps({"schema":"t6_dpf_service_worksheet_v1","measurements_user_supplied":{"bench_before_mbar":40,"bench_after_mbar":10,"residual_ash_g":12}}))
            r=worksheet(p);self.assertEqual(r["pressure_reduction_pct"],75);self.assertFalse(r["conditions_documented"])
if __name__=="__main__":unittest.main()

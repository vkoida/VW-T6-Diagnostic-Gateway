import unittest,sqlite3,datetime as dt
from dpf_journal import init,refresh,latest,journal
class JournalTest(unittest.TestCase):
    def test_persistence_and_latest(self):
        db=sqlite3.connect(":memory:")
        db.execute("CREATE TABLE samples(id INTEGER PRIMARY KEY,observed TEXT,name TEXT,raw TEXT,value REAL,valid INTEGER,unit TEXT,scale REAL,offset REAL,uptime INTEGER)")
        start=dt.datetime(2026,1,1,tzinfo=dt.timezone.utc)
        def add(t,n,v,u,s,valid=1,raw=""):
            db.execute("INSERT INTO samples(observed,name,raw,value,valid,unit,scale,offset,uptime) VALUES(?,?,?,?,?,?,?,?,?)",((start+dt.timedelta(seconds=t)).isoformat(),n,raw,v,valid,u,s,0,100000+t*1000))
        add(20,"dpf_soot_calc",30,"g",.01);add(100,"dpf_soot_calc",5,"g",.01)
        add(30,"dpf_distance",200,"km",.1);add(90,"dpf_distance",1,"km",.1)
        add(105,"dpf_soot_measured",652.84,"g",.01,raw="62208CFF04")
        add(110,"dpf_soot_measured",None,"g",.01,0)
        now=start+dt.timedelta(seconds=120)
        init(db);refresh(db,24,now);refresh(db,24,now)
        self.assertEqual(db.execute("SELECT count(*) FROM regen_events").fetchone()[0],1)
        self.assertFalse(journal(db,24,now)["latest"]["thermal_evidence"])
        self.assertAlmostEqual(latest(db,now)["parameters"]["dpf_soot_measured"]["value"],-2.52)
        self.assertFalse(latest(db,now)["parameters"]["dpf_soot_measured"]["last_attempt_valid"])
        db.execute("DELETE FROM samples")
        self.assertIsNotNone(journal(db,24,now)["latest"])

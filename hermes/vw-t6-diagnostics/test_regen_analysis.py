import unittest,sqlite3,datetime as dt
from regen_analysis import detect
class RegenTest(unittest.TestCase):
    def test_candidate_and_reboot(self):
        db=sqlite3.connect(":memory:")
        db.execute("CREATE TABLE samples(id INTEGER PRIMARY KEY,observed TEXT,name TEXT,value REAL,valid INTEGER,unit TEXT,scale REAL,offset REAL,uptime INTEGER)")
        start=dt.datetime(2026,1,1,tzinfo=dt.timezone.utc)
        def add(t,n,v,u,s,o):
            db.execute("INSERT INTO samples(observed,name,value,valid,unit,scale,offset,uptime) VALUES(?,?,?,?,?,?,?,?)",((start+dt.timedelta(seconds=t)).isoformat(),n,v,1,u,s,o,100000+t*1000))
        add(20,"dpf_soot_calc",30,"g",.01,0);add(100,"dpf_soot_calc",5,"g",.01,0)
        add(30,"dpf_distance",200,"km",.1,0);add(90,"dpf_distance",1,"km",.1,0)
        for t in (50,55,60):add(t,"egt_b1s1",600,"°C",.1,-40)
        now=start+dt.timedelta(seconds=120)
        self.assertEqual(len(detect(db,1,now)["possible_events"]),1)
        db.execute("UPDATE samples SET uptime=1 WHERE name='dpf_distance' AND value=1")
        self.assertEqual(detect(db,1,now)["possible_events"],[])
        db.close()

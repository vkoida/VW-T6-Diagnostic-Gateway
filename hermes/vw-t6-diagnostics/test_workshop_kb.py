import tempfile,unittest,sqlite3
from pathlib import Path
from unittest.mock import patch
from types import SimpleNamespace
from workshop_kb import build,search,page
class WorkshopTest(unittest.TestCase):
    def test_build_and_query(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"manual.pdf";p.write_bytes(b"synthetic")
            d=Path(t)/"index.sqlite3"
            with patch("workshop_kb.subprocess.run",return_value=SimpleNamespace(stdout=b"engine data\fG505 pressure sender\f")):
                self.assertEqual(build(p,d)["pages"],2)
            self.assertEqual(search(d,"G505 pressure")["results"][0]["pdf_page"],2)
            self.assertEqual(page(d,1)["text"],"engine data")
            self.assertEqual(search(d,"absent")["results"],[])
            with self.assertRaises(ValueError):page(d,3)
            with self.assertRaises(sqlite3.OperationalError):
                from workshop_kb import connect
                with connect(d) as c:c.execute("DELETE FROM meta")

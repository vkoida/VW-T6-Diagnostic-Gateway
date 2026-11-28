import tempfile,unittest,zipfile
from pathlib import Path
from database_explorer import scan
class ExplorerTest(unittest.TestCase):
    def test_xml_and_pdx(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"sample.odx-d"
            p.write_text('<ODX><SHORT-NAME>EV_ECM20TDI03004L906056KG</SHORT-NAME><LONG-NAME>IDE07903 ash mass</LONG-NAME></ODX>')
            r=scan(p)
            self.assertTrue(r["documents"][0]["target_name_exact"])
            self.assertFalse(r["mapping_verified"])
            self.assertEqual(len(r["matches"]),1)
            z=Path(t)/"sample.pdx"
            with zipfile.ZipFile(z,"w") as a:a.write(p,"sample.odx-d")
            self.assertEqual(scan(z)["matches"][0]["text"],"IDE07903 ash mass")
            p.write_text('<!DOCTYPE x [<!ENTITY x "x">]><ODX/>')
            with self.assertRaises(ValueError):scan(p)

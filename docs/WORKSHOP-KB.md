# Workshop KB v1.0
Integration branch based on v2.4; firmware unchanged. Owner-provided VW Transporter 2016+ workshop manual, 02.2019, 400 PDF pages. Keep PDF and extracted SQLite index outside git. Host needs poppler-utils and Python SQLite FTS5; container only Python SQLite FTS5. Install instructions:
```sh
sudo apt-get install poppler-utils
mkdir -p /home/sollen/hermes-vehicle/data/t6-analytics/workshop
```
Copy the original PDF to that directory as manual.pdf (e.g. scp from Mac). On Pi:
```sh
cd /opt/t6-analytics
git fetch --all
git switch integration-workshop-kb-v1.0
D=/home/sollen/hermes-vehicle/data/t6-analytics/workshop
python3 hermes/vw-t6-diagnostics/workshop_kb.py --db "$D/manual.sqlite3" build "$D/manual.pdf"
cp hermes/vw-t6-diagnostics/workshop_kb.py hermes/vw-t6-diagnostics/SKILL.md /home/sollen/hermes-vehicle/data/skills/vw-t6-diagnostics/
docker restart hermes-vehicle
docker exec hermes-vehicle python3 /opt/data/skills/vw-t6-diagnostics/workshop_kb.py search "G505 pressure"
```
Index atomic replacement, owner-only file permissions (0600); check container UID and grant narrow read access if different. Search uses AND words, not semantic embeddings; English terms work best. Page numbers are PDF page numbers, not printed pages. No OCR, images, remote requests, vehicle operations, or automatic rebuild. Search excerpts are supplied to agent context; check provider privacy settings before using confidential manuals. No PDF or extracted text committed.

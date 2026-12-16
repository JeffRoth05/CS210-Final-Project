"""Index same-requirement options with modeled prerequisites and offered terms."""
import csv,json,re
from pathlib import Path
root=Path(__file__).resolve().parents[1]
db=json.loads((root/'ui/database.json').read_text())
rows={r['label']:r for r in db['courses']}
groups={k:{v} for k,v in {'arts_MUSIC151':'MUSIC 151','arts_PHIL101':'PHIL 101','sci_ASTR101':'ASTR 101','sci_BIOL100':'BIOL 100','sci_ASTR109':'ASTR 109','comm_COMM103':'COMM 103','comm_RWS100':'RWS 100','comm_RWS200':'RWS 200','explore_HUM411':'HUM 411','explore_ASTR310':'ASTR 310','writing_RWS305W':'RWS 305W'}.items()}
tags={'Arts [3A]':'arts_MUSIC151','Humanities [3B]':'arts_PHIL101','Physical Science [5A]':'sci_ASTR101','Biological Science [5B]':'sci_BIOL100','Laboratory [5C]':'sci_ASTR109','Oral Communication [1C]':'comm_COMM103','English Composition [1A]':'comm_RWS100','Critical Thinking [1B]':'comm_RWS200','GWAR: Upper Division Writing Course':'writing_RWS305W'}
for m in db['majors'].values():
 for y in m['years'].values():
  for t in y['terms'].values():
   for r in t['courses']:
    for label in (r.get('notes') or '').split(' / '):
     if label in tags and r.get('course_number') in rows:groups[tags[label]].add(r['course_number'])
# Other documented GE designations in the bundled course research and GWAR audit list.
for k,ids in {'explore_HUM411':['MUSIC 345','REL S 338','HIST 406'],'arts_PHIL101':['HIST 100'],'sci_ASTR101':['GEOG 101'],'writing_RWS305W':['PUB 350W','REL S 396W']}.items():groups[k].update(ids)
directory=root/'data/2026'
with (directory/'courses.tsv').open() as f: table=list(csv.DictReader(f,delimiter='\t'))
known={r['id'] for r in table}
pairs=[]
for family,labels in groups.items():
 for label in sorted(labels):
  r=rows.get(label)
  if not r: continue
  if label not in known:
   if not r['terms'] or not re.fullmatch(r'[1-5]',r['unitsText']):continue
   text=r['prerequisite'].lower().strip().strip('.')
   if not text: prior=''
   elif text=='junior or senior standing':prior='@JUNIOR'
   elif label in ('PUB 350W','REL S 396W'):prior='@JUNIOR,RWS100:C-,RWS200:C-,COMM103:C-'
   else:continue
   if family=='writing_RWS305W':prior=prior or '@JUNIOR,RWS100:C-,RWS200:C-,COMM103:C-'
   seasons=','.join({'Fall':'FA','Spring':'SP','Summer':'SU'}[s] for s in r['terms'].split('/'))
   table.append(dict(zip(table[0],[label,r['title'],r['unitsText'],prior,'','C' if family=='writing_RWS305W' else 'PASS','5',seasons,'Catalog typical terms: '+r['terms'],db['source_url']])))
   known.add(label)
  pairs.append((family,label))
with (directory/'courses.tsv').open('w') as f:
 w=csv.DictWriter(f,table[0],delimiter='\t',lineterminator='\n');w.writeheader();w.writerows(table)
with (directory/'swap_groups.tsv').open('w') as f:
 w=csv.writer(f,delimiter='\t',lineterminator='\n');w.writerow(['requirement','course']);w.writerows(pairs)

#!/usr/bin/env python3
"""Reproduce native full-CRLF PIR timing; never synthesize or rewrite evidence."""
from pathlib import Path
import argparse,gzip,hashlib,json,re,statistics,sys,tempfile
repo=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(repo/'tools/lab3-spans-fixture'))
from vcd import read_vcd,uart
from trace_metrics import pulses
from wire_lines25 import complete_lines
from crosscheck_uart25 import crosscheck
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('run',type=Path)
p.add_argument('vcd',type=Path)
a=p.parse_args()
diagram=json.loads((a.run/'diagram.json').read_text());mapping={}
for wire in diagram['connections']:
    for src,dest in [(wire[0],wire[1]),(wire[1],wire[0])]:
        if src.startswith('trace:D') and dest.startswith('nucleo:'):
            mapping[dest.split(':')[1]]=src.split(':')[1]
native=gzip.decompress(a.vcd.read_bytes()) if a.vcd.suffix=='.gz' else a.vcd.read_bytes()
with tempfile.TemporaryDirectory(prefix='kioskguard-vcd-') as temp:
    path=Path(temp)/'native.vcd';path.write_bytes(native);tr=read_vcd(path)
tx=complete_lines(uart(tr[mapping['PA2']]))
rx=complete_lines(uart(tr[mapping['PA3']]))
raw=(a.run/'uart.raw').read_bytes()
rows=[]
if 'PA1' in mapping:
    for rise,fall in pulses(tr[mapping['PA1']]):
        event=next((x for x in tx if rise<=x['start_ns']<fall and 'type=USER_NEAR ' in x['text']),None)
        rows.append({'rise_ns':rise,'fall_ns':fall,'full_CRLF_us':(event['end_ns']-rise)/1000 if event else None})
latencies=[x['full_CRLF_us'] for x in rows if x['full_CRLF_us'] is not None]
samples=[int(m[1]) for x in tx if (m:=re.match(r'SAMPLE t=(\d+)',x['text']))]
out={'native_VCD_SHA256':hashlib.sha256(native).hexdigest(),'raw_SHA256':hashlib.sha256(raw).hexdigest(),
     'UART_crosscheck':crosscheck(raw.decode(errors='replace').splitlines(),[x['text'] for x in tx]),
     'TX_rows':len(tx),'RX_rows':len(rx),'native_BOOT_count':sum(x['text'].lstrip('\x00').startswith('BOOT ') for x in tx),
     'PIR_events':len(rows),'PIR_responses':len(latencies),'PIR_missing_responses':len(rows)-len(latencies),
     'PIR_full_CRLF_us':{'min':min(latencies),'avg':statistics.mean(latencies),'max':max(latencies)} if latencies else None,
     'SAMPLE_first_last':[samples[0],samples[-1]] if samples else None,'PIR_rows':rows,
     'scope':'Same saved native decoder as the report: complete LF endpoint of CRLF. Response timing is measured only within each actual PIR high interval. This is not a global FR or hour-continuity validator.'}
print(json.dumps(out,ensure_ascii=False,indent=2))

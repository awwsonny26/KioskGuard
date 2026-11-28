"""Complete CRLF wire-line endpoint without altering the saved byte stream."""
from trace_metrics import lines
CHAR_NS=round(10e9/115200)
def complete_lines(data):
    records=lines(data)
    ends={t+CHAR_NS:(data[i+1][0]+CHAR_NS,'CRLF')
          for i,(t,value) in enumerate(data[:-1]) if value==13 and data[i+1][1]==10}
    for row in records:
        if row['end_ns'] in ends:
            row['end_ns'],row['terminator']=ends[row['end_ns']]
        else:row['terminator']='single_CR_or_LF'
    return records

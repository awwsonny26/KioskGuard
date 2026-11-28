"""Keep raw bytes; recognize only a proven RFC attachment suffix at line zero."""
def crosscheck(rawlines, decoded):
    missing=[x for x in rawlines if x and x not in decoded]
    exact_missing=len(missing);prefix=None
    if len(rawlines)>=2 and rawlines[0] and rawlines[0] not in decoded:
        fragment=rawlines[0]
        for i,full in enumerate(decoded[:8]):
            if (len(fragment)>=8 and full.startswith(('BOOT ','SELFTEST '))
                and len(full)>len(fragment) and full.endswith(fragment)
                and i+1<len(decoded) and decoded[i+1]==rawlines[1]):
                prefix={'raw_line_index':0,'fragment':fragment,'native_line_index':i,
                        'native_complete_line':full,'next_complete_line_matches':True}
                missing.remove(fragment)
                break
    return {'raw_lines':len(rawlines),'native_decoded_lines':len(decoded),
            'missing_raw_lines_in_vcd':missing[:30],'missing_count':len(missing),
            'exact_line_missing_count':exact_missing,'initial_RFC_suffix':prefix}

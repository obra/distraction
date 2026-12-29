"""Paired endpoints use each individual turn's own starting and final contrast."""
from paired import (clock, average, time, BUILD, target, register, Unusable, np,
                    contrast_masks, contrasts, motion, json, cv)


def compare(display, snap, folder):
    pages = [target(BUILD/'targets',True,i) for i in range(3)]
    predictive = display.name != 'crosspoint'
    trial = (folder/'settled.jsonl').open('x',buffering=1)
    display.show(1, 'clear')
    time.sleep(.76)
    for repeat in range(6):
        for hit in ([bool(repeat%2),not bool(repeat%2)] if predictive else [False]):
            for a,b in ((1,0),(0,1),(1,2),(2,1)):
                if hit:
                    display.show(b,'load')
                    time.sleep(.18)
                before = average(snap)
                record = display.show(b,hit=hit)
                start = display.start
                time.sleep(max(0,(start+1130-clock())/1000))
                frames = snap()
                after = average(snap)
                try:
                    _,q = register(before,pages[a])
                    _,r = register(after,pages[b])
                    masks = contrast_masks(pages[a],pages[b],True)
                    initial = contrasts(before,q['transform'],masks)
                    final = contrasts(after,r['transform'],masks)
                    metrics = motion(frames,start,q['transform'],masks,initial,final,before)
                    record.update(metrics,start_match=q['match'],end_match=r['match'],
                                  levels=[initial.tolist(),final.tolist()])
                except (Unusable,cv.error) as e:
                    record['rejected']=str(e)
                print('Local',repeat,a,b,hit,record.get('calibrated_ms'),record.get('rejected',''),flush=True)
                trial.write(json.dumps(dict(index=repeat,source=a,**record),default=float)+'\n')
    trial.close()

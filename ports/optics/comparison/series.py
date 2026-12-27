from paired import (clock, average, time, np, cv, BUILD, target, register, Unusable,
                    contrast_masks, contrasts, motion, score, json)


def run(display,snap,folder,first):
    refs = {}
    pages = [target(BUILD/'targets',i<5,i if i<5 else i-5) for i in range(8)]
    predictive = display.name != 'crosspoint'
    output = (folder/'records.jsonl').open('x',buffering=1)
    def log(kind, **values):
        output.write(json.dumps(dict(kind=kind,**values),default=float)+'\n')

    def sample(index, save=None):
        frame = average(snap)
        actual, quality = register(frame,pages[index])
        if save:
            cv.imwrite(str(folder/(save+'.png')), np.clip(255-255*actual,0,255).astype('uint8'))
        return frame,quality['transform'],actual,quality['match']

    def reference(i):
        response = first if i==1 and not refs else display.show(i,'clear')
        time.sleep(.74)
        for k in range(4):
            try:
                refs[i] = sample(i, f'clean-{i}')
                break
            except Unusable:
                if k==3: raise
                time.sleep(.25)
        log('reference',**response,match=refs[i][3])
        print('Reference',i,round(refs[i][3],3),flush=True)

    def turn(a,b,hit,n):
        preload = display.show(b,'load') if hit else None
        if preload: time.sleep(.18)
        before = average(snap)
        response = display.show(b,hit=hit)
        timestamp = display.start
        time.sleep(max(.0,(timestamp+1120-clock())/1000))
        frames = snap()
        sample_id = f'{n}-{a}-{b}-{int(hit)}'
        args = dict(index=n,source=a,preload=preload,**response)
        try:
            _,q = register(before,pages[a])
            final,end_pose,stationary,quality = sample(b, 'final-'+sample_id if n==0 else None)
            error = score(stationary,refs[b][2],pages[a],pages[b])
            masks = contrast_masks(pages[a],pages[b],a<3)
            old = contrasts(refs[a][0],refs[a][1],masks)
            clean = contrasts(refs[b][0],refs[b][1],masks)
            measures = motion(frames,timestamp,q['transform'],masks,old,clean,before)
            log('turn',**args,match=quality,residual=error,**measures)
            print('Turn',sample_id,round(response['complete_ms']),measures['read_ms'],flush=True)
        except (Unusable,cv.error) as e:
            log('turn',**args,rejected=str(e))
            print('Rejected',sample_id,str(e)[:84],flush=True)

    for i in (1,0,2,1): reference(i)
    for n in range(7):
        for hit in ([bool(n%2),not bool(n%2)] if predictive else [False]):
            for a,b in ((1,0),(0,1),(1,2),(2,1)): turn(a,b,hit,n)
    for i in range(16):
        log('rapid',**display.show(2 if i%2==0 else 1),index=i)
    for i in (5,6,5): reference(i)
    for n in range(6):
        turn(5,6,False,n)
        turn(6,5,False,n)
    for i in range(12):
        log('rapid',**display.show(6 if i%2==0 else 5),index=i)
    output.close()
    print('Complete',display.name,flush=True)

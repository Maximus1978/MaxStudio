from pathlib import Path
import numpy as np
import json,wave,hashlib,sys
from scipy.signal import correlate
# Without arguments, compare only the published aligned loopback excerpts.
folder=Path(__file__).resolve().parent
ref=folder/'reference106.wav' if len(sys.argv)==1 else Path('build/reference106.wav')
with wave.open(str(ref)) as w:
    assert w.getframerate()==44100 and w.getnchannels()==2
    pcm=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,2)[:,0].astype(float)
assert len(pcm)==147000
if len(sys.argv)==1:
    for label in ('before','final','midi'):
        segment=np.fromfile(folder/(label+'.f32'),dtype='<f4').astype(float)*32768
        assert len(segment)==len(pcm)
        err=max(abs(segment-pcm))
        print(label,'peaks',np.abs(segment.reshape(5,29400)).max(axis=1),'max error',err)
        if label!='before':assert err==0
    sys.exit(0)
reports={}
for name in sys.argv[1:]:
    path=Path(f'build/probe-{name}')
    rate,ch,start,ahead=map(int,path.with_suffix('.ready').read_text().split())
    assert rate==44100 and ch==2 and ahead>0
    got=np.fromfile(path.with_suffix('.f32'),dtype='<f4').astype(float)*32768
    offset=int(np.argmax(correlate(got,pcm,mode='full',method='fft'))-len(pcm)+1)
    section=got[offset:offset+len(pcm)]
    assert len(section)==len(pcm)
    peak=[];frames=[];diff=[];rms=[]
    for i in range(5):
        s=i*29400;n=220 if i<4 else 29400
        y=section[s:s+n];x=pcm[s:s+n]
        peak.append(round(float(np.max(abs(y))),3))
        diff.append(round(float(np.max(abs(x-y))),5))
        rms.append(round(float(np.linalg.norm(y)/np.linalg.norm(x)),6))
        left=max(0,offset+s-440);right=min(len(got),offset+s+n+440)
        frames.append(int(left+np.argmax(correlate(got[left:right],x,mode='valid'))-offset))
    rep=dict(beforeRecordMs=ahead,rate=rate,firstClickIndex=offset,matchedTemplateFrames=frames,peakPCM16=peak,maxAbsErrorPCM16=diff,normRatio=rms,wholeMaxAbsErrorPCM16=round(float(max(abs(pcm-section))),5),downbeatFromAlignedStartMs=round(1000*frames[-1]/44100,4),accentDB=round(float(20*np.log10(peak[0]/peak[1])),3))
    reports[name]=rep
    print(name,rep)
    if name!='before':assert rep['wholeMaxAbsErrorPCM16']<1 and frames==[0,29400,58800,88200,117600]
evidence=dict(output='Speakers (Spark MINI USB)',method='WASAPI loopback before Record, left channel in PCM16 units. One 4/4 bar at 90 BPM and first quarter note of backing.',referenceSHA256=hashlib.sha256(ref.read_bytes()).hexdigest(),referencePeaks=[4840,2640,2640,2640,3146],measurements=reports)
Path('build/compare106.json').write_text(json.dumps(evidence,indent=2)+'\n')

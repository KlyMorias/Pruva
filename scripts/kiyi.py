"""Synthesize Kıyıda, the short original stereo piece supplied with Dalga."""
import math
import struct
import sys
import wave

RATE = 24000
DURATION = 18
N = DURATION * RATE
left = [0.0]*N
right = [0.0]*N

def tone(time, key, duration, strength, pan, bass=False):
    start = int(time*RATE)
    freq = 440*2**((key-69)/12)
    angle = 2*math.pi*freq
    for i in range(min(N-start,int(duration*RATE))):
        t = i/RATE
        x = angle*t
        env = min(1,t*(22 if bass else 180))*math.exp(-(1.6 if bass else 2.6)*t)*min(1,(duration-t)*8)
        v = (math.sin(x)+.19*math.sin(2.002*x)+.07*math.sin(3.0*x))*strength*env
        left[start+i] += v*(1-pan)
        right[start+i] += v*pan

motif = (
    (38,(62,69,73,76,81,76,73,69)),
    (43,(67,71,74,78,81,78,74,71)),
    (35,(62,66,71,73,78,73,71,66)),
    (33,(61,64,69,71,76,71,69,64)),
    (38,(62,69,73,76,78,81,85,81)),
    (43,(67,74,78,81,83,78,74,71)),
    (33,(64,69,71,73,76,73,69,64)),
    (38,(62,69,73,76,78,74,69,62)),
)
for bar,(low,keys) in enumerate(motif):
    tone(bar*2,low,2.5,.33,.5,True)
    tone(bar*2+.02,low+12,2.2,.16,.60,True)
    for i,key in enumerate(keys):
        stamp = bar*2+i*.25
        pan = .32 if i%2 else .67
        level = .37 if i in (0,4) else .23
        tone(stamp,key,1.5,level,pan)
        tone(stamp+.375,key,1.4,.24*level,1-pan)
for i,key in enumerate((74,78,81,85)):
    tone(16+i*.06,key,1.95,.16,.38+i*.10)
samples=bytearray()
for i,(l,r) in enumerate(zip(left,right)):
    scale = int(31000*min(1,(N-i)/(RATE*.8)))
    samples+=struct.pack('<hh',int(scale*math.tanh(l)),int(scale*math.tanh(r)))
with wave.open(sys.argv[1],'wb') as wav:
    wav.setparams((2,2,RATE,N,"NONE",""))
    wav.writeframes(samples)

import numpy as np, wave
R=32000; n=int(R*2.9); out=np.zeros((n,2))
def note(t,f,d,v,pan=0,kind='horn'):
    i=int(t*R); m=int((d+.5)*R); m=min(m,n-i); x=np.arange(m)/R
    if kind=='horn':
        env=np.minimum(x/.035,1)*np.where(x<d,1-.25*x/d,.75*np.exp(-(x-d)*9)); vib=1+.0022*np.sin(2*np.pi*5.2*x)*np.minimum(x/.3,1); ph=2*np.pi*f*np.cumsum(vib)/R
        b=np.minimum(x/.09,1); s=sum(np.sin(k*ph)*a*(b**(k*.35)) for k,a in((1,1),(2,.62),(3,.42),(4,.24),(5,.14),(6,.07)))/2.4
    elif kind=='bell': s=sum(np.sin(2*np.pi*f*k*x)*a*np.exp(-x*q) for k,a,q in((1,1,3),(2.76,.5,5),(5.4,.25,8)))/1.6; env=1
    else: s=np.sin(2*np.pi*(f*x+18*(1-np.exp(-x*22))/22*2))*np.exp(-x*6)+.25*np.random.RandomState(1).randn(m)*np.exp(-x*40); env=1
    s=s*env*v; out[i:i+m,0]+=s*(1-pan)/1.; out[i:i+m,1]+=s*(1+pan)/1.
D,A,F,G,C,E=146.83,220,174.61,196,261.63,164.81
for t,f,d in((0,D*2,.16),(.2,D*2,.10),(.32,A*2,.34),(.72,G*2,.16),(.92,A*2,.16),(1.12,D*4,.9)): note(t,f,d,.30,-.15); note(t,f/2,d,.20,.2)
for f,p in((D,-.3),(A,.3),(F*2,.1),(D*2,0)): note(1.12,f,.95,.16,p)
for t in(0,.32,.72,1.12): note(t,55,0,.55,0,'drum')
note(1.12,D*8,.6,.07,.3,'bell'); note(1.3,A*8,.5,.045,-.3,'bell')
for d,g in((.043,.22),(.071,.17),(.113,.12),(.19,.08)): k=int(d*R); out[k:]+=out[:-k][:, ::-1]*g
out[-int(.35*R):]*=np.linspace(1,0,int(.35*R))[:,None]; out*=.80/np.abs(out).max()
w=wave.open('jingle.wav','wb'); w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes((out*32767).astype('<i2').tobytes()); w.close()

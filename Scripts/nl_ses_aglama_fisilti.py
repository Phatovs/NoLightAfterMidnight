# Çocuğun ağlama döngüsünü ve annenin fısıltılarını hazırlar (kaynaklar: CREDITS_AUDIO.md).
# Girdi klasöründe 44100 Hz tek kanal wav: c.wav (684941), 377743.wav, 701052.wav
import wave,sys,numpy as np
S=44100; D=sys.argv[1]; O=sys.argv[2]
def rd(n):
    w=wave.open(f"{D}/{n}.wav"); return np.frombuffer(w.readframes(w.getnframes()),"<i2").astype(float)/32768
def wr(n,x):
    x=np.clip(x,-1,1); w=wave.open(f"{O}/{n}.wav","wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(S); w.writeframes((x*32767).astype("<i2").tobytes()); w.close()
    print(n,"%.2fs peak %.2f rms %.1f"%(len(x)/S,abs(x).max(),20*np.log10(np.sqrt((x**2).mean()))))
def filt(x,lo,hi):
    F=np.fft.rfft(x); f=np.fft.rfftfreq(len(x),1/S); g=1/(1+(lo/np.maximum(f,1))**6)/(1+(f/hi)**6); return np.fft.irfft(F*np.sqrt(g),len(x))
rng=np.random.default_rng(5)
def verb(x,t,mix):
    n=int(t*S); ir=rng.standard_normal(n)*np.exp(-6*np.arange(n)/n); ir=filt(ir,300,5000); ir/=np.sqrt((ir**2).sum())
    N=len(x)+n; w=np.fft.irfft(np.fft.rfft(x,N)*np.fft.rfft(ir,N),N); y=np.zeros(N); y[:len(x)]=x; return y+mix*w
# --- cocuk
x=rd("c"); x=filt(x,220,9000)
e=np.sqrt(np.convolve(x**2,np.ones(2205)/2205,"same")); 
end=int(28.1*S); beg=int(0.06*S)
print("uc seviyeleri",e[beg],e[end])
y=verb(x[beg:end],0.9,0.16); n=end-beg; tail=y[n:]; y=y[:n]; y[:len(tail)]+=tail      # yanki kuyrugu dongunun basina
f=int(.04*S); r=np.linspace(0,1,f); pre=x[beg-f:beg]; y[-f:]=y[-f:]*(1-r)+(pre*r)
y=np.tanh(y/abs(y).max()*1.5)/np.tanh(1.5)*0.85
m=np.sqrt((y**2).mean()); y*=min(1,10**(-15/20)/m)
wr("child_cry_loop",y); print("ek yeri farki",abs(y[0]-y[-1]))
# --- fisiltilar
a=filt(rd("377743"),450,8500); b=filt(rd("701052"),350,8000)
def fade(v,i=.35,o=.6):
    v=v.copy(); i=int(i*S); o=int(o*S); v[:i]*=np.linspace(0,1,i)**1.5; v[-o:]*=np.linspace(1,0,o)**1.5; return v
def fin(n,v,db=-20.0):
    v=v/np.sqrt((v**2).mean())*10**(db/20); p=abs(v).max(); v=np.tanh(v/.8)*.8 if p>.8 else v; wr(n,v)
def seg(v,s,t): return v[int(s*S):int(t*S)]
for k,(s,t) in enumerate(((.4,3.7),(3.6,6.6),(6.8,10.2))):
    v=fade(seg(a,s,t)); u=fade(seg(a,s,t)[::-1]); fin("mother_whisper_%d"%(k+1),verb(v+.55*u,1.3,.45))
for k,(s,t) in enumerate(((5.4,10.0),(22.0,27.6))): fin("mother_whisper_%d"%(k+4),fade(seg(b,s,t),.05,.8),-21)

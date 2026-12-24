# Canavar seslerini katman katman kurar (kaynaklar: CREDITS_AUDIO.md, hepsi CC0).
# Kullanım (numpy gerekir, ffmpeg yolu ilk argüman): nl_ses_korku.py <ffmpeg> <kaynak klasörü> <eski sesler> <çıktı klasörü> <CC0 ayak sesi klasörü=Content/Audio/NL>
import sys,wave,subprocess,numpy as np
F,D,OLD,OUT,NL=sys.argv[1:6]; S=44100; C={}; rng=np.random.default_rng(7)
def L(n):
    if n not in C:
        p={'o':OLD+'/%s.wav','n':NL+'/%s.wav'}.get(n[0],'') if n[1:2]==':' else ''
        p=p%n[2:] if p else D+'/'+n
        x=np.frombuffer(subprocess.run([F,'-v','error','-i',p,'-ac','1','-ar',str(S),'-f','f32le','-'],capture_output=True).stdout,np.float32).astype(float)
        assert len(x)>500,n; C[n]=x/np.abs(x).max()
    return C[n].copy()
CR='80-CC0-creature-SFX__%s.ogg'; C2='80-CC0-creature-sfx-2__%s.ogg'; DOG='MissLavs_Sounds__angerdog%d.ogg'; BE='beast_or_animal__%s.wav'; SL='40-cc0-water-splash-slime-sfx__slime_%02d.ogg'
def vs(x,r): p=np.arange(0,len(x)-1,r); return np.interp(p,np.arange(len(x)),x)      # yavaş + kalın
def st(x,k,n=2048):                                                                      # perde aynı, süre k katı
    h=n//4; w=np.hanning(n); x=np.pad(x,n); m=max(int((len(x)-n-h)/h*k),2); y=np.zeros(m*h+n); ph=None; om=2*np.pi*h*np.arange(n//2+1)/n
    for i in range(m):
        q=int(i*h/k); a=np.fft.rfft(w*x[q:q+n]); b=np.fft.rfft(w*x[q+h:q+h+n]); d=np.angle(b)-np.angle(a)-om; d-=2*np.pi*np.round(d/2/np.pi); ph=np.angle(a) if ph is None else ph+om+d; y[i*h:i*h+n]+=w*np.fft.irfft(np.abs(b)*np.exp(1j*ph))
    y=y[int(n*k*.9):]; return y[:len(y)-int(n*k*.6)]
def ps(x,semi): r=2**(semi/12); y=vs(st(x,r),r); return np.pad(y,(0,max(0,len(x)-len(y))))[:len(x)]
def filt(x,lo=20,hi=18000):
    X=np.fft.rfft(x); f=np.fft.rfftfreq(len(x),1/S); return np.fft.irfft(X/np.sqrt((1+(lo/np.maximum(f,1))**6)*(1+(f/hi)**6)),len(x))
def noise(n,fc): return filt(rng.standard_normal(n),1,fc)
def rough(x,f=68,d=.75):                                                                 # pürüz: çığlığı rahatsız eden hızlı titreme
    n=len(x); w=noise(n,6); w/=np.abs(w).max()+1e-9; a=np.sin(2*np.pi*np.cumsum(f*(1+.28*w))/S); return x*(1-d+d*(.5+.5*a)**1.4*1.6)
def drive(x,k): x=x/np.abs(x).max(); return np.tanh(x*k)/np.tanh(k)
def verb(x,t=1.6,mix=.3,hi=4500):
    n=int(t*S); ir=noise(n,hi)*np.exp(-6*np.arange(n)/n); ir/=np.sqrt((ir**2).sum()); N=len(x)+n; w=np.fft.irfft(np.fft.rfft(x,N)*np.fft.rfft(ir,N),N); y=np.zeros(N); y[:len(x)]=x; return y+mix*w
def env(x,a=.01,r=.15):
    x=x.copy(); i,o=min(int(a*S),len(x)),min(int(r*S),len(x)); x[:i]*=np.linspace(0,1,i); x[len(x)-o:]*=np.linspace(1,0,o)**1.5; return x
def nm(x): return x/(np.sqrt((x**2).mean())+1e-9)*.12
def mix(sec,*ls):
    y=np.zeros(int(sec*S))
    for t,db,x in ls:
        i=int(t*S); x=env(nm(x)[:max(0,len(y)-i)],.004 if t<.2 else .12,.3); y[i:i+len(x)]+=x*10**(db/20)
    return y
def sub(sec,f0,f1,dec=3.): t=np.arange(int(sec*S))/S; return np.sin(2*np.pi*np.cumsum(f1+(f0-f1)*np.exp(-t*7))/S)*np.exp(-t*dec)
def seg(x,a,b): return env(x[int(a*S):int(b*S)],.02,.1)
def loop(x,sec,f=.6):                                                                    # dikişsiz döngü
    n,k=int(sec*S),int(f*S); x=np.resize(x,n+k) if len(x)<n+k else x[:n+k]; y=x[:n].copy(); r=np.linspace(0,1,k); y[:k]=x[:k]*np.sqrt(r)+x[n:n+k]*np.sqrt(1-r); return y
def wr(n,x,db,peak=.93,fade=True):
    x=filt(x,28,16000)
    if fade: x=env(x,.003,.25)
    x=x/np.sqrt((x**2).mean())*10**(db/20); x=np.tanh(x/peak)*peak
    w=wave.open(OUT+'/%s.wav'%n,'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(S); w.writeframes((x*32767).astype('<i2').tobytes()); w.close(); print('%-20s %.2fs peak %.2f rms %.1f'%(n,len(x)/S,np.abs(x).max(),20*np.log10(np.sqrt((x**2).mean()))))
def loud(x,a,ln):                                                                        # en gürültülü ln saniye
    k=int(ln*S); c=np.concatenate(([0],np.cumsum(x**2))); i=np.argsort(-(c[k:]-c[:-k])[::2205])*2205; return env(x[i[a*20%len(i)] if a else i[0]:][:k],.03,.2)
def breath(x,n,per,depth=.9):                                                            # al - ver
    t=np.arange(n)/S; u=(t/per)%1; e=np.where(u<.42,np.sin(np.pi*np.clip(u/.42,0,1))**1.3*.65,np.where(u<.5,0,np.sin(np.pi*np.clip((u-.5)/.42,0,1))**.8)); return np.resize(x,n)*(1-depth+depth*e)
# ---------- Boğulmuş: su dolu ciğer, boğazdan gelen hırıltı
wet=np.concatenate([vs(L(CR%n),.55) for n in('burble_01','burble_02')]); throat=vs(L(BE%'Voice_3'),.72); growl=vs(L(BE%'Growl_1'),.7)
n=int(8.6*S); b=breath(throat,n,4.)*1.; 
wr('drowned_breath_loop',loop(nm(breath(throat,n,4.))+.75*nm(breath(rough(filt(np.resize(L('o:drowned_breath_loop'),n),250,5000),26,.7),n,4.))+.5*nm(breath(filt(np.resize(wet,n),120,2200),n,4.,.97))+.35*nm(breath(np.resize(growl,n),n,4.)),8.,.6),-19,fade=False)
z=vs(L('Weird__2022-09-21_The_Infested_Power_Grid_-_Zombies.wav'),.7)
wr('drowned_appear',verb(mix(4.2,(0,-3,env(z[:int(4*S)],1.2,1.5)),(.3,0,env(rough(st(L(BE%'Voice'),2.2),38,.7),.5,.8)),(.9,-4,wet),(0,-2,env(sub(4.,58,34,.6),.8,1.)),(2.3,-1,vs(L(CR%'monster_04'),.55))),1.8,.35),-17)
wr('drowned_warning',verb(mix(4.4,(0,1,env(rough(vs(L(BE%'Growl'),.62),31,.6),.8,1.)),(.2,-1,env(vs(L(C2%'monster_20'),.5),.3,.8)),(1.6,-3,env(vs(L(BE%'Voice'),.5),.2,.8)),(0,-7,env(sub(4.2,46,30,.5),1.,1.)),(1.,-3,wet),(.7,1,env(rough(st(vs(L(C2%'monster_17'),.5),1.7),42,.7),.6,1.)),(1.9,-1,rough(vs(L(C2%'human_04'),.42),55,.7))),2.2,.45),-15)
scr=mix(2.9,(0,1,rough(vs(L(C2%'monster_19'),.62),74,.8)),(.02,0,rough(vs(L(CR%'scream_01'),.52),58,.8)),(0,-1,rough(st(vs(L(C2%'human_04'),.55),1.7),83,.7)),(0,-1,loud(vs(L(DOG%3),.6),0,2.4)),(.05,-5,wet),(0,0,sub(1.6,90,36,2.5)))
wr('drowned_screech',verb(drive(scr,2.6),1.5,.25),-10.5)
wr('drowned_leave',verb(mix(3.6,(0,0,env(vs(L(DOG%5),.5)[int(1.*S):int(3.6*S)],.3,1.6)),(.2,-3,wet),(.6,-3,vs(L('40-cc0-water-splash-slime-sfx__slime_04.ogg'),.45)),(0,-2,sub(2.5,60,32,1.4))),2.,.5),-17)
wr('drowned_return',verb(mix(3.8,(0,-1,env(wet[::-1],1.,.2)),(1.3,1,rough(vs(L(CR%'howl'),.36),44,.6)),(1.4,-3,env(throat[:int(2.*S)],.3,1.))),2.6,.6),-18)
att=mix(3.,(0,2,rough(vs(L(CR%'scream_01'),.7),78,.8)),(0,1,rough(vs(L(C2%'roar_05'),.62),62,.6)),(0,0,rough(vs(L('o:mother_scream'),.66)[:int(2.6*S)],71,.8)),(0,0,loud(vs(L(DOG%6),.58),0,2.6)),(.75,-1,rough(vs(L(CR%'scream_02'),.55),88,.8)),(0,2,sub(2.,120,33,1.8)),(0,-4,L('25-CC0-bang-sfx__bang_03.ogg')),(.02,-5,wet))
wr('drowned_attack',verb(drive(att,3.2),1.2,.2),-8)
# ---------- Koşucu: köpek gibi hırlayan, uluyan
rs=mix(3.6,(0,1,rough(st(vs(L(C2%'roar_04'),.55),1.5),52,.65)),(0,0,loud(vs(L(DOG%3),.68),0,3.)),(.1,1,rough(st(vs(L(C2%'human_08'),.5),1.8),77,.8)),(.35,0,rough(vs(L(CR%'scream_02'),.48),64,.8)),(0,-1,vs(L('o:runner_scream'),.72)),(0,-1,sub(2.4,80,35,1.2)))
wr('runner_scream',verb(drive(rs,2.4),2.4,.4),-10.5)
g=np.concatenate([seg(vs(L(DOG%5),.55),.3,9.),seg(vs(L(DOG%1),.55),.5,9.)]); n=int(10.7*S)
wr('runner_chase_loop',loop(nm(rough(np.resize(g,n),29,.45))+.7*nm(breath(rough(np.resize(throat,n),24,.6),n,2.5))+.55*nm(breath(filt(np.resize(L('n:breath_panic_loop'),n),200,3500),n,2.5)),10.,.7),-17,fade=False)
wr('runner_retreat',verb(mix(4.,(0,0,env(vs(L(DOG%2),.55)[:int(3.4*S)],.1,2.)),(.5,-4,env(vs(L(C2%'grunt_07'),.45),.1,.8)),(0,-6,sub(2.5,50,30,1.))),2.5,.6),-18)
kl=mix(2.2,(0,2,rough(vs(L(C2%'roar_05'),.66),58,.6)),(0,1,loud(vs(L(DOG%4),.66),0,1.8)),(0,1,vs(L('o:kill'),.78)),(0,2,sub(1.5,130,36,2.6)),(.12,-2,vs(L('75_kemik.ogg'),.7)),(.42,-3,vs(L('75_kemik2.ogg'),.6)),(.1,-4,wet))
wr('kill',verb(drive(kl,2.8),.9,.18),-8.5)
# ---------- Anne: insan çığlığı, altında kendinden kalın ikinci ses
m=L('o:mother_scream'); ms=mix(4.4,(0,2,rough(vs(m,.84),70,.7)),(.03,0,rough(ps(vs(m,.84),-11),47,.6)),(.05,-3,vs(m,1.03)),(.5,-2,rough(st(vs(L(CR%'hurt_02'),.6),3.),81,.8)),(0,-3,sub(2.,85,38,1.6)))
wr('mother_scream',verb(drive(ms,2.4),2.8,.45),-9.5)
n=int(8.7*S); br=vs(L('n:breath_exhausted_loop'),.72)
wr('mother_run_loop',loop(nm(np.resize(br,n))+.8*nm(breath(rough(np.resize(vs(L(BE%'Voice_2'),.8),n),33,.7),n,2.9))+.45*nm(breath(filt(ps(np.resize(L('n:child_cry_loop'),n),-9),150,2500),n,2.9)),8.,.6),-18,fade=False)
for i in range(1,6):
    w=L('o:mother_whisper_%d'%i); k=len(w); y=nm(w)+.75*nm(ps(w,-7))+.4*nm(env(rough(w[::-1],36,.8),.8,.8))+.22*nm(np.resize(throat,k)); wr('mother_whisper_%d'%i,env(y,.4,.7),-20,.8)
# ---------- Kız
c=L('o:child_scream'); cs=mix(2.6,(0,2,rough(vs(c,.88),76,.7)),(.02,0,rough(ps(vs(c,.88),-12),41,.7)),(.25,-2,rough(vs(L(C2%'monster_13'),.6),66,.7)),(0,-2,rough(vs(m,1.18)[:int(2.2*S)],90,.7)),(0,0,sub(1.6,110,38,2.2)))
wr('child_scream',verb(drive(cs,2.8),1.1,.25),-8.5)
y=L('o:child_cry_loop'); k=len(y); lo=ps(y,-12); sw=.5+.5*np.sin(2*np.pi*np.arange(k)/k*3-1.6)     # döngü boyunca üç kez altından kalın bir ses çıkar
f=int(.05*S); z=nm(y)+nm(lo)*.55*sw+nm(rough(lo,34,.8))*.35*sw**2; r=np.linspace(0,1,f); z[-f:]=z[-f:]*(1-r)+z[:f][::-1]*r; wr('child_cry_loop',z,-16.5,.85,False)
# ---------- Ağır adımlar
foot=L('n:footstep'); st1=mix(.8,(0,3,vs(L(C2%'stomp_01'),.75)),(0,1,sub(.5,95,42,9.)),(.01,-3,filt(vs(foot[:int(.5*S)],.6),60,3500)),(.05,-9,vs(L('80-CC0-RPG-SFX__creature_slime_02.ogg'),.6)))
wr('monster_step',verb(st1,.5,.15),-17)
wr('monster_step_wet',verb(mix(.95,(0,2,vs(L(C2%'stomp_01'),.7)),(0,0,sub(.5,85,40,9.)),(.02,1,vs(L(SL%4),.6)),(.09,-3,vs(L(SL%1),.6)),(.01,-6,filt(vs(foot[:int(.5*S)],.55),60,2500))),.5,.15),-17)

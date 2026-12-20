import subprocess, numpy as np
W,H=960,540
def load(p):
    raw=subprocess.run(["ffmpeg","-loglevel","quiet","-i",p,"-vf",f"scale={W}:{H}","-f","rawvideo","-pix_fmt","gray","-"],capture_output=True,check=True).stdout
    a=np.frombuffer(raw,np.uint8).reshape(H,W).astype(float)
    a=a[H//4:3*H//4, W//4:3*W//4]           # central half: lens distortion small
    a-=a.mean(); return a*np.outer(np.hanning(a.shape[0]),np.hanning(a.shape[1]))
def sh(a,b):
    F=np.fft.fft2(a)*np.conj(np.fft.fft2(b)); r=np.fft.ifft2(F/(abs(F)+1e-9)).real
    y,x=np.unravel_index(np.argmax(r),r.shape); h,w=r.shape
    if x>w//2: x-=w
    if y>h//2: y-=h
    return x*2,y*2,r.max()   # in 1920x1080 pixels
d="/work/snap/"
for n,(p,q) in {"tilt +100":("g0","g1"),"tilt back":("g0","g2"),"pan +100":("g0","g3"),"pan back":("g0","g4"),"tilt +200":("g0","g5"),"tilt back200":("g0","g6")}.items():
    x,y,pk=sh(load(d+p+".jpg"),load(d+q+".jpg")); print(f"{n:12s} dx={x:5d}px dy={y:5d}px peak={pk:.3f}")

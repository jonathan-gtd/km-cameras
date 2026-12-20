import subprocess, numpy as np, sys
exec(open("/work/snap/shift.py").read().split("d=\"/work/snap/\"")[0])
d="/work/snap/"; names=["k0","k1","k2","k3","k4","k5","k6","k7"]; lab=["right","right","left","left","left","right","right"]
for i in range(len(names)-1):
    x,y,pk=sh(load(d+names[i]+".jpg"),load(d+names[i+1]+".jpg")); print(f"{names[i]}->{names[i+1]} {lab[i]:5s} dx={x:5d} dy={y:5d} peak={pk:.3f}")

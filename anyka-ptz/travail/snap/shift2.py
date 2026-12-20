import subprocess, numpy as np, sys
exec(open("/work/snap/shift.py").read().split("d=\"/work/snap/\"")[0])
d="/work/snap/"; names=["h0","h1","h2","h3","h4","h5","h6","h7"]; lab=["up","up","up","down","down","down","down"]
for i in range(len(names)-1):
    x,y,pk=sh(load(d+names[i]+".jpg"),load(d+names[i+1]+".jpg")); print(f"{names[i]}->{names[i+1]} {lab[i]:5s} dx={x:5d} dy={y:5d} peak={pk:.3f}")

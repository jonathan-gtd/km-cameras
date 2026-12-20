exec(open("/work/snap/shift.py").read().split("d=\"/work/snap/\"")[0])
import math
d="/work/snap/"
for ax in "ts":
    for i in range(7):
        a,b=f"{ax}{i}",f"{ax}{i+1}"; x,y,pk=sh(load(d+a+".jpg"),load(d+b+".jpg"))
        print(f"{a}->{b} dx={x:5d} dy={y:5d} |{math.hypot(x,y):5.0f}| peak={pk:.3f}")

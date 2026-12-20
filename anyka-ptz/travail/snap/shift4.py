exec(open("/work/snap/shift.py").read().split("d=\"/work/snap/\"")[0])
import math
d="/work/snap/"; r={}
for n,(p,q) in {"tilt1":("p0","p1"),"tilt2":("p1","p2"),"pan1":("q0","q1"),"pan2":("q1","q2")}.items():
    x,y,pk=sh(load(d+p+".jpg"),load(d+q+".jpg")); r[n]=(x,y); print(f"{n} dx={x} dy={y} peak={pk:.3f}")
t=(abs(r["tilt1"][1])+abs(r["tilt2"][1]))/2; p=(math.hypot(*r["pan1"])+math.hypot(*r["pan2"]))/2
print(f"tilt {t:.0f} px/100, pan {p:.0f} px/100, cos(depression)={p/t:.2f} -> depression {math.degrees(math.acos(min(1,p/t))):.0f} deg")
print(f"f = {t/math.radians(100*360/4096):.0f} px/rad -> HFOV(f-theta) = {math.degrees(1920/(t/math.radians(100*360/4096))):.0f} deg")

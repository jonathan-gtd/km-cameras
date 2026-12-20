exec(open("/work/snap/shift.py").read().split("d=\"/work/snap/\"")[0])
import math
d="/work/snap/"
for T in (800,1100,1400):
    t=[sh(load(d+f"g{T}{a}.jpg"),load(d+f"g{T}{b}.jpg")) for a,b in (("a","b"),("b","c"))]
    p=[sh(load(d+f"g{T}{a}.jpg"),load(d+f"g{T}{b}.jpg")) for a,b in (("d","e"),("e","f"))]
    tv=sum(abs(v[1]) for v in t)/2/60*100; pv=sum(math.hypot(v[0],v[1]) for v in p)/2/80*100
    print(f"T~{T}: tilt {tv:.0f} px/100 {[(v[0],v[1],round(v[2],2)) for v in t]}  pan {pv:.0f} px/100 {[(v[0],v[1],round(v[2],2)) for v in p]}  cos={pv/tv:.2f} depr={math.degrees(math.acos(min(1,pv/tv))):.0f}")

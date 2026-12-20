exec(open("/work/snap/shift.py").read().split("d=\"/work/snap/\"")[0])
d="/work/snap/"
for dl in (4000,7000):
    x,y,pk=sh(load(d+f"r{dl}_0.jpg"),load(d+f"r{dl}_1.jpg")); print(f"TILT_DELAY {dl}: after 5 x (down 200 + up 200): dx={x} dy={y} px peak={pk:.3f}")

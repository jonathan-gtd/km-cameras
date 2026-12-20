exec(open("/work/snap/shift.py").read().split("d=\"/work/snap/\"")[0])
d="/work/snap/"
for dl in (2500,4000):
    x,y,pk=sh(load(d+f"w{dl}_0.jpg"),load(d+f"w{dl}_1.jpg")); print(f"PAN_DELAY {dl}: after 5 x (right 300 + left 300): dx={x} dy={y} px peak={pk:.3f}")

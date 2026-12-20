exec(open("/work/snap/shift.py").read().split("d=\"/work/snap/\"")[0])
d="/work/snap/"
for i in range(8):
    x,y,pk=sh(load(d+f"u{i}.jpg"),load(d+f"u{i+1}.jpg")); print(f"tilt {1030+60*i}->{1090+60*i}: dy={y:5d} peak={pk:.3f}")

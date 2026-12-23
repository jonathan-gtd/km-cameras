# Même calcul que kmsoleil en Python (référence pour le test sous qemu)
import math, sys, time
a = [float(x) for x in sys.argv[1:]]
la0, lo = a[0], a[1]
s = a[2] if len(a) > 2 else -2
la = math.radians(la0); d = time.time() / 86400 - 10957.5; r = math.pi / 180
g = (357.529 + 0.98560028 * d) * r; q = 280.459 + 0.98564736 * d
L = (q + 1.915 * math.sin(g) + 0.020 * math.sin(2 * g)) * r; e = (23.439 - 0.00000036 * d) * r
ra = math.atan2(math.cos(e) * math.sin(L), math.cos(L)); de = math.asin(math.sin(e) * math.sin(L))
gm = 18.697374558 + 24.06570982441908 * d; ha = (gm * 15 + lo) * r - ra
h = math.asin(math.sin(la) * math.sin(de) + math.cos(la) * math.cos(de) * math.cos(ha)) / r
print(int(h < s), "%.1f" % h)

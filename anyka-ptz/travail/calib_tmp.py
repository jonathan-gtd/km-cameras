p='/work/anyka-ak3918ev300l-decloud/firmware/overlay/bin/ptz-calib'
s=open(p,encoding='utf-8').read()
rep=[
('''    v=$(sed -n "s/^$1=\([0-9]*\).*/\1/p" $CONF 2>/dev/null)
    [ -z "$v" ] && v=$(sed -n "s/^$1=\([0-9]*\).*/\1/p" $PTZ)''',
'''    v=$(sed -n "s/^$1=\([^ #]*\).*/\1/p" $CONF 2>/dev/null)
    [ -z "$v" ] && v=$(sed -n "s/^$1=\([^ #]*\).*/\1/p" $PTZ)'''),
('jog() { $PTZ rel $1 $2; $PTZ wait; }',
'''# jog AXIS N: raw stepper move, no travel limits (the limits are what we are calibrating); tilt counts up
# towards the horizon while its motor turns the "-" way
jog() {
    $PTZ stop
    if [ $1 = pan ]; then f=/tmp/ptz/pan;  n=$2;         out=$(/app/bin/stepper $(val PAN_PINS) $n $(val PAN_DELAY))
    else                  f=/tmp/ptz/tilt; n=$(( -$2 )); out=$(/app/bin/stepper $(val TILT_PINS) $n $(val TILT_DELAY)); fi
    done=$(echo "$out" | sed -n 's/.*: \(-*[0-9]*\) half-steps done/\1/p')
    [ $1 = tilt ] && done=$(( -${done:-0} ))
    echo $(( $(cat $f) + ${done:-0} )) > $f
}'''),
('''        q) jog -$STEP 0 ;;
        d) jog $STEP 0 ;;
        z) jog 0 -$STEP ;;     # raw image: tilt towards the dome axis = image up
        s) jog 0 $STEP ;;''',
'''        q) jog pan -$STEP ;;
        d) jog pan $STEP ;;
        z) jog tilt -$STEP ;;  # raw image: tilt towards the dome axis = image up
        s) jog tilt $STEP ;;'''),
('''        h) t=$($PTZ pos | cut -d, -f2); setconf TILT_H $t; setconf TILT_HOME $t; sethome; MSG="saved: horizon = tilt $t" ;;''',
'''        h) t=$($PTZ pos | cut -d, -f2); setconf TILT_H $t; setconf TILT_HOME $t; sethome
           [ $(val TILT_MAX) -lt $(( t + 76 )) ] && setconf TILT_MAX $(( t + 76 ))
           MSG="saved: horizon = tilt $t (tilt limit $(val TILT_MAX))" ;;
        e) p=$($PTZ pos | cut -d, -f1); setconf PTZ_MAX $p; MSG="saved: pan right limit = $p" ;;'''),
('''    echo "  m        here = tilt limit (furthest from the dome axis)"''',
'''    echo "  m        here = tilt limit (furthest from the dome axis)"
    echo "  e        here = pan right limit (0 = left end stop)"'''),
('''    echo "  q / d    pan  left / right          1 2 3 4   step 5 / 20 / 100 / 500"''',
'''    echo "  q / d    pan  left / right          1 2 3 4   step 5 / 20 / 100 / 500"
    echo "           (jogs ignore the limits: careful near the end stops)"'''),
]
for a,b in rep:
    assert a in s, a
    s=s.replace(a,b)
open(p,'w',encoding='utf-8',newline='\n').write(s)
print('ok')

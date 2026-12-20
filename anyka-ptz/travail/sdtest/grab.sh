set +e
rm -f /work/snap/*
for s in vs1 vs0; do
  echo "=== $s : 10 s (TCP) ==="
  timeout 25 ffmpeg -hide_banner -loglevel error -rtsp_transport tcp -i rtsp://192.168.2.182:554/$s -map 0:v:0 -t 10 -c:v copy -f hevc -y /work/snap/$s.h265
  echo "code=$? taille=$(stat -c %s /work/snap/$s.h265 2>/dev/null)"
  ffmpeg -hide_banner -loglevel error -i /work/snap/$s.h265 -frames:v 1 -update 1 -y /work/snap/$s.png
  ffprobe -hide_banner -loglevel error -count_frames -show_entries stream=codec_name,width,height,nb_read_frames -of compact /work/snap/$s.h265
done
ls -la /work/snap

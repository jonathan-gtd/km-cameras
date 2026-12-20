#!/bin/bash
# build_rtsp.sh - reconstruit le serveur RTSP a partir des sources SDK propres + nos patches
set -e
S=/work/sdk/ANYKA_130L_SDK
R=$S/platform/sample/rtsp
GCC=/opt/xt/x-tools/arm-unknown-linux-uclibcgnueabi/bin/arm-unknown-linux-uclibcgnueabi-gcc
B=/fw/build/rtsp
cd $S && git checkout -- platform/sample/rtsp/ak_rtsp_stream.c platform/sample/rtsp/ak_rtsp_server_sample.c
mkdir -p $B && cd $B && rm -f *.o ak_rtsp_server_sample
cp $R/*.c $R/*.h .
python3 /work/sdtest/patch_ov.py ak_rtsp_stream.c          # override enc_type + neutralisation codecs audio
python3 /work/sdtest/_patch_ip.py ak_rtsp_server_sample.c  # IP wlan0 au lieu de l'IP codee en dur
python3 /work/sdtest/patch_noaudio.py ak_rtsp_stream.c     # pas d'audio (piste absente du SDP)
[ "${DBG:-1}" = "1" ] && python3 /work/sdtest/patch_dbg.py ak_rtsp_stream.c ak_rtsp_server_sample.c
for f in ak_rtsp_server_sample.c ak_rtsp_stream.c aas_ini_parser.c; do
  $GCC -march=armv5te -mtune=arm926ej-s -Os -std=gnu99 -D__CHIP_AK3918EV300L_SERIES -I. -I$S/platform/include -c $f -o ${f%.c}.o
done
LIBS="-lrtsp_server -lplat_common -lplat_vi -lmpi_venc -lplat_ai -lplat_ao -lplat_vqe -lplat_vpss -lplat_isp_sdk -lplat_mem -lplat_osal -lplat_thread -lplat_log -lplat_dbg -lplat_timer -lakmedia -lakaudiofilter -lakaudiocodec -lapp_video -lapp_mem_ex -lmpi_aenc -lmpi_adec -lmpi_osd -lapp_osd_ex -lapp_its"
$GCC -march=armv5te -o ak_rtsp_server_sample *.o -L/fw/app/lib -L/fw/build/rtsplib -Wl,--start-group $LIBS -Wl,--end-group -lpthread -ldl -lm -lrt -Wl,-rpath,/app/lib
cp ak_rtsp_server_sample /work/serve/
md5sum ak_rtsp_server_sample
echo BUILD_OK

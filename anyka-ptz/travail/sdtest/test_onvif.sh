#!/bin/bash
# test_onvif.sh - run the ARM onvif_simple_server CGI under qemu with real SOAP requests
set +e
O=/tmp/repotest/out/onvif
W=/tmp/qtest/www/onvif
rm -rf /tmp/qtest && mkdir -p $W /tmp/onvif
cp $O/onvif_simple_server $W/ && cp -r $O/templates/* $W/
for s in device_service media_service media2_service deviceio_service; do ln -s onvif_simple_server $W/$s; done
IF=eth0
sed -e "s/^ifs=wlan0/ifs=$IF/" -e "s/^serial_num=SERIAL/serial_num=TEST/" -e "s/HOSTNAME/cam-test/" \
    /work/anyka-ak3918ev300l-decloud/firmware/overlay/etc/onvif_simple_server.conf > /tmp/onvif/onvif_simple_server.conf

soap() { # $1=service $2=body
  local env='<?xml version="1.0" encoding="UTF-8"?><s:Envelope xmlns:s="http://www.w3.org/2003/05/soap-envelope" xmlns:tds="http://www.onvif.org/ver10/device/wsdl" xmlns:trt="http://www.onvif.org/ver10/media/wsdl" xmlns:tr2="http://www.onvif.org/ver20/media/wsdl" xmlns:tt="http://www.onvif.org/ver10/schema"><s:Body>'"$2"'</s:Body></s:Envelope>'
  (cd $W && printf "%s" "$env" | REQUEST_METHOD=POST CONTENT_TYPE="application/soap+xml" CONTENT_LENGTH=${#env} \
     REMOTE_ADDR=127.0.0.1 qemu-arm-static ./$1 2>/dev/null)
}
echo "===== GetDeviceInformation ====="
soap device_service '<tds:GetDeviceInformation/>' | grep -oE "<tds:(Manufacturer|Model|FirmwareVersion|SerialNumber)>[^<]*" | sed 's/<tds:/  /'
echo "===== GetServices (XAddr) ====="
soap device_service '<tds:GetServices><tds:IncludeCapability>false</tds:IncludeCapability></tds:GetServices>' | grep -oE "<tds:XAddr>[^<]*" | sed 's/<tds:XAddr>/  /'
echo "===== Media2 GetProfiles ====="
soap media2_service '<tr2:GetProfiles><tr2:Type>All</tr2:Type></tr2:GetProfiles>' | grep -oE 'token="Profile_[01]"|<tt:Encoding>[^<]*|<tt:Width>[^<]*|<tt:Height>[^<]*' | sed 's/<tt:/  /' | tr '\n' ' '; echo
echo "===== Media2 GetStreamUri Profile_0 ====="
soap media2_service '<tr2:GetStreamUri><tr2:Protocol>RtspUnicast</tr2:Protocol><tr2:ProfileToken>Profile_0</tr2:ProfileToken></tr2:GetStreamUri>' | grep -oE "<tr2:Uri>[^<]*" | sed 's/<tr2:Uri>/  /'
echo "===== Media1 GetSnapshotUri ====="
soap media_service '<trt:GetSnapshotUri><trt:ProfileToken>Profile_0</trt:ProfileToken></trt:GetSnapshotUri>' | grep -oE "<tt:Uri>[^<]*" | sed 's/<tt:Uri>/  /'
echo "===== log ====="; tail -n 3 /tmp/onvif/onvif_simple_server.log 2>/dev/null

#ifndef RTSP_H
#define RTSP_H
#include <stddef.h>
#include <stdint.h>
const uint8_t *nal_suivante(const uint8_t *p, const uint8_t *fin, size_t *len, const uint8_t **apres);
int rtsp_ouvrir(const char *url, const uint8_t *sps, size_t nsps, const uint8_t *pps, size_t npps);
int rtsp_image(const uint8_t *au, size_t len, uint32_t ts);
void rtsp_fermer(void);
#endif

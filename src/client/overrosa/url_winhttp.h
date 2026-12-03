/* The HTTPS of Windows (WinHTTP) for the download from external addresses (url_fetch.h). The certificate
 * check is the one of the system. The I/O follows no redirect, keeps no cookie, sends no credentials and sends
 * no header but the ones that WinHTTP needs. This file includes windows.h, so it never includes a header of
 * the game. */
#ifndef SR_URL_WINHTTP_H
#define SR_URL_WINHTTP_H

#include "url_fetch.h"

const UrlIo *url_winhttp_io(void);

#endif /* SR_URL_WINHTTP_H */

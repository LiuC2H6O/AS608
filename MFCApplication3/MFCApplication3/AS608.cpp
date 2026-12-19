#include "pch.h"
#include "AS608.h"

#include <algorithm>

CAS608::CAS608()
    : m_hFile(INVALID_HANDLE_VALUE)
{
}

CAS608::~CAS608()
{
    Close();
}

void CAS608::EnumPorts(CStringArray& ports)
{
    ports.RemoveAll();

    // Primary source: the serial device map maintained by the OS.
    HKEY hKey = NULL;
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE,
                     _T("HARDWARE\\DEVICEMAP\\SERIALCOMM"),
                     0, KEY_READ, &hKey) == ERROR_SUCCESS)
    {
        DWORD index = 0;
        while (TRUE)
        {
            TCHAR valueName[256] = { 0 };
            TCHAR portName[64] = { 0 };
            DWORD nameLen = 256;
            DWORD portLen = sizeof(portName);
            DWORD type = 0;
            LONG rc = RegEnumValue(hKey, index++, valueName, &nameLen, NULL,
                                   &type, (BYTE*)portName, &portLen);
            if (rc != ERROR_SUCCESS)
                break;

            if (type == REG_SZ)
            {
                portName[portLen / sizeof(TCHAR)] = _T('\0');
                CString s(portName);
                s.Trim();
                if (!s.IsEmpty())
                    ports.Add(s);
            }
        }
        RegCloseKey(hKey);
    }

    // Fallback / supplement: probe COM1..COM256 via QueryDosDevice.
    for (int i = 1; i <= 256; ++i)
    {
        CString s;
        s.Format(_T("COM%d"), i);
        TCHAR buf[80] = { 0 };
        if (QueryDosDevice(s, buf, 80) != 0)
        {
            BOOL bFound = FALSE;
            for (INT_PTR k = 0; k < ports.GetSize(); ++k)
            {
                if (ports[k].CompareNoCase(s) == 0) { bFound = TRUE; break; }
            }
            if (!bFound)
                ports.Add(s);
        }
    }
}

BOOL CAS608::Open(LPCTSTR lpszPort, DWORD dwBaud)
{
    Close();

    // Windows extended COM names above COM9 need the \\.\ prefix.
    CString path;
    int n = 0;
    if (_stscanf_s(lpszPort, _T("COM%d"), &n) == 1 && n > 9)
        path.Format(_T("\\\\.\\COM%d"), n);
    else
        path = lpszPort;

    HANDLE h = CreateFile(path, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return FALSE;

    DCB dcb = { 0 };
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb))
    {
        CloseHandle(h);
        return FALSE;
    }
    dcb.BaudRate = dwBaud;
    dcb.ByteSize = 8;
    dcb.StopBits = ONESTOPBIT;
    dcb.Parity = NOPARITY;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;
    dcb.fRtsControl = RTS_CONTROL_ENABLE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fAbortOnError = FALSE;
    if (!SetCommState(h, &dcb))
    {
        CloseHandle(h);
        return FALSE;
    }

    COMMTIMEOUTS to = { 0 };
    to.ReadIntervalTimeout = 20;
    to.ReadTotalTimeoutConstant = 100;
    to.ReadTotalTimeoutMultiplier = 1;
    to.WriteTotalTimeoutConstant = 500;
    to.WriteTotalTimeoutMultiplier = 1;
    SetCommTimeouts(h, &to);

    SetupComm(h, 8192, 8192);
    PurgeComm(h, PURGE_TXCLEAR | PURGE_RXCLEAR | PURGE_TXABORT | PURGE_RXABORT);

    m_hFile = h;
    m_strPort = lpszPort;
    return TRUE;
}

void CAS608::Close()
{
    if (m_hFile != INVALID_HANDLE_VALUE)
    {
        CloseHandle(m_hFile);
        m_hFile = INVALID_HANDLE_VALUE;
    }
}

void CAS608::PurgeRx()
{
    if (IsOpen())
        PurgeComm(m_hFile, PURGE_RXCLEAR | PURGE_RXABORT);
}

BOOL CAS608::SendCommand(BYTE cmd, const BYTE* pData, WORD wDataLen)
{
    if (!IsOpen()) return FALSE;

    // len = pid(1) + cmd(1) + params(wDataLen) + checksum(2)
    WORD len = (WORD)(3 + wDataLen);
    std::vector<BYTE> frame;
    frame.reserve(12 + wDataLen);

    frame.push_back(AS608_HEAD0);
    frame.push_back(AS608_HEAD1);
    DWORD addr = AS608_DEFAULT_ADDR;
    frame.push_back((BYTE)(addr >> 24));
    frame.push_back((BYTE)(addr >> 16));
    frame.push_back((BYTE)(addr >> 8));
    frame.push_back((BYTE)(addr));
    frame.push_back(AS608_PID_COMMAND);
    frame.push_back((BYTE)(len >> 8));
    frame.push_back((BYTE)(len & 0xFF));
    frame.push_back(cmd);
    if (wDataLen > 0 && pData != NULL)
        frame.insert(frame.end(), pData, pData + wDataLen);

    WORD sum = AS608_PID_COMMAND + (len >> 8) + (len & 0xFF) + cmd;
    for (WORD i = 0; i < wDataLen; ++i)
        sum += pData[i];
    frame.push_back((BYTE)(sum >> 8));
    frame.push_back((BYTE)(sum & 0xFF));

    DWORD written = 0;
    if (!WriteFile(m_hFile, &frame[0], (DWORD)frame.size(), &written, NULL))
        return FALSE;
    return written == frame.size();
}

BOOL CAS608::WaitForBytes(DWORD dwNeed, DWORD dwTimeoutMs)
{
    DWORD start = GetTickCount();
    while (GetTickCount() - start < dwTimeoutMs)
    {
        if (!IsOpen()) return FALSE;
        DWORD dwErrors = 0;
        COMSTAT stat = { 0 };
        if (ClearCommError(m_hFile, &dwErrors, &stat) && stat.cbInQue >= dwNeed)
            return TRUE;
        Sleep(5);
    }
    return FALSE;
}

BOOL CAS608::ReadExact(BYTE* pBuf, DWORD dwLen, DWORD dwTimeoutMs)
{
    if (!WaitForBytes(dwLen, dwTimeoutMs)) return FALSE;

    DWORD got = 0;
    DWORD start = GetTickCount();
    while (got < dwLen && GetTickCount() - start < dwTimeoutMs + 200)
    {
        DWORD read = 0;
        if (ReadFile(m_hFile, pBuf + got, dwLen - got, &read, NULL) && read > 0)
        {
            got += read;
            continue;
        }
        Sleep(5);
    }
    return got == dwLen;
}

BOOL CAS608::ReadAckPacket(BYTE expectedPid, std::vector<BYTE>& payload,
                           DWORD dwTimeoutMs, BYTE* pConfirm)
{
    payload.clear();
    if (pConfirm) *pConfirm = 0xFF;

    if (!IsOpen()) return FALSE;

    // Find the EF 01 header, tolerating leading noise/stale bytes.
    BYTE b = 0;
    BOOL bFound = FALSE;
    DWORD start = GetTickCount();
    while (GetTickCount() - start < dwTimeoutMs)
    {
        if (!ReadExact(&b, 1, 50)) continue;
        if (b == AS608_HEAD0)
        {
            BYTE b1 = 0;
            if (ReadExact(&b1, 1, 50) && b1 == AS608_HEAD1)
            {
                bFound = TRUE;
                break;
            }
        }
    }
    if (!bFound) return FALSE;

    // addr(4) + pid(1) + len(2)
    BYTE hdr[7];
    if (!ReadExact(hdr, 7, dwTimeoutMs)) return FALSE;
    BYTE pid = hdr[4];
    WORD len = (WORD)((hdr[5] << 8) | hdr[6]);
    // len counts payload bytes + 2-byte checksum (pid and len itself excluded).
    if (len < 2 || len > 4096) return FALSE;

    DWORD payloadLen = len - 2;
    std::vector<BYTE> frame;
    frame.push_back(AS608_HEAD0);
    frame.push_back(AS608_HEAD1);
    frame.insert(frame.end(), hdr, hdr + 7);

    std::vector<BYTE> body(payloadLen + 2);
    if (!ReadExact(&body[0], (DWORD)body.size(), dwTimeoutMs)) return FALSE;
    frame.insert(frame.end(), body.begin(), body.end());

    // checksum from pid through end of payload (frame[6] .. frame[6+2+payloadLen-1])
    WORD calc = 0;
    for (size_t i = 6; i < frame.size() - 2; ++i)
        calc += frame[i];
    WORD recv = (WORD)((body[payloadLen] << 8) | body[payloadLen + 1]);
    if (calc != recv) return FALSE;

    payload.assign(body.begin(), body.begin() + payloadLen);

    BYTE confirm = payload.empty() ? 0xFF : payload[0];
    if (pConfirm) *pConfirm = confirm;

    if (pid != expectedPid) return FALSE;
    if (confirm != AS608_OK) return FALSE;
    return TRUE;
}

BOOL CAS608::ReadSysPara(AS608_SYS_PARA& para, BYTE* pConfirm)
{
    ZeroMemory(&para, sizeof(para));
    PurgeRx();
    if (!SendCommand(AS608_CMD_READSYSPARA)) return FALSE;

    std::vector<BYTE> payload;
    BYTE confirm = 0xFF;
    if (!ReadAckPacket(AS608_PID_ACK, payload, 2000, &confirm))
    {
        if (pConfirm) *pConfirm = confirm;
        return FALSE;
    }

    // ACK payload: [0]=confirm, [1..16]=16 system parameter bytes.
    if (payload.size() < 17)
    {
        if (pConfirm) *pConfirm = 0xFF;
        return FALSE;
    }
    const BYTE* p = &payload[1];

    para.dwAddr = ((DWORD)p[8] << 24) | ((DWORD)p[9] << 16) |
                  ((DWORD)p[10] << 8) | (DWORD)p[11];
    para.wStatus = (WORD)((p[0] << 8) | p[1]);
    para.wModel = (WORD)((p[2] << 8) | p[3]);
    para.wCapacity = (WORD)((p[4] << 8) | p[5]);
    para.bySecurity = p[7];                       // level word low byte at offset 7
    WORD pktCode = (WORD)((p[12] << 8) | p[13]);
    para.wPacketSize = (WORD)(32 << (pktCode & 0x03));
    para.wBaudN = (WORD)((p[14] << 8) | p[15]);
    para.dwBaud = para.wBaudN * 9600UL;

    if (pConfirm) *pConfirm = AS608_OK;
    return TRUE;
}

void CAS608::GetImage(AS608_GET_RESULT& result)
{
    result.byConfirm = 0xFF;
    result.strError.Empty();

    if (!IsOpen())
    {
        result.strError = _T("Device not open.");
        return;
    }

    PurgeRx();
    if (!SendCommand(AS608_CMD_GETIMAGE))
    {
        result.strError = _T("Failed to send GetImage command.");
        return;
    }

    // Wait up to 15 s for a finger.
    BYTE confirm = 0xFF;
    std::vector<BYTE> payload;
    if (!ReadAckPacket(AS608_PID_ACK, payload, 15000, &confirm))
    {
        if (confirm == 0xFF)
            result.strError = _T("GetImage timeout (no finger detected).");
        else if (confirm == AS608_ERR_NOFINGER)
            result.strError = _T("No finger detected.");
        else if (confirm == AS608_ERR_FAIL)
            result.strError = _T("Image capture failed.");
        else
            result.strError = _T("GetImage failed or bad checksum.");
        result.byConfirm = confirm;
        return;
    }

    result.byConfirm = AS608_OK;
}

void CAS608::UpImage(AS608_IMG_RESULT& result, WORD wPacketSizeHint)
{
    result.byConfirm = 0xFF;
    result.dwPackets = 0;
    result.image.clear();
    result.strError.Empty();

    if (!IsOpen())
    {
        result.strError = _T("Device not open.");
        return;
    }

    PurgeRx();
    if (!SendCommand(AS608_CMD_UPIMAGE))
    {
        result.strError = _T("Failed to send UpImage command.");
        return;
    }

    // Stage 1: ACK packet.
    BYTE confirm = 0xFF;
    std::vector<BYTE> ack;
    if (!ReadAckPacket(AS608_PID_ACK, ack, 5000, &confirm))
    {
        if (confirm == 0x0F)
            result.strError = _T("No valid image in buffer. Run GetImage first.");
        else if (confirm == 0xFF)
            result.strError = _T("UpImage ACK timeout.");
        else
            result.strError = _T("UpImage failed or bad checksum.");
        result.byConfirm = confirm;
        return;
    }
    result.byConfirm = AS608_OK;

    // Stage 2: data packets, pid = 0x02 (more) or 0x08 (last).
    // Packet: EF01 addr(4) pid(1) len(2) data(len-3) cksum(2)
    std::vector<BYTE> packed;
    packed.reserve(AS608_IMG_PACKED_BYTES);

    DWORD start = GetTickCount();
    while (GetTickCount() - start < 20000)
    {
        // header
        BYTE b = 0;
        if (!ReadExact(&b, 1, 3000)) break;
        if (b != AS608_HEAD0) continue;
        BYTE b1 = 0;
        if (!ReadExact(&b1, 1, 500) || b1 != AS608_HEAD1) continue;

        BYTE hdr[7];
        if (!ReadExact(hdr, 7, 1000)) break;
        BYTE pid = hdr[4];
        WORD len = (WORD)((hdr[5] << 8) | hdr[6]);
        if (len < 2 || len > 4096) break;

        DWORD dataLen = len - 2;
        if (dataLen == 0 || packed.size() + dataLen > AS608_IMG_PACKED_BYTES + 512)
            break;

        std::vector<BYTE> frame;
        frame.push_back(AS608_HEAD0);
        frame.push_back(AS608_HEAD1);
        frame.insert(frame.end(), hdr, hdr + 7);

        std::vector<BYTE> body(dataLen + 2);
        if (!ReadExact(&body[0], (DWORD)body.size(), 1000)) break;
        frame.insert(frame.end(), body.begin(), body.end());

        WORD calc = 0;
        for (size_t i = 6; i < frame.size() - 2; ++i)
            calc += frame[i];
        WORD recv = (WORD)((body[dataLen] << 8) | body[dataLen + 1]);
        if (calc != recv) break; // corrupt packet: stop gracefully

        packed.insert(packed.end(), body.begin(), body.begin() + dataLen);
        ++result.dwPackets;

        if (pid == AS608_PID_END)
            break; // last packet
        if (pid != AS608_PID_DATA)
            break; // unexpected pid
    }

    if (packed.size() < AS608_IMG_PACKED_BYTES)
    {
        result.strError.Format(_T("Incomplete image: %u / %u bytes (%u packets)."),
                               (DWORD)packed.size(), (DWORD)AS608_IMG_PACKED_BYTES,
                               result.dwPackets);
        return;
    }

    // Expand 4-bit packed data: high nibble = even pixel, low nibble = odd pixel.
    result.image.resize(AS608_IMG_W * AS608_IMG_H);
    for (DWORD i = 0; i < (DWORD)AS608_IMG_PACKED_BYTES; ++i)
    {
        BYTE b = packed[i];
        result.image[2 * i]     = (BYTE)((b & 0xF0));        // 0..240
        result.image[2 * i + 1] = (BYTE)((b & 0x0F) << 4);   // 0..240
    }
}

// ---- Image similarity (position-tolerant) --------------------------------
// Fingerprint ridges are dark. Binarize each image with an Otsu threshold,
// then find the best Dice coefficient over a small translation search. This
// tolerates the small positional shift between two presses of the same finger.

static BYTE OtsuThreshold(const std::vector<BYTE>& img)
{
    DWORD hist[256] = { 0 };
    for (size_t i = 0; i < img.size(); ++i) ++hist[img[i]];

    DWORD total = (DWORD)img.size();
    DWORD sumAll = 0;
    for (int t = 0; t < 256; ++t) sumAll += (DWORD)t * hist[t];

    DWORD sumB = 0, wB = 0;
    double maxBetween = -1.0;
    BYTE best = 100;
    for (int t = 0; t < 256; ++t)
    {
        wB += hist[t];
        if (wB == 0) continue;
        DWORD wF = total - wB;
        if (wF == 0) break;
        sumB += (DWORD)t * hist[t];
        double mB = (double)sumB / wB;
        double mF = (double)(sumAll - sumB) / wF;
        double between = (double)wB * wF * (mB - mF) * (mB - mF);
        if (between > maxBetween) { maxBetween = between; best = (BYTE)t; }
    }
    return best;
}

int CAS608_Similarity(const std::vector<BYTE>& a, const std::vector<BYTE>& b)
{
    const int W = AS608_IMG_W;
    const int H = AS608_IMG_H;
    const int N = W * H;
    if ((int)a.size() != N || (int)b.size() != N) return 0;

    BYTE thA = OtsuThreshold(a);
    BYTE thB = OtsuThreshold(b);

    // Ridges (dark pixels) = foreground. Add a small margin so near-gray pixels
    // do not flip noise into foreground.
    std::vector<BYTE> ba(N), bb(N);
    for (int i = 0; i < N; ++i)
    {
        ba[i] = (a[i] + 6 < thA) ? 1 : 0;
        bb[i] = (b[i] + 6 < thB) ? 1 : 0;
    }

    // Translation search: same finger pressed twice shifts by a few pixels.
    // Search dx,dy in [-8,8] in steps of 2; compute Dice over the overlap.
    const int MAX_SHIFT = 8;
    const int STEP = 2;          // sample every other pixel for speed
    double bestDice = 0.0;

    for (int dy = -MAX_SHIFT; dy <= MAX_SHIFT; dy += 2)
    {
        for (int dx = -MAX_SHIFT; dx <= MAX_SHIFT; dx += 2)
        {
            DWORD inter = 0, countA = 0, countB = 0;
            for (int y = 0; y < H; y += STEP)
            {
                int y2 = y + dy;
                if (y2 < 0 || y2 >= H) continue;
                const BYTE* rowA = &ba[y * W];
                const BYTE* rowB = &bb[y2 * W];
                for (int x = 0; x < W; x += STEP)
                {
                    int x2 = x + dx;
                    if (x2 < 0 || x2 >= W) continue;
                    BYTE va = rowA[x];
                    BYTE vb = rowB[x2];
                    countA += va;
                    countB += vb;
                    inter += (va & vb);
                }
            }
            DWORD denom = countA + countB;
            if (denom == 0) continue; // both empty -> no information, skip
            double dice = 2.0 * inter / denom;
            if (dice > bestDice) bestDice = dice;
        }
    }

    int pct = (int)(bestDice * 100.0 + 0.5);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    return pct;
}

BOOL CAS608_SaveGrayBMP(LPCTSTR lpszPath, const std::vector<BYTE>& image, int w, int h)
{
    if (lpszPath == NULL || w <= 0 || h <= 0 ||
        image.size() < (size_t)(w * h))
        return FALSE;

    // 8-bit grayscale BMP: 14-byte file header + 40-byte info header +
    // 256-entry palette + pixel rows (bottom-up, DWORD-aligned).
    const DWORD bytesPerLine = ((DWORD)w + 3) & ~3u;
    const DWORD imageSize = bytesPerLine * (DWORD)h;
    const DWORD paletteSize = 256 * sizeof(RGBQUAD);
    const DWORD offsetPixels = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + paletteSize;
    const DWORD fileSize = offsetPixels + imageSize;

    std::vector<BYTE> file(fileSize, 0);

    BITMAPFILEHEADER* pfh = (BITMAPFILEHEADER*)&file[0];
    pfh->bfType = 0x4D42; // 'BM'
    pfh->bfSize = fileSize;
    pfh->bfReserved1 = 0;
    pfh->bfReserved2 = 0;
    pfh->bfOffBits = offsetPixels;

    BITMAPINFOHEADER* pih = (BITMAPINFOHEADER*)&file[sizeof(BITMAPFILEHEADER)];
    pih->biSize = sizeof(BITMAPINFOHEADER);
    pih->biWidth = w;
    pih->biHeight = h;              // positive => bottom-up rows
    pih->biPlanes = 1;
    pih->biBitCount = 8;
    pih->biCompression = BI_RGB;
    pih->biSizeImage = imageSize;
    pih->biXPelsPerMeter = 0;
    pih->biYPelsPerMeter = 0;
    pih->biClrUsed = 256;
    pih->biClrImportant = 256;

    RGBQUAD* pal = (RGBQUAD*)&file[sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER)];
    for (int i = 0; i < 256; ++i)
    {
        pal[i].rgbBlue = (BYTE)i;
        pal[i].rgbGreen = (BYTE)i;
        pal[i].rgbRed = (BYTE)i;
        pal[i].rgbReserved = 0;
    }

    BYTE* pixels = &file[offsetPixels];
    for (int y = 0; y < h; ++y)
    {
        // BMP rows are bottom-up; our image is top-down.
        const BYTE* src = &image[(size_t)(h - 1 - y) * w];
        memcpy(pixels + (size_t)y * bytesPerLine, src, w);
    }

    HANDLE hFile = CreateFile(lpszPath, GENERIC_WRITE, 0, NULL,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE)
        return FALSE;

    DWORD written = 0;
    BOOL ok = WriteFile(hFile, &file[0], fileSize, &written, NULL) &&
              (written == fileSize);
    CloseHandle(hFile);
    return ok;
}

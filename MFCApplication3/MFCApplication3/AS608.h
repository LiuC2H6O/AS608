#pragma once

#include <vector>

// AS608 / ZFM-20 fingerprint module protocol over UART.
// Packet layout:
//   EF 01 | addr(4) | pid(1) | len(2) | payload | checksum(2)
//   len counts bytes from pid..checksum inclusive (= payload size + 3).
//   checksum = sum of all bytes from pid through end of payload, high byte first.

#define AS608_HEAD0        0xEF
#define AS608_HEAD1        0x01
#define AS608_DEFAULT_ADDR 0xFFFFFFFF

// Package identifiers
#define AS608_PID_COMMAND  0x01
#define AS608_PID_DATA     0x02
#define AS608_PID_END      0x08
#define AS608_PID_ACK      0x07

// Command codes
#define AS608_CMD_GETIMAGE     0x01
#define AS608_CMD_GENCHAR      0x02
#define AS608_CMD_MATCH        0x03
#define AS608_CMD_SEARCH       0x04
#define AS608_CMD_REGMODEL     0x05
#define AS608_CMD_STORECHAR    0x06
#define AS608_CMD_LOADCHAR     0x07
#define AS608_CMD_UPCHAR       0x08
#define AS608_CMD_DOWNCHAR     0x09
#define AS608_CMD_UPIMAGE      0x0A
#define AS608_CMD_DOWNIMAGE    0x0B
#define AS608_CMD_DELETECHAR   0x0C
#define AS608_CMD_EMPTY        0x0D
#define AS608_CMD_SETSYSPARA   0x0E
#define AS608_CMD_READSYSPARA  0x0F
#define AS608_CMD_VFYPWD       0x13

// Confirmation codes
#define AS608_OK               0x00
#define AS608_ERR_NOFINGER     0x02
#define AS608_ERR_FAIL         0x03

// Image geometry (raw 4-bit packed stream is 36864 bytes; expanded to 256x288 8-bit)
#define AS608_IMG_W            256
#define AS608_IMG_H            288
#define AS608_IMG_PACKED_BYTES (AS608_IMG_W * AS608_IMG_H / 2)

// System parameters returned by ReadSysPara
struct AS608_SYS_PARA
{
    DWORD dwAddr;       // chip address, default 0xFFFFFFFF
    WORD  wStatus;      // status register
    WORD  wModel;       // sensor type
    WORD  wCapacity;    // fingerprint capacity, e.g. 300
    BYTE  bySecurity;   // security level 1..5
    WORD  wPacketSize;  // 32/64/128/256
    WORD  wBaudN;       // baud coefficient N, baud = N * 9600
    DWORD dwBaud;       // baud = N * 9600
};

// Result of a GetImage operation
struct AS608_GET_RESULT
{
    BYTE byConfirm;     // 0 = ok, 2 = no finger, 3 = fail, 0xFF = timeout
    CString strError;   // human readable error/timeout text
};

// Result of an UpImage operation
struct AS608_IMG_RESULT
{
    BYTE  byConfirm;
    DWORD dwPackets;          // number of data/end packets received
    std::vector<BYTE> image;  // 256*288 8-bit grayscale, row-major
    CString strError;

    // Auto-compare fields (filled when a first image already exists)
    BOOL  bCompared;          // TRUE if compared with the first uploaded image
    int   nSimilarity;        // 0..100 percent (meaningful when bCompared)
    BOOL  bPass;              // nSimilarity >= threshold (meaningful when bCompared)
};

// Compute a position-tolerant similarity percentage (0..100) between two
// 256x288 8-bit grayscale fingerprint images. Uses Otsu-like binarization
// plus a small translation search and the Dice coefficient.
int CAS608_Similarity(const std::vector<BYTE>& a, const std::vector<BYTE>& b);

// Save an 8-bit grayscale image (w*h bytes, row-major, top-down) as a
// standard 8-bit grayscale BMP file. Returns TRUE on success.
BOOL CAS608_SaveGrayBMP(LPCTSTR lpszPath, const std::vector<BYTE>& image, int w, int h);

class CAS608
{
public:
    CAS608();
    ~CAS608();

    // Enumerate COM ports from HKLM\HARDWARE\DEVICEMAP\SERIALCOMM
    static void EnumPorts(CStringArray& ports);

    BOOL Open(LPCTSTR lpszPort, DWORD dwBaud);
    void Close();
    BOOL IsOpen() const { return m_hFile != INVALID_HANDLE_VALUE; }
    CString PortName() const { return m_strPort; }

    // Flush any stale bytes in the receive queue.
    void PurgeRx();

    // Read system parameters. Returns TRUE only on a valid ACK with confirm==0.
    BOOL ReadSysPara(AS608_SYS_PARA& para, BYTE* pConfirm = NULL);

    // Detect finger and capture image into the module's ImageBuffer.
    // Long timeout: waits for a finger to be placed.
    void GetImage(AS608_GET_RESULT& result);

    // Upload the captured image from ImageBuffer to PC.
    // Uses the module's current packet size; caller can pass a hint if known.
    void UpImage(AS608_IMG_RESULT& result, WORD wPacketSizeHint = 128);

private:
    // Send a command packet (pid=0x01). pData may be NULL.
    BOOL SendCommand(BYTE cmd, const BYTE* pData = NULL, WORD wDataLen = 0);

    // Read one full packet with the given pid filter.
    // Returns TRUE if a packet with matching pid, valid checksum and confirm==0 was read.
    BOOL ReadAckPacket(BYTE expectedPid, std::vector<BYTE>& payload,
                       DWORD dwTimeoutMs, BYTE* pConfirm = NULL);

    // Read raw bytes with a timeout (uses ClearCommError polling).
    BOOL ReadExact(BYTE* pBuf, DWORD dwLen, DWORD dwTimeoutMs);

    // Wait until at least dwNeed bytes are queued, or timeout.
    BOOL WaitForBytes(DWORD dwNeed, DWORD dwTimeoutMs);

    HANDLE m_hFile;
    CString m_strPort;
};

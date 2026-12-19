
// MFCApplication3Dlg.cpp : implementation file
//

#include "pch.h"
#include "framework.h"
#include "MFCApplication3.h"
#include "MFCApplication3Dlg.h"
#include "afxdialogex.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif


// CAboutDlg dialog used for App About

class CAboutDlg : public CDialogEx
{
public:
    CAboutDlg();

#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_ABOUTBOX };
#endif

protected:
    virtual void DoDataExchange(CDataExchange* pDX);

protected:
    DECLARE_MESSAGE_MAP()
};

CAboutDlg::CAboutDlg() : CDialogEx(IDD_ABOUTBOX)
{
}

void CAboutDlg::DoDataExchange(CDataExchange* pDX)
{
    CDialogEx::DoDataExchange(pDX);
}

BEGIN_MESSAGE_MAP(CAboutDlg, CDialogEx)
END_MESSAGE_MAP()


// CMFCApplication3Dlg

CMFCApplication3Dlg::CMFCApplication3Dlg(CWnd* pParent /*=nullptr*/)
    : CDialogEx(IDD_MFCAPPLICATION3_DIALOG, pParent)
    , m_bOpened(FALSE)
    , m_bBusy(FALSE)
    , m_pThread(NULL)
    , m_bHasFirstImage(FALSE)
    , m_bHasComparison(FALSE)
    , m_lastSimilarity(0)
    , m_lastPass(FALSE)
{
    m_hIcon = AfxGetApp()->LoadIcon(IDR_MAINFRAME);
}

void CMFCApplication3Dlg::DoDataExchange(CDataExchange* pDX)
{
    CDialogEx::DoDataExchange(pDX);
    DDX_Control(pDX, IDC_COMBO_PORT, m_comboPort);
    DDX_Control(pDX, IDC_COMBO_BAUD, m_comboBaud);
    DDX_Control(pDX, IDC_COMBO_PACKET, m_comboPacket);
    DDX_Control(pDX, IDC_COMBO_SECURITY, m_comboSecurity);
    DDX_Control(pDX, IDC_FINGERPRINT_PIC, m_fpView);
    DDX_Control(pDX, IDC_LOG_LIST, m_logList);
    DDX_Text(pDX, IDC_INFO_VOLUME, m_strVolume);
    DDX_Text(pDX, IDC_INFO_BAUD, m_strBaud);
    DDX_Text(pDX, IDC_INFO_PACKET, m_strPacket);
    DDX_Text(pDX, IDC_INFO_SECURITY, m_strSecurity);
}

BEGIN_MESSAGE_MAP(CMFCApplication3Dlg, CDialogEx)
    ON_WM_SYSCOMMAND()
    ON_WM_PAINT()
    ON_WM_QUERYDRAGICON()
    ON_WM_DESTROY()
    ON_BN_CLICKED(IDCANCEL, &CMFCApplication3Dlg::OnBnClickedCancel)
    ON_BN_CLICKED(IDC_BTN_OPEN, &CMFCApplication3Dlg::OnBnClickedBtnOpen)
    ON_BN_CLICKED(IDC_BTN_CLOSE, &CMFCApplication3Dlg::OnBnClickedBtnClose)
    ON_BN_CLICKED(IDC_BTN_GETIMAGE, &CMFCApplication3Dlg::OnBnClickedBtnGetimage)
    ON_BN_CLICKED(IDC_BTN_UPIMAGE, &CMFCApplication3Dlg::OnBnClickedBtnUpimage)
    ON_CBN_DROPDOWN(IDC_COMBO_PORT, &CMFCApplication3Dlg::OnCbnDropdownComboPort)
    ON_MESSAGE(WM_AS608_GETIMAGE_DONE, &CMFCApplication3Dlg::OnGetImageDone)
    ON_MESSAGE(WM_AS608_UPIMAGE_DONE, &CMFCApplication3Dlg::OnUpImageDone)
    ON_MESSAGE(WM_AS608_LOG, &CMFCApplication3Dlg::OnLogMessage)
END_MESSAGE_MAP()


// CMFCApplication3Dlg message handlers

BOOL CMFCApplication3Dlg::OnInitDialog()
{
    CDialogEx::OnInitDialog();

    ASSERT((IDM_ABOUTBOX & 0xFFF0) == IDM_ABOUTBOX);
    ASSERT(IDM_ABOUTBOX < 0xF000);
    CMenu* pSysMenu = GetSystemMenu(FALSE);
    if (pSysMenu != nullptr)
    {
        BOOL bNameValid;
        CString strAboutMenu;
        bNameValid = strAboutMenu.LoadString(IDS_ABOUTBOX);
        ASSERT(bNameValid);
        if (!strAboutMenu.IsEmpty())
        {
            pSysMenu->AppendMenu(MF_SEPARATOR);
            pSysMenu->AppendMenu(MF_STRING, IDM_ABOUTBOX, strAboutMenu);
        }
    }

    SetIcon(m_hIcon, TRUE);
    SetIcon(m_hIcon, FALSE);

    // Initialize common controls for the report-mode list view.
    INITCOMMONCONTROLSEX icex = { 0 };
    icex.dwSize = sizeof(icex);
    icex.dwICC = ICC_LISTVIEW_CLASSES;
    InitCommonControlsEx(&icex);

    // Log list: two columns, Time + Message.
    m_logList.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
    m_logList.InsertColumn(0, _T("Time"), LVCFMT_LEFT, 70);
    m_logList.InsertColumn(1, _T("Message"), LVCFMT_LEFT, 248);

    InitCombos();
    ClearHardwareInfo();

    AddLog(_T("Program started."));
    EnumeratePorts();

    return TRUE;
}

void CMFCApplication3Dlg::InitCombos()
{
    // Baud rates supported by AS608 (N * 9600)
    const int bauds[] = { 9600, 19200, 38400, 57600, 115200 };
    for (int i = 0; i < 5; ++i)
    {
        CString s;
        s.Format(_T("%d"), bauds[i]);
        int idx = m_comboBaud.AddString(s);
        if (bauds[i] == 115200) m_comboBaud.SetCurSel(idx);
    }

    // Packet sizes (bytes)
    const int packets[] = { 32, 64, 128, 256 };
    for (int i = 0; i < 4; ++i)
    {
        CString s;
        s.Format(_T("%d"), packets[i]);
        int idx = m_comboPacket.AddString(s);
        if (packets[i] == 256) m_comboPacket.SetCurSel(idx);
    }

    // Security levels 1..5
    for (int i = 1; i <= 5; ++i)
    {
        CString s;
        s.Format(_T("%d"), i);
        int idx = m_comboSecurity.AddString(s);
        if (i == 3) m_comboSecurity.SetCurSel(idx);
    }
}

void CMFCApplication3Dlg::EnumeratePorts()
{
    CStringArray ports;
    CAS608::EnumPorts(ports);

    // Remember the current selection so a dropdown re-scan does not reset it.
    CString strPrev;
    int nPrev = m_comboPort.GetCurSel();
    if (nPrev != CB_ERR)
        m_comboPort.GetLBText(nPrev, strPrev);

    m_comboPort.ResetContent();
    for (INT_PTR i = 0; i < ports.GetSize(); ++i)
    {
        int idx = m_comboPort.AddString(ports[i]);
        if (!strPrev.IsEmpty() && ports[i].CompareNoCase(strPrev) == 0)
            m_comboPort.SetCurSel(idx);
        else if (strPrev.IsEmpty() && ports[i].CompareNoCase(_T("COM4")) == 0)
            m_comboPort.SetCurSel(idx);
    }

    if (m_comboPort.GetCurSel() == CB_ERR && m_comboPort.GetCount() > 0)
        m_comboPort.SetCurSel(0);

    // Make the empty case loud and clear instead of silently showing a blank list.
    if (ports.GetSize() == 0)
        AddLog(_T("No COM port found. Connect the sensor (USB-serial) and click the port dropdown to rescan."));
}

void CMFCApplication3Dlg::OnCbnDropdownComboPort()
{
    // Rescan every time the user opens the dropdown, so a freshly plugged-in
    // device shows up without restarting the app.
    EnumeratePorts();
}

void CMFCApplication3Dlg::OnSysCommand(UINT nID, LPARAM lParam)
{
    if ((nID & 0xFFF0) == IDM_ABOUTBOX)
    {
        CAboutDlg dlgAbout;
        dlgAbout.DoModal();
    }
    else
    {
        CDialogEx::OnSysCommand(nID, lParam);
    }
}

void CMFCApplication3Dlg::OnPaint()
{
    if (IsIconic())
    {
        CPaintDC dc(this);
        SendMessage(WM_ICONERASEBKGND, reinterpret_cast<WPARAM>(dc.GetSafeHdc()), 0);
        int cxIcon = GetSystemMetrics(SM_CXICON);
        int cyIcon = GetSystemMetrics(SM_CYICON);
        CRect rect;
        GetClientRect(&rect);
        int x = (rect.Width() - cxIcon + 1) / 2;
        int y = (rect.Height() - cyIcon + 1) / 2;
        dc.DrawIcon(x, y, m_hIcon);
    }
    else
    {
        CDialogEx::OnPaint();
    }
}

HCURSOR CMFCApplication3Dlg::OnQueryDragIcon()
{
    return static_cast<HCURSOR>(m_hIcon);
}

void CMFCApplication3Dlg::OnDestroy()
{
    // Wait for any running worker thread before the dialog goes away.
    if (m_pThread != NULL)
    {
        WaitForSingleObject(m_pThread->m_hThread, INFINITE);
        delete m_pThread;   // m_bAutoDelete was set to FALSE
        m_pThread = NULL;
    }
    if (m_sensor.IsOpen())
        m_sensor.Close();
    CDialogEx::OnDestroy();
}

void CMFCApplication3Dlg::AddLog(LPCTSTR lpszMessage)
{
    CString time;
    SYSTEMTIME st;
    GetLocalTime(&st);
    time.Format(_T("%02d:%02d:%02d"), st.wHour, st.wMinute, st.wSecond);

    int row = m_logList.InsertItem(m_logList.GetItemCount(), time);
    m_logList.SetItemText(row, 1, lpszMessage);
    m_logList.EnsureVisible(row, FALSE);
}

LRESULT CMFCApplication3Dlg::OnLogMessage(WPARAM /*wParam*/, LPARAM lParam)
{
    CString* pMsg = (CString*)lParam;
    if (pMsg != NULL)
    {
        AddLog(*pMsg);
        delete pMsg;
    }
    return 0;
}

CString CMFCApplication3Dlg::SaveImageToDisk(const std::vector<BYTE>& image, LPCTSTR lpszTag)
{
    // Resolve the folder: <exe directory>\Fingerprints
    TCHAR exePath[MAX_PATH] = { 0 };
    GetModuleFileName(NULL, exePath, MAX_PATH);
    CString dir(exePath);
    int slash = dir.ReverseFind(_T('\\'));
    if (slash >= 0)
        dir = dir.Left(slash);
    dir += _T("\\Fingerprints");

    if (GetFileAttributes(dir) == INVALID_FILE_ATTRIBUTES)
        CreateDirectory(dir, NULL);

    // Timestamp + milliseconds to avoid collisions on rapid captures.
    SYSTEMTIME st;
    GetLocalTime(&st);
    CString name;
    name.Format(_T("%s_%04d%02d%02d_%02d%02d%02d_%03d.bmp"),
                lpszTag, st.wYear, st.wMonth, st.wDay,
                st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);

    CString full = dir + _T("\\") + name;
    if (CAS608_SaveGrayBMP(full, image, AS608_IMG_W, AS608_IMG_H))
        return full;

    CString fail;
    fail.Format(_T("BMP save failed: %s"), full);
    AddLog(fail);
    return CString();
}

void CMFCApplication3Dlg::SetBusy(BOOL bBusy)
{
    m_bBusy = bBusy;
    GetDlgItem(IDC_BTN_OPEN)->EnableWindow(!bBusy && !m_bOpened);
    GetDlgItem(IDC_BTN_CLOSE)->EnableWindow(!bBusy && m_bOpened);
    GetDlgItem(IDC_BTN_GETIMAGE)->EnableWindow(!bBusy && m_bOpened);
    GetDlgItem(IDC_BTN_UPIMAGE)->EnableWindow(!bBusy && m_bOpened);
    GetDlgItem(IDC_COMBO_PORT)->EnableWindow(!bBusy && !m_bOpened);
    GetDlgItem(IDC_COMBO_BAUD)->EnableWindow(!bBusy && !m_bOpened);
    GetDlgItem(IDOK)->EnableWindow(!bBusy);
    GetDlgItem(IDCANCEL)->EnableWindow(!bBusy);
}

void CMFCApplication3Dlg::UpdateHardwareInfo(const AS608_SYS_PARA& para)
{
    CString s;
    s.Format(_T("%d"), para.wCapacity);
    m_strVolume = s;
    s.Format(_T("%d"), para.dwBaud);
    m_strBaud = s;
    s.Format(_T("%d"), para.wPacketSize);
    m_strPacket = s;
    s.Format(_T("%d"), para.bySecurity);
    m_strSecurity = s;
    UpdateData(FALSE);
}

void CMFCApplication3Dlg::ClearHardwareInfo()
{
    m_strVolume = _T("-");
    m_strBaud = _T("-");
    m_strPacket = _T("-");
    m_strSecurity = _T("-");
    UpdateData(FALSE);
}

void CMFCApplication3Dlg::GetErrorText(BYTE confirm, const CString& fallback, CString& out)
{
    switch (confirm)
    {
    case 0x01: out = _T("Error: packet receive error."); break;
    case 0x02: out = _T("Error: no finger detected."); break;
    case 0x03: out = _T("Error: fingerprint entry failed."); break;
    case 0x0F: out = _T("Error: no valid image in buffer."); break;
    case 0xFF: out = fallback; break;
    default:
        out.Format(_T("Error: module returned 0x%02X."), confirm);
        break;
    }
}

void CMFCApplication3Dlg::OnBnClickedBtnOpen()
{
    if (m_bBusy || m_bOpened) return;

    CString strPort;
    m_comboPort.GetLBText(m_comboPort.GetCurSel(), strPort);
    if (strPort.IsEmpty())
    {
        AddLog(_T("No COM port selected."));
        MessageBox(_T("No COM port available.\n\nConnect the AS608 sensor via USB-serial and make sure its driver is installed. Then click the port dropdown to rescan.\n\nIf the sensor is already connected, check Device Manager > Ports (COM & LPT) to confirm the driver loaded."),
                   _T("AS608 Sensor"), MB_ICONWARNING | MB_OK);
        return;
    }

    CString strBaud;
    m_comboBaud.GetLBText(m_comboBaud.GetCurSel(), strBaud);
    DWORD dwBaud = (DWORD)_ttol(strBaud);
    if (dwBaud == 0) dwBaud = 115200;

    if (!m_sensor.Open(strPort, dwBaud))
    {
        CString msg;
        msg.Format(_T("Open COM port %s: FAILED (access denied or port in use)."), strPort);
        AddLog(msg);
        return;
    }

    // Verify communication by reading system parameters.
    AS608_SYS_PARA para = { 0 };
    BYTE confirm = 0xFF;
    if (!m_sensor.ReadSysPara(para, &confirm))
    {
        CString msg;
        GetErrorText(confirm, _T("No response from module (check baud rate / wiring)."), msg);
        CString full;
        full.Format(_T("Open COM port %s: OK, but ReadSysPara failed - %s"), strPort, msg);
        AddLog(full);
        m_sensor.Close();
        return;
    }

    m_bOpened = TRUE;
    m_strCurrentPort = strPort;
    UpdateHardwareInfo(para);

    // Fresh open = fresh comparison round.
    m_bHasFirstImage = FALSE;
    m_firstImage.clear();
    m_bHasComparison = FALSE;
    m_lastSimilarity = 0;
    m_lastPass = FALSE;
    m_fpView.Clear();

    CString msg;
    msg.Format(_T("Open COM port: OK."), strPort);
    AddLog(msg);

    CString info;
    info.Format(_T("Module: %d fingerprints, %d baud, %d bytes, level %d."),
                para.wCapacity, para.dwBaud, para.wPacketSize, para.bySecurity);
    AddLog(info);

    // Guide the user to the first step.
    AddLog(_T("\u8bf7\u653e\u7f6e\u624b\u6307\u5230\u8bbe\u5907\u4e0a\u5e76\u6309\u201cget image\u201d"));
}

void CMFCApplication3Dlg::OnBnClickedBtnClose()
{
    if (m_bBusy || !m_bOpened) return;

    m_sensor.Close();
    m_bOpened = FALSE;
    m_strCurrentPort.Empty();

    m_bHasFirstImage = FALSE;
    m_firstImage.clear();
    m_bHasComparison = FALSE;
    m_lastSimilarity = 0;
    m_lastPass = FALSE;

    CString msg;
    msg.Format(_T("Close COM port: OK."));
    AddLog(msg);

    ClearHardwareInfo();
    m_fpView.Clear();
    SetBusy(FALSE);
}

void CMFCApplication3Dlg::OnBnClickedBtnGetimage()
{
    if (m_bBusy || !m_bOpened) return;
    if (m_pThread != NULL) return;

    SetBusy(TRUE);
    AddLog(_T("GetImage: waiting for finger..."));

    WORD pkt = 128;
    CString s;
    m_comboPacket.GetLBText(m_comboPacket.GetCurSel(), s);
    int n = _ttoi(s);
    if (n == 32 || n == 64 || n == 128 || n == 256) pkt = (WORD)n;

    AS608_THREAD_PARAM* pParam = new AS608_THREAD_PARAM;
    pParam->pDlg = this;
    pParam->nTask = 0;
    pParam->wPacketSizeHint = pkt;

    CWinThread* pThread = AfxBeginThread(GetImageThread, pParam, THREAD_PRIORITY_NORMAL, 0, 0, NULL);
    if (pThread == NULL)
    {
        delete pParam;
        SetBusy(FALSE);
        AddLog(_T("GetImage: failed to start worker thread."));
        return;
    }
    pThread->m_bAutoDelete = FALSE;
    m_pThread = pThread;
}

UINT CMFCApplication3Dlg::GetImageThread(LPVOID pParam)
{
    AS608_THREAD_PARAM* p = (AS608_THREAD_PARAM*)pParam;
    CMFCApplication3Dlg* pDlg = p->pDlg;

    // Step 1: capture the finger into the module's ImageBuffer.
    AS608_GET_RESULT getRes;
    pDlg->m_sensor.GetImage(getRes);

    AS608_IMG_RESULT result;
    result.bCompared = FALSE;
    result.nSimilarity = 0;
    result.bPass = FALSE;

    if (getRes.byConfirm == AS608_OK)
    {
        // Step 2: upload the pixels so the UI can display the captured image.
        pDlg->m_sensor.UpImage(result, p->wPacketSizeHint);
    }
    else
    {
        result.byConfirm = getRes.byConfirm;
        result.strError = getRes.strError;
    }

    pDlg->PostMessage(WM_AS608_GETIMAGE_DONE, 0, (LPARAM)new AS608_IMG_RESULT(result));

    delete p;
    return 0;
}

LRESULT CMFCApplication3Dlg::OnGetImageDone(WPARAM /*wParam*/, LPARAM lParam)
{
    AS608_IMG_RESULT* pRes = (AS608_IMG_RESULT*)lParam;
    if (pRes != NULL)
    {
        if (pRes->byConfirm == AS608_OK && !pRes->image.empty())
        {
            // Every successful capture shows its own image.
            m_fpView.SetImage(pRes->image, AS608_IMG_W, AS608_IMG_H);

            if (!m_bHasFirstImage)
            {
                // First capture: save as the baseline, ask for a second press.
                m_firstImage = pRes->image;
                m_bHasFirstImage = TRUE;
                m_bHasComparison = FALSE;
                AddLog(_T("\u83b7\u53d6\u56fe\u50cf\u6210\u529f\uff01\u8bf7\u518d\u6b21\u653e\u7f6e\u5e76\u6309\u201cget image\u201d"));
            }
            else
            {
                // Second capture: compare with the baseline, ask to upload.
                m_lastSimilarity = CAS608_Similarity(m_firstImage, pRes->image);
                m_lastPass = (m_lastSimilarity >= m_nSimilarityThreshold);
                m_bHasComparison = TRUE;
                AddLog(_T("\u83b7\u53d6\u4e8c\u6b21\u56fe\u50cf\u6210\u529f\uff01\u8bf7\u4e0a\u4f20\u56fe\u50cf"));
            }
        }
        else
        {
            AddLog(pRes->strError.IsEmpty() ? _T("GetImage: failed.") : pRes->strError);
        }
        delete pRes;
    }

    if (m_pThread != NULL)
    {
        WaitForSingleObject(m_pThread->m_hThread, 5000);
        delete m_pThread;   // m_bAutoDelete was set to FALSE
        m_pThread = NULL;
    }
    SetBusy(FALSE);
    return 0;
}

void CMFCApplication3Dlg::OnBnClickedBtnUpimage()
{
    if (m_bBusy || !m_bOpened) return;
    if (m_pThread != NULL) return;

    SetBusy(TRUE);
    AddLog(_T("UpImage: uploading..."));

    WORD pkt = 128;
    CString s;
    m_comboPacket.GetLBText(m_comboPacket.GetCurSel(), s);
    int n = _ttoi(s);
    if (n == 32 || n == 64 || n == 128 || n == 256) pkt = (WORD)n;

    AS608_THREAD_PARAM* pParam = new AS608_THREAD_PARAM;
    pParam->pDlg = this;
    pParam->nTask = 1;
    pParam->wPacketSizeHint = pkt;

    CWinThread* pThread = AfxBeginThread(UpImageThread, pParam, THREAD_PRIORITY_NORMAL, 0, 0, NULL);
    if (pThread == NULL)
    {
        delete pParam;
        SetBusy(FALSE);
        AddLog(_T("UpImage: failed to start worker thread."));
        return;
    }
    pThread->m_bAutoDelete = FALSE;
    m_pThread = pThread;
}

UINT CMFCApplication3Dlg::UpImageThread(LPVOID pParam)
{
    AS608_THREAD_PARAM* p = (AS608_THREAD_PARAM*)pParam;
    CMFCApplication3Dlg* pDlg = p->pDlg;

    AS608_IMG_RESULT result;
    result.bCompared = FALSE;
    result.nSimilarity = 0;
    result.bPass = FALSE;

    // Upload the current image for display; the pass/fail decision was already
    // computed at the second Get Image capture.
    pDlg->m_sensor.UpImage(result, p->wPacketSizeHint);

    pDlg->PostMessage(WM_AS608_UPIMAGE_DONE, 0, (LPARAM)new AS608_IMG_RESULT(result));

    delete p;
    return 0;
}

LRESULT CMFCApplication3Dlg::OnUpImageDone(WPARAM /*wParam*/, LPARAM lParam)
{
    AS608_IMG_RESULT* pRes = (AS608_IMG_RESULT*)lParam;
    if (pRes != NULL)
    {
        if (pRes->byConfirm == AS608_OK && !pRes->image.empty())
        {
            // Show the uploaded image.
            m_fpView.SetImage(pRes->image, AS608_IMG_W, AS608_IMG_H);

            if (m_bHasComparison)
            {
                // Report the decision computed at the second Get Image capture.
                CString msg;
                if (m_lastPass)
                {
                    msg.Format(_T("\u4e0e\u7b2c\u4e00\u6b21\u6307\u7eb9\u4e0a\u4f20\u56fe\u50cf\u76f8\u4f3c\u5ea6\u5927\u4e8e80%%\uff0c\u4e0a\u4f20\u6210\u529f\uff01"),
                               m_lastSimilarity);
                    AddLog(msg);

                    // Save only when the comparison passed.
                    CString saved = SaveImageToDisk(pRes->image, _T("Upload"));
                    if (!saved.IsEmpty())
                    {
                        CString saveLog;
                        saveLog.Format(_T("BMP saved: %s"), saved);
                        AddLog(saveLog);
                    }
                    else
                    {
                        AddLog(_T("BMP save failed."));
                    }
                }
                else
                {
                    msg.Format(_T("\u4e0e\u7b2c\u4e00\u6b21\u6307\u7eb9\u4e0a\u4f20\u56fe\u50cf\u76f8\u4f3c\u4e0d\u8db380%%\uff0c\u4e0a\u4f20\u5931\u8d25\uff01"),
                               m_lastSimilarity);
                    AddLog(msg);
                    AddLog(_T("\u5bf9\u6bd4\u672a\u901a\u8fc7\uff0c\u56fe\u50cf\u672a\u4fdd\u5b58\u3002"));
                }
            }
            else
            {
                AddLog(_T("\u8bf7\u5148\u6309\u4e24\u6b21\u201cget image\u201d\u91c7\u96c6\u6307\u7eb9\u56fe\u50cf\uff0c\u518d\u70b9\u51fb\u4e0a\u4f20\u56fe\u50cf\u3002"));
            }
        }
        else
        {
            AddLog(pRes->strError.IsEmpty() ? _T("UpImage: failed.") : pRes->strError);
        }
        delete pRes;
    }

    if (m_pThread != NULL)
    {
        WaitForSingleObject(m_pThread->m_hThread, 5000);
        delete m_pThread;   // m_bAutoDelete was set to FALSE
        m_pThread = NULL;
    }
    SetBusy(FALSE);
    return 0;
}

void CMFCApplication3Dlg::OnBnClickedCancel()
{
    if (m_bBusy) return;
    CDialogEx::OnCancel();
}

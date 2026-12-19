
// MFCApplication3Dlg.h : header file
//

#pragma once

#include "AS608.h"
#include "FingerprintView.h"

// Custom messages posted from worker threads back to the UI thread.
#define WM_AS608_GETIMAGE_DONE (WM_USER + 101)
#define WM_AS608_UPIMAGE_DONE  (WM_USER + 102)
#define WM_AS608_LOG           (WM_USER + 103)

// Worker thread parameter
class CMFCApplication3Dlg; // forward declaration

struct AS608_THREAD_PARAM
{
    CMFCApplication3Dlg* pDlg;
    int nTask; // 0 = GetImage, 1 = UpImage
    WORD wPacketSizeHint;
};

// CMFCApplication3Dlg dialog
class CMFCApplication3Dlg : public CDialogEx
{
// Construction
public:
    CMFCApplication3Dlg(CWnd* pParent = nullptr);    // standard constructor

// Dialog Data
#ifdef AFX_DESIGN_TIME
    enum { IDD = IDD_MFCAPPLICATION3_DIALOG };
#endif

    protected:
    virtual void DoDataExchange(CDataExchange* pDX); // DDX/DDV support

// Implementation
protected:
    HICON m_hIcon;

    virtual BOOL OnInitDialog();
    afx_msg void OnSysCommand(UINT nID, LPARAM lParam);
    afx_msg void OnPaint();
    afx_msg HCURSOR OnQueryDragIcon();
    afx_msg void OnBnClickedCancel();
    afx_msg void OnDestroy();
    afx_msg void OnBnClickedBtnOpen();
    afx_msg void OnBnClickedBtnClose();
    afx_msg void OnBnClickedBtnGetimage();
    afx_msg void OnBnClickedBtnUpimage();
    afx_msg void OnCbnDropdownComboPort();
    afx_msg LRESULT OnGetImageDone(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnUpImageDone(WPARAM wParam, LPARAM lParam);
    afx_msg LRESULT OnLogMessage(WPARAM wParam, LPARAM lParam);

    DECLARE_MESSAGE_MAP()

private:
    // Helpers
    void EnumeratePorts();
    void InitCombos();
    void AddLog(LPCTSTR lpszMessage);
    void SetBusy(BOOL bBusy);
    void UpdateHardwareInfo(const AS608_SYS_PARA& para);
    void ClearHardwareInfo();
    static void GetErrorText(BYTE confirm, const CString& fallback, CString& out);
    CString SaveImageToDisk(const std::vector<BYTE>& image, LPCTSTR lpszTag);

    // Static worker thread entry points
    static UINT GetImageThread(LPVOID pParam);
    static UINT UpImageThread(LPVOID pParam);

private:
    CAS608      m_sensor;
    BOOL        m_bOpened;
    BOOL        m_bBusy;
    CWinThread* m_pThread;
    CString     m_strCurrentPort;

    // Two-capture comparison state
    BOOL        m_bHasFirstImage;                 // TRUE after the first Get Image capture
    std::vector<BYTE> m_firstImage;               // reference image (first capture)
    BOOL        m_bHasComparison;                 // TRUE after the second capture was compared
    int         m_lastSimilarity;                 // similarity percent from the last comparison
    BOOL        m_lastPass;                       // last comparison passed the threshold
    static const int m_nSimilarityThreshold = 80; // pass threshold in percent

    // Controls
    CComboBox       m_comboPort;
    CComboBox       m_comboBaud;
    CComboBox       m_comboPacket;
    CComboBox       m_comboSecurity;
    CFingerprintView m_fpView;
    CListCtrl       m_logList;

    CString m_strVolume;
    CString m_strBaud;
    CString m_strPacket;
    CString m_strSecurity;
};

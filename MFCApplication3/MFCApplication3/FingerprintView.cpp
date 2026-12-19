#include "pch.h"
#include "FingerprintView.h"

#include <algorithm>

CFingerprintView::CFingerprintView()
    : m_w(0), m_h(0)
{
}

CFingerprintView::~CFingerprintView()
{
}

BEGIN_MESSAGE_MAP(CFingerprintView, CStatic)
    ON_WM_DRAWITEM_REFLECT()
    ON_WM_ERASEBKGND()
END_MESSAGE_MAP()

void CFingerprintView::SetImage(const std::vector<BYTE>& image, int w, int h)
{
    m_image = image;
    m_w = w;
    m_h = h;
    Invalidate(FALSE);
}

void CFingerprintView::Clear()
{
    m_image.clear();
    m_w = m_h = 0;
    Invalidate(FALSE);
}

BOOL CFingerprintView::OnEraseBkgnd(CDC* /*pDC*/)
{
    return TRUE; // avoid flicker; we paint the whole client area
}

void CFingerprintView::DrawPlaceholder(CDC* pDC, const CRect& rc)
{
    pDC->FillSolidRect(rc, RGB(245, 245, 245));

    CString text = _T("No image");
    CFont font;
    font.CreatePointFont(90, _T("Segoe UI"));
    CFont* old = pDC->SelectObject(&font);
    pDC->SetTextColor(RGB(150, 150, 150));
    pDC->SetBkMode(TRANSPARENT);
    pDC->DrawText(text, text.GetLength(), (CRect*)&rc,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    pDC->SelectObject(old);
}

void CFingerprintView::DrawItem(LPDRAWITEMSTRUCT lpDrawItemStruct)
{
    ASSERT(lpDrawItemStruct != NULL);
    CDC* pDC = CDC::FromHandle(lpDrawItemStruct->hDC);
    CRect rc = lpDrawItemStruct->rcItem;
    CDC& dc = *pDC;

    if (m_image.empty() || m_w <= 0 || m_h <= 0)
    {
        DrawPlaceholder(&dc, rc);
        return;
    }

    // Build a top-down 8-bit DIB using a 256-entry grayscale palette.
    int bytesPerLine = ((m_w + 3) / 4) * 4; // DWORD aligned; 256 is already aligned
    std::vector<BYTE> dib(bytesPerLine * m_h);
    for (int y = 0; y < m_h; ++y)
    {
        const BYTE* src = &m_image[(size_t)y * m_w];
        memcpy(&dib[(size_t)y * bytesPerLine], src, m_w);
    }

    BITMAPINFO* pbi = (BITMAPINFO*)new BYTE[sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD)];
    ZeroMemory(pbi, sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD));
    BITMAPINFOHEADER& bih = pbi->bmiHeader;
    bih.biSize = sizeof(BITMAPINFOHEADER);
    bih.biWidth = m_w;
    bih.biHeight = -m_h; // top-down
    bih.biPlanes = 1;
    bih.biBitCount = 8;
    bih.biCompression = BI_RGB;
    bih.biSizeImage = (DWORD)(bytesPerLine * m_h);

    for (int i = 0; i < 256; ++i)
    {
        pbi->bmiColors[i].rgbRed = (BYTE)i;
        pbi->bmiColors[i].rgbGreen = (BYTE)i;
        pbi->bmiColors[i].rgbBlue = (BYTE)i;
        pbi->bmiColors[i].rgbReserved = 0;
    }

    // Preserve aspect ratio, center in the control.
    double scale = min((double)rc.Width() / m_w, (double)rc.Height() / m_h);
    int dstW = (int)(m_w * scale);
    int dstH = (int)(m_h * scale);
    int x = rc.left + (rc.Width() - dstW) / 2;
    int y = rc.top + (rc.Height() - dstH) / 2;

    dc.SetStretchBltMode(COLORONCOLOR);
    StretchDIBits(dc.GetSafeHdc(), x, y, dstW, dstH,
                  0, 0, m_w, m_h, &dib[0], pbi, DIB_RGB_COLORS, SRCCOPY);

    delete[] (BYTE*)pbi;
}

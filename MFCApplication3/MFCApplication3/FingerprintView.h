#pragma once

#include <vector>

// Owner-draw static control that renders a 256x288 8-bit grayscale fingerprint.
class CFingerprintView : public CStatic
{
public:
    CFingerprintView();
    virtual ~CFingerprintView();

    void SetImage(const std::vector<BYTE>& image, int w, int h);
    void Clear();
    BOOL HasImage() const { return !m_image.empty(); }

protected:
    afx_msg void DrawItem(LPDRAWITEMSTRUCT lpDrawItemStruct);
    afx_msg BOOL OnEraseBkgnd(CDC* pDC);
    DECLARE_MESSAGE_MAP()

private:
    void DrawPlaceholder(CDC* pDC, const CRect& rc);

    std::vector<BYTE> m_image;
    int m_w, m_h;
};

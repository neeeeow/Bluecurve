#pragma once

#include <QCommonStyle>
#include <QStyleOptionTab>
#include <QCache>
#include <QPainter>
#include <QBitmap>

class BluecurveStyle : public QCommonStyle
{
	Q_OBJECT

public:
	BluecurveStyle() = default;

	void polish(QWidget *widget) override;

	QPixmap generatedIconPixmap(QIcon::Mode iconMode,
								const QPixmap &pixmap, const QStyleOption *opt) const override;

	void drawItemText(QPainter *painter, const QRect &rect,
					  int flags, const QPalette &pal, bool enabled,
					  const QString &text, QPalette::ColorRole textRole = QPalette::NoRole) const override;

	void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt,
					   QPainter *p, const QWidget *widget = nullptr) const override;

	void drawControl(ControlElement control, const QStyleOption *opt,
					 QPainter *p, const QWidget *widget = nullptr) const override;

	QRect subElementRect(SubElement element, const QStyleOption *opt,
						 const QWidget *widget = nullptr) const override;

	void drawComplexControl(ComplexControl control, const QStyleOptionComplex *opt,
							QPainter *p, const QWidget *widget = nullptr) const override;

	QRect subControlRect(ComplexControl control, const QStyleOptionComplex *opt,
						 SubControl sc, const QWidget *widget = nullptr) const override;

	int pixelMetric(PixelMetric metric, const QStyleOption *opt = nullptr,
					const QWidget *widget = nullptr) const override;

	QSize sizeFromContents(ContentsType contents, const QStyleOption *opt,
						   const QSize &contentsSize,
						   const QWidget *widget = nullptr) const override;

	int styleHint(StyleHint sh, const QStyleOption *opt = nullptr,
				  const QWidget *widget = nullptr,
				  QStyleHintReturn *hret = nullptr) const override;

private:
	// Contains computed shade colors and radio/check pixmaps
	struct BluecurveColorData {
		QRgb buttonColor;
		QRgb spotColor;

		QColor btnShades[8]; // Shades computed using button color
		QColor bgShades[8]; // Shades computed using window color
		QColor spots[3];

		QPixmap radioPix[8];
		QBitmap radioMask;

		QPixmap checkPix[6];
      
		QPixmap checkMark[2];
	  
		bool isGroup (const QPalette &palette) {
			return palette.button().color().rgb() == buttonColor
				&& palette.highlight().color().rgb() == spotColor;
		}
	};

	BluecurveColorData *realizeData (const QPalette &palette) const;
	const BluecurveColorData *lookupData (const QPalette &palette) const;

	// Returns the QPixmap corresponding to a QIcon with the correct
	// GTK 2 style icon effects applied. Handles calls for both Qt5
	// and Qt6.
	QPixmap iconPixmap(const QIcon &icon, const QSize &size,
					   QIcon::State state, const QStyleOption *opt,
					   const QPainter *p, const QWidget *widget) const;

	// Draws a Bluecurve style text entry rectangle
	void drawTextRect(QPainter *p, const QStyleOption *opt,
					  const QBrush *fill = nullptr) const;

	// Draws a raised/sunken Bluecurve style bevel rectangle
	void drawLightBevel(QPainter *p, const QStyleOption *opt, const QBrush *fill = nullptr,
						bool btnPal = false, bool dark = false) const;	

	// Draws a Bluecurve style gradient rectangle
	void drawGradientBox(QPainter *p, const QStyleOption *opt,
						 const BluecurveColorData *cdata,
						 qreal shade1, qreal shade2) const;

	// Adjusts tab rectangle (taken from qwindowsstyle.cpp)
	void tabLayout(const QStyleOptionTab *opt, const QWidget *widget,
				   QRect *textRect, QRect *iconRect) const; 

	QCache<long, BluecurveColorData> m_dataCache;

	// GTK 2 shade factors
	static constexpr qreal shadeFactors[8] = {1.065, 0.963, 0.896, 0.85, 0.768, 0.665, 0.4, 0.205};
	
};

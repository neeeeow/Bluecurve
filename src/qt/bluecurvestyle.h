#pragma once

#include <QCommonStyle>
#include <QStylePlugin>
#include <QCache>
#include <QPainter>
#include <QPair>
#include <QSharedPointer>

class BluecurveStylePlugin : public QStylePlugin
{
	Q_OBJECT
	Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QStyleFactoryInterface" FILE "bluecurve.json")

public:
	QStyle *create(const QString &key) override;
};

class BluecurveStyle : public QCommonStyle
{
	Q_OBJECT

public:
	BluecurveStyle() = default;

	using QCommonStyle::polish;
	using QCommonStyle::unpolish;
	void polish(QWidget *widget) override;
	void unpolish(QWidget *widget) override;

	QPalette standardPalette() const override;
	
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
	// Gradient style for drawGradientBox
	enum class GradientStyle {
		MenuItem,
		ProgressBar
	};
	
	// Contains computed shade colors and radio/check pixmaps
	struct BluecurveColorData {
		QColor btnShades[8]; // Shades computed using button color
		QColor bgShades[8]; // Shades computed using window color
		QColor spots[3];

		QPixmap radioPix[6];

		QPixmap checkPix[6];
      
		QPixmap checkMark[2];
	};

	BluecurveColorData *realizeData (const QPalette &palette) const;
	QSharedPointer<const BluecurveColorData> lookupData (const QPalette &palette) const;

	// Returns the QPixmap corresponding to a QIcon with the correct
	// GTK 2 style icon effects applied. Handles calls for both Qt5
	// and Qt6.
	QPixmap iconPixmap(const QIcon &icon, const QSize &size,
					   QIcon::Mode mode, QIcon::State state, const QStyleOption *opt,
					   const QPainter *p, const QWidget *widget) const;

	// Draws a raised/sunken Bluecurve style bevel rectangle. Syntax and behaviour follows
	// qdrawutil's qDrawShadePanel
	void drawLightBevel(QPainter *p, const QRect &rect, const QPalette &palette,
						bool sunken = false, int lineWidth = 2, const QBrush *fill = nullptr,
						bool btnPal = false, bool dark = false) const;

	// Draws a Bluecurve style gradient rectangle, either for a menu item or progress bar.
	// The horizontal parameter controls whether or not to draw the gradient horizontally.
	void drawGradientBox(QPainter *p, const QRect &rect, const QPalette &palette,
						 GradientStyle style = GradientStyle::MenuItem, bool horizontal = false) const;

	// Cache which holds the color data
	mutable QCache<QPair<quint64, int>, QSharedPointer<const BluecurveColorData>> m_dataCache;

	// GTK 2 shade factors
	static constexpr qreal shadeFactors[8] = {1.065, 0.963, 0.896, 0.85, 0.768, 0.665, 0.4, 0.205};	
};

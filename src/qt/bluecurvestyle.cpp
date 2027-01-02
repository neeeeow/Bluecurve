/*
  Bluecurve Qt5/6 style.

  Copyright (c) 2025-2027 neeeeow
  Author: neeeeow (https://github.com/neeeeow/Bluecurve)

  Based on the Bluecurve Qt3 style:
  Copyright (c) 2002 Red Hat, Inc.
  Authors: Bernhard Rosenkränzer <bero@redhat.com>
		   Preston Brown <pbrown@redhat.com>
		   Than Ngo <than@redhat.com>
		   Alexander Larsson <alexl@redhat.com>
		   Chris Lee <clee@redhat.com>
  
  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.	See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.	If not, see <https://www.gnu.org/licenses/>.
*/	

#include "bluecurvestyle.h"
#include "bits.h"

#include <QStyleOption>
#include <QDialogButtonBox>
#include <QtMath>

#include <private/qcommonstyle_p.h> // we need to use private headers for animations!

// const used in gdk_pixbuf_saturate_and_pixelate
#define DARK_FACTOR 0.7

// Sizes of check/radio buttons
#define RADIO_SIZE 13

// GTK 2 check/radio spacing const
#define INDICATOR_SPACING 2

// GTK 2 focus padding consts (used by most widgets)
#define FOCUS_LINE_WIDTH 1
#define FOCUS_PADDING 1

// GTK 2 menu consts
#define MENU_XTHICKNESS 3
#define MENU_YTHICKNESS 4
#define MENU_HPADDING 3
#define MENUBAR_HPADDING 5
#define MENU_TOGGLE_SPACING 5
#define MENU_ACCEL_PADDING 3
#define MENU_ARROW_WIDTH 7
#define MENU_ARROW_HEIGHT 9

// Line edit inner border
#define ENTRY_INNER_BORDER 2

// Combobox arrow size
#define COMBO_MIN_ARROW_SIZE 15

QStyle
*BluecurveStylePlugin::create(const QString &key)
{
	if (key.compare(QStringLiteral("Bluecurve"), Qt::CaseInsensitive) == 0) {
		return new BluecurveStyle();
	}

	return nullptr;
}

static qreal
getDpr(const QPainter *p)
{
	/* Returns the devicepixelratio of a given QPainter */
	if (!p || !p->device())
		return 1.0;

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	return p->device()->devicePixelRatio();
#else
	return p->device()->devicePixelRatioF();
#endif
}

static QRect
scalePainter(QPainter *p, const QRect &rect)
{
	/* Scales a given QPainter and QRect (over which the QPainter draws),
	   returning the scaled QRect painting area */
	const qreal dpr = getDpr(p);
	if (qFuzzyCompare(dpr, qreal(1.0)))
		return rect;

	const QTransform dt = p->deviceTransform();
	if (dt.type() > QTransform::TxScale || !dt.isInvertible()
		|| dt.m11() <= 0 || dt.m22() <= 0
		|| (qFuzzyCompare(dt.m11(), qreal(1.0)) && qFuzzyCompare(dt.m22(), qreal(1.0))))
		// if the device has rotate, shear, or projection transformations, then we don't do anything.
		// we also skip non-invertable and unscaled transforms.
		return rect;

	// Invert the device transform
	p->setWorldTransform(dt.inverted(), true);

	// Scale the QRect
	const QRectF mapped = dt.mapRect(QRectF(rect));
	const int x1 = qRound(mapped.left());
	const int y1 = qRound(mapped.top());
	const int x2 = qRound(mapped.right());
	const int y2 = qRound(mapped.bottom());
	return QRect(x1, y1, x2 - x1, y2 - y1);
}

static QColor
shade (const QColor &ca, const qreal k)
{
	/* GTK 2 shade function */
	if (!ca.isValid())
		return ca;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	using Channel = float;
#else
	using Channel = qreal;
#endif
	Channel h, s, l, a;
	ca.getHslF(&h, &s, &l, &a);
	s = qBound(Channel(0), Channel(s * k), Channel(1));
	l = qBound(Channel(0), Channel(l * k), Channel(1));
	QColor cb;
	cb.setHslF(h, s, l, a);
	return cb;
}

static QPair<quint64, int>
paletteKey(const QPalette &p)
{
	return qMakePair(
		quint64(p.cacheKey()),
		int(p.currentColorGroup())
		);
}

static QImage
generate_bit (const unsigned char alpha[], const QColor &color)
{
	QRgb *pixels;
	int w, h;
	int x, y;
  
	QImage image (RADIO_SIZE, RADIO_SIZE, QImage::Format_ARGB32);

	w = image.width();
	h = image.height();

	for (y=0; y < h; y++)
	{
		pixels = (QRgb *)image.scanLine(y);
		for (x=0; x < w; x++)
			pixels[x] = qRgba (color.red(), color.green(), color.blue(), alpha?alpha[y*w+x]:255);
	}

	return image;
}

static QImage
colorize_bit (const unsigned char *bit,
			  const unsigned char *alpha,
			  const QColor	&new_color)
{
	 double intensity;
	 int x, y;
	 const unsigned char *src, *asrc;
	 QRgb *dest;
  
	 QImage image (RADIO_SIZE, RADIO_SIZE, QImage::Format_ARGB32);
  
	 for (y = 0; y < RADIO_SIZE; y++)
	 {
		  src = bit + y * RADIO_SIZE;
		  asrc = alpha + y * RADIO_SIZE;
		  dest = (QRgb *)image.scanLine (y);

		  for (x = 0; x < RADIO_SIZE; x++)
		  {
			   int dr, dg, db;
		  
			   intensity = src[x]/ 255.0;

			   if (intensity <= 0.5)
			   {
					/* Go from black at intensity = 0.0 to new_color at intensity = 0.5 */
					dr = int((new_color.red() * intensity * 2.0));
					dg = int((new_color.green() * intensity * 2.0));
					db = int((new_color.blue() * intensity * 2.0));
			   }
			   else
			   {
					/* Go from new_color at intensity = 0.5 to white at intensity = 1.0 */
					dr = int((new_color.red() + (255 - new_color.red()) * (intensity - 0.5) * 2.0));
					dg = int((new_color.green() + (255 - new_color.green()) * (intensity - 0.5) * 2.0));
					db = int((new_color.blue() + (255 - new_color.blue()) * (intensity - 0.5) * 2.0));
			   }

			   dest[x] = qRgba(qBound(0, dr, 255),
							   qBound(0, dg, 255),
							   qBound(0, db, 255),
							   asrc[x]);
		  }
	 }

	 return image;
}

static void
composeImage(QImage &destImg, const QImage &srcImg)
{
	QPainter painter(&destImg);
	painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
	painter.drawImage(0, 0, srcImg);
}

static QPixmap
pixmap_saturate_and_pixelate(const QPixmap &src,
							 qreal saturation,
							 bool pixelate)
{
	/* Reimp of gdk_pixbuf_saturate_and_pixelate */
	if (src.isNull() || (saturation == 1.0 && !pixelate))
		return src;

	QImage img = src.toImage();
	img.convertTo(QImage::Format_ARGB32);

	const int width = img.width();
	const int height = img.height();

	for (int i = 0; i < height; i++) {
		QRgb *line = reinterpret_cast<QRgb *>(img.scanLine(i));

		for (int j = 0; j < width; j++) {
			const QRgb pixel = line[j];
			const int alpha = qAlpha(pixel);
			if (alpha == 0)
				continue;

			const int r = qRed(pixel);
			const int g = qGreen(pixel);
			const int b = qBlue(pixel);
			const int intensity = int(r * 0.3 + g * 0.59 + b * 0.11);
			auto saturate = [saturation, intensity](int v) {
				return (1.0 - saturation) * intensity + saturation * v;
			};

			int dest_r, dest_g, dest_b;
			if (pixelate && (i + j) % 2 == 0) {
				dest_r = intensity / 2 + 127;
				dest_g = dest_r;
				dest_b = dest_r;
			} else if (pixelate) {
				dest_r = qBound(0, int(saturate(r) * DARK_FACTOR), 255);
				dest_g = qBound(0, int(saturate(g) * DARK_FACTOR), 255);
				dest_b = qBound(0, int(saturate(b) * DARK_FACTOR), 255);
			} else {
				dest_r = qBound(0, int(saturate(r)), 255);
				dest_g = qBound(0, int(saturate(g)), 255);
				dest_b = qBound(0, int(saturate(b)), 255);
			}

			line[j] = qRgba(dest_r, dest_g, dest_b, alpha);
		}
	}

	return QPixmap::fromImage(img);
}

static void
calculate_arrow_geometry(QStyle::PrimitiveElement pe,
						 int &x,
						 int &y,
						 int &width,
						 int &height)
{
	int w = width;
	int h = height;

	switch (pe) {
	case QStyle::PE_IndicatorArrowUp:
	case QStyle::PE_IndicatorArrowDown:
		w += (w % 2) - 1;
		h = (w / 2 + 1) + 1;

		if (h > height)
		{
			h = height;
			w = 2 * (h - 1) - 1;
		}
	  
		if (pe == QStyle::PE_IndicatorArrowDown)
		{
			if (height % 2 == 1 || h % 2 == 0)
				height += 1;
		}
		else
		{
			if (height % 2 == 0 || h % 2 == 0)
				height -= 1;
		}
		break;

	case QStyle::PE_IndicatorArrowRight:
	case QStyle::PE_IndicatorArrowLeft:
		h += (h % 2) - 1;
		w = (h / 2 + 1) + 1; 
	  
		if (w > width)
		{
			w = width;
			h = 2 * (w - 1) - 1;
		}
	  
		if (pe == QStyle::PE_IndicatorArrowRight)
		{
			if (width % 2 == 1 || w % 2 == 0)
				width += 1;
		}
		else
		{
			if (width % 2 == 0 || w % 2 == 0)
				width -= 1;
		}
		break;
	  
	default:

		break;
	}

	x += (width - w) / 2;
	y += (height - h) / 2;
	height = h;
	width = w;
}

static void
arrow_draw_hline(QPainter *p,
				 int x1,
				 int x2,
				 int y,
				 bool last)
{
	if (x2 - x1 < 7 && !last)
		p->drawLine(x1, y, x2, y);
	else if (last) {
		if (x2 - x1 <= 7) {
			p->drawPoint(x1+1, y);
			p->drawPoint(x2-1, y);
		}
		else {
			p->drawPoint(x1+2, y);
			p->drawPoint(x2-2, y);
		}
	}
	else {
		p->drawLine(x1, y, x1+2, y);
		p->drawLine(x2-2, y, x2, y);
	}
		
}

static void
arrow_draw_vline(QPainter *p,
				 int y1,
				 int y2,
				 int x,
				 bool last)
{
	if (y2 - y1 < 7 && !last)
		p->drawLine(x, y1, x, y2);
	else if (last) {
		if (y2 - y1 <= 7) {
			p->drawPoint(x, y1+1);
			p->drawPoint(x, y2-1);
		} else {
			p->drawPoint(x, y1+2);
			p->drawPoint(x, y2-2);
		}
	}
	else {
		p->drawLine(x, y1, x, y1+2);
		p->drawLine(x, y2-2, x, y2);
	}
}

static void
drawArrow(QPainter *p,
		  QStyle::PrimitiveElement pe,
		  int x,
		  int y,
		  int width,
		  int height)
{
	int i, j;
	
	switch (pe) {
	case QStyle::PE_IndicatorArrowDown: {
		for (i = 0, j = -1; i < height; i++, j++)
			arrow_draw_hline (p, x + j, x + width - j - 1, y + i, i == 0);
		break;
	}

	case QStyle::PE_IndicatorArrowUp: {
		for (i = height - 1, j = -1; i >= 0; i--, j++)
			arrow_draw_hline (p, x + j, x + width - j - 1, y + i, i == height - 1);
		break;
	}

	case QStyle::PE_IndicatorArrowLeft: {
		for (i = width - 1, j = -1; i >= 0; i--, j++)
			arrow_draw_vline (p, y + j, y + height - j - 1, x + i, i == width - 1);
		break;
	}

	case QStyle::PE_IndicatorArrowRight: {
		for (i = 0, j = -1; i < width; i++, j++)
			arrow_draw_vline (p, y + j, y + height - j - 1,	 x + i, i == 0);
		break;
	}
			
	default: {
		break;
	}
	}
}

static void
draw3dBevel(QPainter *p, const QRect &rect, bool sunken, int lineWidth,
			const QColor &border, const QColor &light, const QColor &shadow, const QBrush *fill = nullptr)
{
	// Draws the 3d bevel used in both drawLightBevel and drawGradientBox
	if (!p || rect.isEmpty() || lineWidth < 0)
		return;
	
	// Set up QPainter and drawing rectangle for HiDPI scaling if necessary
	p->save();
	const QRect r = scalePainter(p, rect);

	// Set outer border color
	p->setPen(border);
	p->setBrush(Qt::NoBrush);

	// Draw the bevel effect
	if (lineWidth == 1) {
		// special case for lineWidth == 1		
		const int x1 = r.x(); const int y1 = r.y();
		const int x2 = r.x() + r.width() - 1; const int y2 = r.y() + r.height() - 1;
		if (sunken) {
			p->drawLine(x1,y1,x1,y2); // left
			p->drawLine(x1,y1,x2,y1); // top
			p->setPen(light);
			p->drawLine(x1,y2,x2,y2); // bottom
			p->drawLine(x2,y1,x2,y2); // right
		} else {
			p->drawLine(x1,y2,x2,y2); // bottom
			p->drawLine(x2,y1,x2,y2); // right
			p->setPen(light);
			p->drawLine(x1,y1,x1,y2); // left
			p->drawLine(x1,y1,x2,y1); // top
		}
	} else if (lineWidth >= 2) {
		// Outside border
		p->drawRect(r.adjusted(0, 0, -1, -1));

		// Draw the bevel (NB: the light line always overlaps the shadow)
		for (int i = 1; i < lineWidth; i++) {
			const int x1 = r.x()+i; const int y1 = r.y()+i;
			const int x2 = r.x() + r.width() - 1 - i; const int y2 = r.y() + r.height() - 1 - i;
			if (x1 > x2 || y1 > y2)
				break;
			if (sunken) {
				p->setPen(shadow);
				p->drawLine(x1,y1,x1,y2); // left
				p->drawLine(x1,y1,x2,y1); // top
				p->setPen(light);
				p->drawLine(x1,y2,x2,y2); // bottom
				p->drawLine(x2,y1,x2,y2); // right
			} else {
				p->setPen(shadow);
				p->drawLine(x1,y2,x2,y2); // bottom
				p->drawLine(x2,y1,x2,y2); // right
				p->setPen(light);
				p->drawLine(x1,y1,x1,y2); // left
				p->drawLine(x1,y1,x2,y1); // top
			}
		}
	}	
	
	// Fill
	if (fill) {
		const QRect fillRect = r.adjusted(lineWidth, lineWidth, -lineWidth, -lineWidth);
		if (fillRect.isValid())
			p->fillRect(fillRect, *fill);
	}
		
	p->restore();
}

void
BluecurveStyle::polish(QWidget *widget)
{
	if (widget) {
		if (widget->inherits("QAbstractButton") ||
			widget->inherits("QComboBox") ||
			widget->inherits("QSplitterHandle") ||
			widget->inherits("QAbstractSpinBox"))
			widget->setAttribute(Qt::WA_Hover, true);

		if (widget->inherits("QAbstractSlider")) {
			widget->setMouseTracking(true);
			widget->setAttribute(Qt::WA_Hover, true);
		}
	}
	
	QCommonStyle::polish(widget);
}

void
BluecurveStyle::unpolish(QWidget *widget)
{
	if (widget) {
		if (widget->inherits("QAbstractButton") ||
			widget->inherits("QComboBox") ||
			widget->inherits("QSplitterHandle") ||
			widget->inherits("QAbstractSpinBox") ||
			widget->inherits("QAbstractSlider"))
			widget->setAttribute(Qt::WA_Hover, false);
	}

	QCommonStyle::unpolish(widget);
}

QPalette
BluecurveStyle::standardPalette() const
{
	const QColor bgNormal(0xe6, 0xe6, 0xe6);        // bg[NORMAL]
	const QColor bgPrelight(0xf5, 0xf5, 0xf5);      // bg[PRELIGHT]
	const QColor bgActive(0xcc, 0xcc, 0xcc);        // bg[ACTIVE]
	const QColor bgSelected(0x44, 0x64, 0xac);      // bg[SELECTED] / base[SELECTED]
	const QColor bgInsensitive(0xee, 0xee, 0xee);   // bg[INSENSITIVE]

	const QColor baseNormal(0xff, 0xff, 0xff);      // base[NORMAL] (GTK 2 default)
	const QColor baseActive(0x5e, 0x7a, 0xb7);      // base[ACTIVE] (unfocused selection)
	const QColor baseInsensitive(0xf0, 0xf0, 0xf0); // base[INSENSITIVE]

	const QColor fgNormal(0x00, 0x00, 0x00);        // fg[NORMAL] / text[NORMAL]
	const QColor fgSelected(0xff, 0xff, 0xff);      // fg[SELECTED] / text[SELECTED] / text[ACTIVE]
	const QColor fgInsensitive(0x77, 0x77, 0x77);   // fg[INSENSITIVE]

	const QColor toolTipBase(0xff, 0xff, 0xbf);     // bluecurve-tooltips bg[NORMAL] = { 1.0, 1.0, 0.75 }
	const QColor light(0xff, 0xff, 0xff);
	const QColor dark = shade(bgNormal, shadeFactors[5]);
	const QColor darkDisabled = shade(bgInsensitive, shadeFactors[5]);
	const QColor shadow = shade(bgNormal, shadeFactors[6]);
	const QColor shadowDisabled = shade(bgInsensitive, shadeFactors[6]);
	const QColor altBase = shade(baseNormal, 0.93);
	const QColor altBaseDisabled = shade(baseInsensitive, 0.93);

	QColor placeholder = fgNormal;
	placeholder.setAlpha(128);
	QColor placeholderDisabled = fgInsensitive;
	placeholderDisabled.setAlpha(128);

	QPalette palette(fgNormal, bgNormal, light, dark, bgActive,
					 fgNormal, fgSelected, baseNormal, bgNormal);

	palette.setColor(QPalette::Midlight, bgPrelight);
	palette.setColor(QPalette::Shadow, shadow);
	palette.setColor(QPalette::AlternateBase, altBase);
	palette.setColor(QPalette::ToolTipBase, toolTipBase);
	palette.setColor(QPalette::ToolTipText, fgNormal);
	palette.setColor(QPalette::Link, QColor(0x00, 0x00, 0xee));
	palette.setColor(QPalette::LinkVisited, QColor(0x55, 0x1a, 0x8b));
	palette.setColor(QPalette::PlaceholderText, placeholder);

	palette.setColor(QPalette::Active, QPalette::Highlight, bgSelected);
	palette.setColor(QPalette::Inactive, QPalette::Highlight, baseActive);
	palette.setColor(QPalette::Disabled, QPalette::Highlight, bgSelected);
	palette.setColor(QPalette::HighlightedText, fgSelected);

#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
	palette.setColor(QPalette::Active, QPalette::Accent, bgSelected);
	palette.setColor(QPalette::Inactive, QPalette::Accent, baseActive);
	palette.setColor(QPalette::Disabled, QPalette::Accent, bgSelected);
#endif

	palette.setColor(QPalette::Disabled, QPalette::Window, bgInsensitive);
	palette.setColor(QPalette::Disabled, QPalette::Button, bgInsensitive);
	palette.setColor(QPalette::Disabled, QPalette::Base, baseInsensitive);
	palette.setColor(QPalette::Disabled, QPalette::AlternateBase, altBaseDisabled);
	palette.setColor(QPalette::Disabled, QPalette::WindowText, fgInsensitive);
	palette.setColor(QPalette::Disabled, QPalette::Text, fgInsensitive);
	palette.setColor(QPalette::Disabled, QPalette::ButtonText, fgInsensitive);
	palette.setColor(QPalette::Disabled, QPalette::Dark, darkDisabled);
	palette.setColor(QPalette::Disabled, QPalette::Shadow, shadowDisabled);
	palette.setColor(QPalette::Disabled, QPalette::PlaceholderText, placeholderDisabled);

	return palette;
}

BluecurveStyle::BluecurveColorData *
BluecurveStyle::realizeData (const QPalette &palette) const
{
	BluecurveColorData *cdata;
	int i;

	cdata = new BluecurveColorData;

	for (i = 0; i < 8; i++) { // precompute the shade colors
		cdata->btnShades[i] = shade(palette.button().color(), shadeFactors[i]);
		cdata->bgShades[i] = shade(palette.window().color(), shadeFactors[i]);
	}

	cdata->spots[0] = shade(palette.highlight().color(), 1.62);
	cdata->spots[1] = shade(palette.highlight().color(), 1.05);
	cdata->spots[2] = shade(palette.highlight().color(), 0.72);

	QImage dot, radioInconsistent, inconsistent, outline, circle, check, base;

	dot = colorize_bit (dot_intensity, dot_alpha, palette.highlight().color());
	radioInconsistent = generate_bit (inconsistent_alpha, palette.highlight().color());
	outline = generate_bit (outline_alpha, cdata->btnShades[6]);

	QImage composite (RADIO_SIZE, RADIO_SIZE, QImage::Format_ARGB32);

	for (i = 0; i < 2; i++) {
		composite.fill (Qt::transparent);
		composeImage (composite, outline);

		if (i == 0) {
			circle = generate_bit (circle_alpha, QColor(Qt::white));
		} else {
			circle = generate_bit (circle_alpha, palette.mid().color());
		}

		composeImage (composite, circle);
		cdata->radioPix[i*3+0] = QPixmap::fromImage(composite);

		QImage activeImg = composite;
		composeImage (activeImg, dot);
		cdata->radioPix[i*3+1] = QPixmap::fromImage(activeImg);

		QImage incImg = composite;
		composeImage (incImg, radioInconsistent);
		cdata->radioPix[i*3+2] = QPixmap::fromImage(incImg);
	}

	check = generate_bit (check_alpha, palette.highlight().color());
	inconsistent = generate_bit (check_inconsistent_alpha, palette.highlight().color());

	for (i = 0; i < 2; i++) {
		if (i == 0) {
			base = generate_bit (check_base_alpha, QColor(Qt::white));
		} else {
			base = generate_bit (check_base_alpha, palette.mid().color());
		}

		composite.fill (cdata->btnShades[6].rgb());
		composeImage (composite, base);
		cdata->checkPix[i*3+0] = QPixmap::fromImage(composite);

		composeImage (composite, check);
		cdata->checkPix[i*3+1] = QPixmap::fromImage(composite);

		composite.fill (cdata->btnShades[6].rgb());
		composeImage (composite, base);
		composeImage (composite, inconsistent);
		cdata->checkPix[i*3+2] = QPixmap::fromImage(composite);
	}	

	// GTK check marks: 0 is highlighted, 1 is normal 
	check = generate_bit (checkmark, palette.highlightedText().color());
	cdata->checkMark[0] = QPixmap::fromImage(check);
	check = generate_bit (checkmark, palette.buttonText().color());
	cdata->checkMark[1] = QPixmap::fromImage(check);
	
	return cdata;
}

QSharedPointer<const BluecurveStyle::BluecurveColorData>
BluecurveStyle::lookupData (const QPalette &palette) const
{
	const auto key = paletteKey(palette);
	if (auto *entry = m_dataCache.object(key))
		return *entry;

	QSharedPointer<const BluecurveColorData> cdata(realizeData(palette));
	m_dataCache.insert(key, new QSharedPointer<const BluecurveColorData>(cdata));
	return cdata;
}

QPixmap
BluecurveStyle::iconPixmap(const QIcon &icon, const QSize &size,
						   QIcon::Mode mode, QIcon::State state, const QStyleOption *opt,
						   const QPainter *p, const QWidget *widget) const
{
	if (icon.isNull())
		return QPixmap();
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	Q_UNUSED(widget);
	const QPixmap pm = icon.pixmap(size, getDpr(p), QIcon::Normal, state);
#else
	Q_UNUSED(p);
	const QPixmap pm = icon.pixmap(widget ? widget->window()->windowHandle() : nullptr,
								   size, QIcon::Normal, state);
#endif	
	return proxy()->generatedIconPixmap(mode, pm, opt);
}

QPixmap
BluecurveStyle::generatedIconPixmap(QIcon::Mode iconMode, const QPixmap &pixmap,
									const QStyleOption *opt) const
{
	if (iconMode == QIcon::Disabled)
		return pixmap_saturate_and_pixelate(pixmap, 0.8, true);
	if (iconMode == QIcon::Active)
		return pixmap_saturate_and_pixelate(pixmap, 1.2, false);
	return QCommonStyle::generatedIconPixmap(iconMode, pixmap, opt);
}

void
BluecurveStyle::drawLightBevel(QPainter *p, const QRect &rect, const QPalette &palette,
							   bool sunken, int lineWidth, const QBrush *fill,
							   bool btnPal, bool dark) const
{
	if (!p || rect.isEmpty())
		return;
	
	// Set the colors used
	const auto cdata = lookupData(palette);
	const QColor &border = btnPal ? (dark ? cdata->btnShades[6] : cdata->btnShades[5])
								  : (dark ? cdata->bgShades[6] : cdata->bgShades[5]);
	const QColor light = Qt::white;
	const QColor &shadow = btnPal ? cdata->btnShades[2] : cdata->bgShades[2];

	// Draw the bevel
	draw3dBevel(p, rect, sunken, lineWidth, border, light, shadow, fill);
}

void
BluecurveStyle::drawGradientBox(QPainter *p, const QRect &rect, const QPalette &palette,
								GradientStyle style, bool horizontal) const
{
	if (!p || rect.isEmpty())
		return;
	const auto cdata = lookupData(palette);

	const bool progress = (style == GradientStyle::ProgressBar);
	const qreal shade1 = progress ? 0.92 : 0.9;
	const qreal shade2 = progress ? 1.66 : 1.2;
	const QColor &border = progress ? cdata->spots[1] : cdata->spots[2];
	const QColor &shadow = progress ? cdata->spots[2] : cdata->spots[1];

	// Gradient...
	QLinearGradient gradient(0, 0, horizontal ? 1 : 0, horizontal ? 0 : 1);
	gradient.setCoordinateMode(QGradient::ObjectBoundingMode);
	gradient.setColorAt(0, shade(palette.highlight().color(), shade1));
	gradient.setColorAt(1, shade(palette.highlight().color(), shade2));
	const QBrush gradBrush(gradient);

	// Draw the bevel
	draw3dBevel(p, rect, false, proxy()->pixelMetric(PM_DefaultFrameWidth),
				border, cdata->spots[0], shadow, &gradBrush);
}

void
BluecurveStyle::drawItemText(QPainter *painter, const QRect &rect, int alignment, const QPalette &pal,
							 bool enabled, const QString& text, QPalette::ColorRole textRole) const
{
	if (!painter || text.isEmpty())
		return;
	QPen savedPen;
	if (textRole != QPalette::NoRole) {
		savedPen = painter->pen();
		painter->setPen(QPen(pal.brush(textRole), savedPen.widthF()));
	}
	if (!enabled) {
		if (proxy()->styleHint(SH_DitherDisabledText)) {
			QRect br;
			painter->drawText(rect, alignment, text, &br);
			painter->fillRect(br, QBrush(painter->background().color(), Qt::Dense5Pattern));
			if (textRole != QPalette::NoRole)
				painter->setPen(savedPen);
			return;
		} else if (proxy()->styleHint(SH_EtchDisabledText)) {
			const QPen pen = painter->pen();
			painter->setPen(Qt::white); // Compared to QStyle's default implementation, Bluecurve *always* uses white etching
			painter->drawText(rect.translated(1, 1), alignment, text);
			painter->setPen(pen);
		}
	}
	painter->drawText(rect, alignment, text);
	if (textRole != QPalette::NoRole)
		painter->setPen(savedPen);
}

void
BluecurveStyle::drawPrimitive(PrimitiveElement pe, const QStyleOption *opt,
							  QPainter *p, const QWidget *widget) const
{
	if (!p || !opt)
		return;
	const auto cdata = lookupData(opt->palette);
	
	switch (pe) {
	// BUTTONS
	// -------------------------------------------------------------------
	case PE_PanelButtonCommand:
	case PE_PanelButtonBevel:
	case PE_PanelButtonTool:
	case PE_IndicatorButtonDropDown: {		
		const QStyleOptionButton *button = qstyleoption_cast<const QStyleOptionButton *>(opt);
		const bool enabled = opt->state & State_Enabled;
		const bool isDefault = button && (button->features & QStyleOptionButton::DefaultButton);
		const bool flat = (button && (button->features & QStyleOptionButton::Flat))
			|| (opt->state & State_AutoRaise)
			|| (!(opt->state & (State_Raised | State_Sunken)) && !isDefault);
		const QBrush *fill = &opt->palette.button(); // default to the standard button fill

		if (enabled && (opt->state & State_Sunken))
			fill = &opt->palette.mid();
		else if (enabled && (opt->state & State_MouseOver))
			fill = &opt->palette.midlight();
		else if (opt->state & State_On)
			fill = enabled ? &opt->palette.mid() : &opt->palette.button();
		else if (flat)
			// flat buttons should never be filled in
			fill = nullptr;

		if (fill) // buttons with no fill should have no border
			drawLightBevel(p, opt->rect, opt->palette, opt->state & (State_On | State_Sunken),
						   proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget), fill, true, true);

		if (fill && enabled && isDefault)
			// For default buttons, we draw a black border instead of the standard light bevel border
			proxy()->drawPrimitive(PE_FrameDefaultButton, opt, p, widget);
		break;
	}
		
	case PE_FrameButtonBevel:
	case PE_FrameButtonTool: {
		drawLightBevel(p, opt->rect, opt->palette, opt->state & (State_On | State_Sunken),
					   proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget), nullptr, true, true);
		break;
	}
		
	case PE_FrameDefaultButton: {
		if (const QStyleOptionButton *btn = qstyleoption_cast<const QStyleOptionButton *>(opt);
			(btn && (btn->features & QStyleOptionButton::Flat)) || opt->rect.isEmpty())
			break;
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		p->setPen(Qt::black);
		p->setBrush(Qt::NoBrush);
		p->drawRect(r.adjusted(0,0,-1,-1));
		p->restore();
		break;
	}

	// CLOSE TAB BUTTON
	// -------------------------------------------------------------------
	case PE_IndicatorTabClose: {
		// Set button options
		QStyleOptionButton button;
		button.QStyleOption::operator=(*opt);
		button.features = QStyleOptionButton::Flat;

		// Fetch the icon (N.B. SP_TabCloseButton was introduced in Qt 6.4)	
		const auto *d = static_cast<const QCommonStylePrivate *>(d_ptr.data());
		if (d && d->tabBarcloseButtonIcon.isNull()) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
			d->tabBarcloseButtonIcon = QIcon::fromTheme(QStringLiteral("tab-close"),
														proxy()->standardIcon(SP_TabCloseButton, opt, widget));
#else
			d->tabBarcloseButtonIcon = QIcon::fromTheme(QStringLiteral("tab-close"),
														proxy()->standardIcon(SP_TitleBarCloseButton, opt, widget));
#endif
		}
		button.icon = d ? d->tabBarcloseButtonIcon : QIcon();
		const int iconExtent = proxy()->pixelMetric(QStyle::PM_SmallIconSize, opt, widget);
		button.iconSize = QSize(iconExtent, iconExtent);

		// Draw the button
		proxy()->drawPrimitive(PE_PanelButtonTool, &button, p, widget);
		proxy()->drawControl(CE_PushButtonLabel, &button, p, widget);
		break;
	}
		
	// CHECK/RADIO INDICATORS
	// -------------------------------------------------------------------
	case PE_IndicatorMenuCheckMark: {
		if (opt->rect.isEmpty())
			break;
		
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		const QPoint qp = QPoint(r.center().x() - RADIO_SIZE/2, 
								 r.center().y() - RADIO_SIZE/2);
		if ((opt->state & State_Enabled) && (opt->state & State_Selected))
			p->drawPixmap(qp, cdata->checkMark[0]);
		else
			p->drawPixmap(qp, cdata->checkMark[1]);

		p->restore();
		break;		
	}

	case PE_IndicatorCheckBox: {
		if (opt->rect.isEmpty())
			break;
		
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		int pix = 0;
		if (opt->state & State_Sunken)
			pix += 3;
			
		if (opt->state & State_On)
			pix += 1;
		else if (opt->state & State_NoChange)
			pix += 2;

		const QPixmap checkPix = cdata->checkPix[pix];
		const int xoffset = r.width()/2 - checkPix.width()/2;
		const int yoffset = r.height()/2 - checkPix.height()/2;

		p->drawPixmap(r.x() + xoffset, r.y() + yoffset, checkPix);
		p->restore();
		break;
	}

	case PE_IndicatorRadioButton: {
		if (opt->rect.isEmpty())
			break;
		
		p->save();
		const QRect r = scalePainter(p, opt->rect);

		int pix = 0;
		if (opt->state & State_Sunken)
			pix += 3;

		if (opt->state & State_On)
			pix += 1;
		else if (opt->state & State_NoChange)
			pix += 2;

		const QPixmap &radioPix = cdata->radioPix[pix];
		const int xoffset = r.width()/2 - radioPix.width()/2;
		const int yoffset = r.height()/2 - radioPix.height()/2;

		p->drawPixmap(r.x() + xoffset, r.y() + yoffset, radioPix);
		p->restore();
		break;
	}

	// SEPARATORS AND HANDLES
	// -------------------------------------------------------------------
	case PE_IndicatorToolBarHandle: {
		if (opt->rect.isEmpty())
			break;
		
		// Background fill
		p->fillRect(opt->rect, opt->palette.window());

		p->save();
		const QRect r = scalePainter(p, opt->rect);

		if (opt->state & State_Horizontal) {
			// calculate the number of line and then centre them
			const int nLines = (r.height() - 6) / 5;
			if (nLines > 0) {
				const int xx = r.left() + (r.width() - 4) / 2;
				int yy = r.top() + (r.height() - nLines * 5) / 2;

				for (int i = 0; i < nLines; yy += 5, i++) {
					p->setPen(cdata->bgShades[5]);
					p->drawLine(xx, yy + 3, xx + 3, yy);
					p->setPen(Qt::white);
					p->drawLine(xx, yy + 4, xx + 3, yy + 1);
				}
			}
		} else {
			const int nLines = (r.width() - 6) / 5;
			if (nLines > 0) {
				int xx = r.left() + (r.width() - nLines * 5) / 2;
				const int yy = r.top() + (r.height() - 4) / 2;

				for (int i = 0; i < nLines; xx += 5, i++) {
					p->setPen(cdata->bgShades[5]);
					p->drawLine(xx + 3, yy, xx, yy + 3);
					p->setPen(Qt::white);
					p->drawLine(xx + 4, yy, xx + 1, yy + 3);
				}
			}
		}

		p->restore();
		break;
	}

	case PE_IndicatorToolBarSeparator: {
		if (opt->rect.isEmpty())
			break;
		
		const int extent = (opt->state & State_Horizontal) ? opt->rect.height() : opt->rect.width();
		if (extent > 20) {
			p->save();
			const QRect r = scalePainter(p, opt->rect);
			if (opt->state & State_Horizontal) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(r.center().x() - 1, r.top() + 6, r.center().x() - 1, r.bottom() - 6);
				p->setPen(cdata->bgShades[3]);
				p->drawLine(r.center().x(), r.top() + 6, r.center().x(), r.bottom() - 6);
			} else {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(r.left() + 6, r.center().y() - 1, r.right() - 6, r.center().y() - 1);
				p->setPen(cdata->bgShades[3]);
				p->drawLine(r.left() + 6, r.center().y(), r.right() - 6, r.center().y());
			}
			p->restore();
		} else {
			QCommonStyle::drawPrimitive(pe, opt, p, widget);
		}

		break;		
	}

	case PE_IndicatorDockWidgetResizeHandle: {
		// The dock widget resize handle should be drawn identically to a splitter,
		// just how GTK does things.
		QStyleOption dockWidgetHandle(*opt);
		const bool horizontal = opt->state & State_Horizontal;
		dockWidgetHandle.state.setFlag(State_Horizontal, !horizontal);
		proxy()->drawControl(CE_Splitter, &dockWidgetHandle, p, widget);
		break;
	}

	// FRAMES
	// -------------------------------------------------------------------
	case PE_Frame: {
		if (widget && widget->inherits("QComboBoxPrivateContainer")) {
			proxy()->drawPrimitive(PE_FrameMenu, opt, p, widget);
			break;
		}
		const int lw = proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget);
		drawLightBevel(p, opt->rect, opt->palette, opt->state & State_Sunken, lw);
		break;
	}
		
	case PE_FrameWindow:
	case PE_FrameDockWidget: {
		const QStyleOptionFrame *frame = qstyleoption_cast<const QStyleOptionFrame *>(opt);
		const int lw = frame ? frame->lineWidth :
			proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget);
		drawLightBevel(p, opt->rect, opt->palette, opt->state & State_Sunken, lw);
		break;
	}

	case PE_FrameMenu: {
		const int lw = proxy()->pixelMetric(PM_MenuPanelWidth, opt, widget);
		drawLightBevel(p, opt->rect, opt->palette, false, lw, nullptr, true); // never sink menus!
		break;
	}
	
	case PE_FrameTabWidget: {
		// For the tab frame, always use the tab bar overlap, to keep consistency with the tabs
		// themselves
		drawLightBevel(p, opt->rect, opt->palette, false, proxy()->pixelMetric(PM_TabBarBaseOverlap, opt, widget),
					   nullptr, false, true);
		break;
	}

	case PE_FrameLineEdit: {
		const QStyleOptionFrame *lineedit = qstyleoption_cast<const QStyleOptionFrame *>(opt);
		if (!lineedit)
			break;

		draw3dBevel(p, lineedit->rect, true, lineedit->lineWidth,
					cdata->btnShades[5], Qt::white, cdata->btnShades[1]);
		
		break;
	}

	case PE_FrameTabBarBase: {
		const QStyleOptionTabBarBase *tbb = qstyleoption_cast<const QStyleOptionTabBarBase *>(opt);
		if (!tbb || tbb->rect.isEmpty())
			break;

		p->save();
		const QRect r = scalePainter(p, tbb->rect);

		// For the tab bar base, simply draw the side of the light bevel facing the tab bar
		switch (tbb->shape) {
		case QTabBar::RoundedNorth:
		case QTabBar::TriangularNorth: {
			p->setPen(cdata->bgShades[6]);
			p->drawLine(r.left(), r.top(), r.right(), r.top());
			p->setPen(Qt::white);
			p->drawLine(r.left(), r.top() + 1, r.right(), r.top() + 1);
			break;
		}
		case QTabBar::RoundedSouth:
		case QTabBar::TriangularSouth: {
			p->setPen(cdata->bgShades[6]);
			p->drawLine(r.left(), r.bottom(), r.right(), r.bottom());
			p->setPen(cdata->bgShades[2]);
			p->drawLine(r.left(), r.bottom() - 1, r.right(), r.bottom() - 1);
			break;
		}
		case QTabBar::RoundedWest:
		case QTabBar::TriangularWest: {
			p->setPen(cdata->bgShades[6]);
			p->drawLine(r.left(), r.top(), r.left(), r.bottom());
			p->setPen(Qt::white);
			p->drawLine(r.left() + 1, r.top(), r.left() + 1, r.bottom());
			break;
		}
		case QTabBar::RoundedEast:
		case QTabBar::TriangularEast: {
			p->setPen(cdata->bgShades[6]);
			p->drawLine(r.right(), r.top(), r.right(), r.bottom());
			p->setPen(cdata->bgShades[2]);
			p->drawLine(r.right() - 1, r.top(), r.right() - 1, r.bottom());
			break;		   
		}
		}

		p->restore();
		break;
	}

	case PE_FrameGroupBox: {
		const QStyleOptionFrame *frame = qstyleoption_cast<const QStyleOptionFrame *>(opt);
		if (!frame)
			break;

		p->save();
		p->setBrush(Qt::NoBrush);
		const QRect r = scalePainter(p, frame->rect);

		if (frame->features & QStyleOptionFrame::Flat) {
			if (r.width() < 2 || r.height() < 2) {
				p->restore();
				break;
			}
			
			// If the frame is flat, draw only the top part
			p->setPen(cdata->bgShades[3]);
			p->drawLine(r.left(), r.y(), r.right(), r.y());
			p->setPen(cdata->bgShades[0]);
			p->drawLine(r.left(), r.y() + 1, r.right(), r.y() + 1);			
		} else {
			if (r.width() < 5 || r.height() < 5) {
				p->restore();
				break;
			}
			
			// Dark part
			p->setPen(cdata->bgShades[3]);
			p->drawRect(r.adjusted(0, 0, -2, -2));

			// Light part
			p->setPen(cdata->bgShades[0]);
			p->drawLine(r.x() + 1, r.y() + 1, r.x() + 1, r.y() + r.height() - 3);
			p->drawLine(r.x() + 2, r.y() + 1, r.x() + r.width() - 3, r.y() + 1);
			p->drawLine(r.x(), r.y() + r.height() - 1, r.x() + r.width() - 1, r.y() + r.height() - 1);
			p->drawLine(r.x() + r.width() - 1, r.y(), r.x() + r.width() - 1, r.y() + r.height() - 2);
		}

		p->restore();		
		break;
	}
		
	case PE_FrameFocusRect: {
		if (opt->rect.isEmpty())
			break;
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		p->setPen(cdata->bgShades[6]);
		const int rw = r.width(), rh = r.height(), rx = r.x(), ry = r.y();
		for (int x = 0; x < rw; x += 2) { // Top line
			p->drawPoint(rx + x, ry);
		}
		for (int y = 0; y < rh; y += 2) { // Left line
			p->drawPoint(rx, ry + y);
		}
		if (rw & 1) { // Odd width, top line one pixel short
			for (int y = 2; y < rh; y += 2) { // Right line
				p->drawPoint(rx + rw - 1, ry + y);
			}
		} else { // Even width, top line symmetrical
			for (int y = 1; y < rh; y += 2) { // Right line
				p->drawPoint(rx + rw - 1, ry + y);
			}
		}
		if (rh & 1) { // Odd height
			for (int x = 0; x < rw; x += 2) { // Bottom line
				p->drawPoint(rx + x, ry + rh - 1);
			}
		} else {
			for (int x = 1; x < rw; x += 2) { // Bottom line
				p->drawPoint(rx + x, ry + rh - 1);
			}
		}

		p->restore();		
		break;
	}

	case PE_FrameStatusBarItem: {
		// GTK 2 never drew frames around status bar items, so just bail...
		break;
	}

	// PANELS
	// -------------------------------------------------------------------
	case PE_PanelLineEdit: {
		const QStyleOptionFrame *lineedit = qstyleoption_cast<const QStyleOptionFrame *>(opt);
		if (!lineedit)
			break;

		p->fillRect(lineedit->rect, lineedit->palette.base());
		if (lineedit->lineWidth > 0)
			proxy()->drawPrimitive(PE_FrameLineEdit, lineedit, p, widget);
		break;
	}

	case PE_PanelMenu: {
		// Do *only* the fill here, the menu frame is handled by
		// PE_FrameMenu
		if (opt->rect.isEmpty())
			break;
		p->fillRect(opt->rect, opt->palette.button());
		break;
	}
	
	case PE_PanelMenuBar: {
		if (opt->rect.isEmpty())
			break;
		
		p->fillRect(opt->rect, opt->palette.button());
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		p->setPen(cdata->btnShades[3]);
		p->drawLine(r.left(), r.bottom(), r.right(), r.bottom());

		p->restore();		
		break;
	}

	case PE_PanelStatusBar: {
		if (opt->rect.isEmpty())
			break;
		
		p->fillRect(opt->rect, opt->palette.window());
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		p->setPen(cdata->bgShades[3]);
		p->drawLine(r.left(), r.top(), r.right(), r.top());
		p->setPen(cdata->bgShades[0]);
		p->drawLine(r.left(), r.top()+1, r.right(), r.top()+1);

		p->restore();		
		break;
	}

	case PE_PanelToolBar: {
		if (opt->rect.isEmpty())
			break;
		
		p->fillRect(opt->rect, opt->palette.window());
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		if (opt->state & State_Horizontal) {
			p->setPen(cdata->bgShades[0]);
			p->drawLine(r.left(), r.top(), r.right(), r.top());
			p->setPen(cdata->bgShades[3]);
			p->drawLine(r.left(), r.bottom(), r.right(), r.bottom());
		} else {
			p->setPen(cdata->bgShades[0]);
			p->drawLine(r.left(), r.top(), r.left(), r.bottom());
			p->setPen(cdata->bgShades[3]);
			p->drawLine(r.right(), r.top(), r.right(), r.bottom());
		}

		p->restore();		
		break;
	}

	// ARROWS
	// -------------------------------------------------------------------
	case PE_IndicatorArrowUp:
	case PE_IndicatorArrowDown:
	case PE_IndicatorArrowRight:
	case PE_IndicatorArrowLeft: {
		// Scale the painter before drawing the arrows
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		// get button geometry
		// add 1px of margin to make room for arrow shadow
		int x,y,width,height;
		r.adjusted(1,1,-1,-1).getRect(&x, &y, &width, &height);

		if (width <= 0 || height <= 0) {
			p->restore();
			break;
		}
		calculate_arrow_geometry(pe, x, y, width, height);
		if (width <= 0 || height <= 0) {
			p->restore();
			break;
		}

		// Some callers never bother setting State_Enabled for indicator arrows, even though
		// the widget itself is enabled, so we account for that...
		const bool enabled = (opt->state & State_Enabled)
			|| (opt->palette.currentColorGroup() != QPalette::Disabled
				&& (!widget || widget->isEnabled()));
		if ( enabled )
			p->setPen( opt->state & State_Selected ? opt->palette.highlightedText().color() :
					   ((opt->state & (State_MouseOver | State_Sunken)) ? opt->palette.buttonText().color() : cdata->btnShades[7]));
		else {
			p->setPen(Qt::white);
			drawArrow(p, pe, x+1, y+1, width, height);
			p->setPen(opt->palette.color(QPalette::Disabled, QPalette::ButtonText));
		}

		drawArrow(p, pe, x, y, width, height);

		p->restore();		
		break;
	}
	case PE_IndicatorHeaderArrow: {
		const QStyleOptionHeader *header = qstyleoption_cast<const QStyleOptionHeader *>(opt);
		if (!header || (header->sortIndicator == QStyleOptionHeader::None))
			break;

		proxy()->drawPrimitive((header->sortIndicator == QStyleOptionHeader::SortUp) ?
							   PE_IndicatorArrowUp : PE_IndicatorArrowDown, header, p, widget);		
		break;
	}
	case PE_IndicatorSpinUp:
		proxy()->drawPrimitive(PE_IndicatorArrowUp, opt, p, widget);
		break;
	case PE_IndicatorSpinDown:
		proxy()->drawPrimitive(PE_IndicatorArrowDown, opt, p, widget);
		break;

	case PE_IndicatorBranch: {
		if (!(opt->state & State_Children))
			break;

		constexpr int expanderSize = 14;
		const int w = qMin(opt->rect.width(), expanderSize);
		const int h = qMin(opt->rect.height(), expanderSize);
		if (w <= 0 || h <= 0)
			break;

		QStyleOption arrow(*opt);
		arrow.rect = QRect(0, 0, w, h);
		arrow.rect.moveCenter(opt->rect.center());

		// Avoid drawing a white highlighted arrow on an unhighlighted branch area
		if (!proxy()->styleHint(SH_ItemView_ShowDecorationSelected, opt, widget))
			arrow.state &= ~State_Selected;

		proxy()->drawPrimitive((opt->state & State_Open) ? PE_IndicatorArrowDown :
							   ((opt->direction == Qt::RightToLeft) ? PE_IndicatorArrowLeft : PE_IndicatorArrowRight),
							   &arrow, p, widget);
		break;
	}

	case PE_IndicatorColumnViewArrow: {
		QStyleOption arrow(*opt);
		const int w = qMin(opt->rect.width(), MENU_ARROW_WIDTH);
		const int h = qMin(opt->rect.height(), MENU_ARROW_HEIGHT);
		arrow.rect = QRect(opt->rect.x() + (opt->rect.width() - w) / 2,
						   opt->rect.y() + (opt->rect.height() - h) / 2,
						   w, h);

		proxy()->drawPrimitive((opt->direction == Qt::RightToLeft) ?
							   PE_IndicatorArrowLeft : PE_IndicatorArrowRight,
							   &arrow, p, widget);
		break;
	}

	// PROGRESS CHUNK
	// -------------------------------------------------------------------
	case PE_IndicatorProgressChunk: {
		drawGradientBox(p, opt->rect, opt->palette, GradientStyle::ProgressBar, !(opt->state & State_Horizontal));
		break;
	}
		
	default: {
		QCommonStyle::drawPrimitive(pe, opt, p, widget);
		break;
	}
	}
}

void
BluecurveStyle::drawControl(ControlElement control, const QStyleOption *opt,
							QPainter *p, const QWidget *widget) const
{
	if (!p || !opt)
		return;
	const auto cdata = lookupData(opt->palette);
	
	switch (control) {
	// CHECK/RADIO
	// -------------------------------------------------------------------
	case CE_CheckBox:
	case CE_RadioButton: {
		const bool isQuick = opt->styleObject && opt->styleObject->inherits("QQuickItem");
		if (!isQuick && (opt->state & State_Enabled) && (opt->state & State_MouseOver))
			// draw the highlight if hovered, and then pass on to QCommonStyle.
			// NB: due to how qt quick handles checks/radios, we skip drawing the highlight
			// if the check/radio is inside of qt quick.
			p->fillRect(opt->rect, opt->palette.midlight());
		QCommonStyle::drawControl(control, opt, p, widget);
		break;
	}

	// TOOLBAR
	// -------------------------------------------------------------------	
	case CE_ToolBar: {
		proxy()->drawPrimitive(PE_PanelToolBar, opt, p, widget);
		break;
	}

	// SPLITTER
	// -------------------------------------------------------------------
	case CE_Splitter: {
		if (opt->rect.isEmpty())
			break;
		
		// Always draw the background
		p->fillRect(opt->rect, ((opt->state & State_Enabled) && (opt->state & State_MouseOver)) ?
					opt->palette.midlight() : opt->palette.window());		
		p->save();
		const QRect r = scalePainter(p, opt->rect);

		// Only draw the stipple if we have space
		const bool horizontal = opt->state & State_Horizontal;
		if ((horizontal && (r.height() < 25)) || (!horizontal && (r.width() < 25))) {
			p->restore();
			break;
		}

		if (opt->state & State_Horizontal) {
			const int xx = r.left() + (r.width() - 4) / 2;
			int yy = r.top() + (r.height() - 25) / 2;

			for (int i = 0; i < 5; yy += 5, i++) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(xx, yy + 3, xx + 3, yy);
				p->setPen(Qt::white);
				p->drawLine(xx, yy + 4, xx + 3, yy + 1);
			}			
		} else {
			int xx = r.left() + (r.width() - 25) / 2;
			const int yy = r.top() + (r.height() - 4) / 2;

			for (int i = 0; i < 5; xx += 5, i++) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(xx + 3, yy,
							xx, yy + 3);
				p->setPen(Qt::white);
				p->drawLine(xx + 4, yy,
							xx + 1, yy + 3);
			}
		}

		p->restore();
		break;
	}

	// RUBBER BAND
	// -------------------------------------------------------------------
	case CE_RubberBand: {
		if (opt->rect.isEmpty())
			break;
		
		p->save();
		const QRect r = scalePainter(p, opt->rect);

		const QColor penCol = opt->palette.highlight().color();
		QColor brushCol = penCol;
		brushCol.setAlphaF(0.5);
		
		p->setPen(penCol);
		p->setBrush(QBrush(brushCol));
		p->drawRect(r.adjusted(0, 0, -1, -1));

		p->restore();
		break;
	}

	// SCROLLBAR
	// -------------------------------------------------------------------
	case CE_ScrollBarAddLine:
	case CE_ScrollBarSubLine: {
		const QStyleOptionSlider *scrollbar = qstyleoption_cast<const QStyleOptionSlider *>(opt);
		if (!scrollbar)
			break;

		// Compute state for the button (if the scrollbar is at the edge, it *must* be disabled)
		const bool isMin = (scrollbar->sliderPosition <= scrollbar->minimum);
		const bool isMax = (scrollbar->sliderPosition >= scrollbar->maximum);
		const bool atSubEnd = scrollbar->upsideDown ? isMax : isMin;
		const bool atAddEnd = scrollbar->upsideDown ? isMin : isMax;
		const bool disabled = ((control == CE_ScrollBarSubLine) && atSubEnd)
			|| ((control == CE_ScrollBarAddLine) && atAddEnd);

		// Palette used for the buttons
		QPalette pal = scrollbar->palette;
		if (disabled)
			pal.setCurrentColorGroup(QPalette::Disabled);

		// state flags
		QStyle::State state = scrollbar->state;
		if (disabled && (scrollbar->state & State_Enabled)) {
			state &= ~(State_Enabled | State_Sunken | State_MouseOver);
			state |= State_Raised;
		} else if (!(state & State_Sunken))
			state |= State_Raised;
		
		// Draw button background
		QStyleOptionButton btn;
		btn.QStyleOption::operator=(*scrollbar);
		btn.palette = pal;
		btn.state = state;
		proxy()->drawPrimitive(PE_PanelButtonBevel, &btn, p, widget);

		// Determine arrow PE to use
		const bool reverse = (scrollbar->direction == Qt::RightToLeft);
		PrimitiveElement pe;
		if (scrollbar->state & State_Horizontal) {
			if (control == CE_ScrollBarAddLine)
				pe = reverse ? PE_IndicatorArrowLeft : PE_IndicatorArrowRight;
			else
				pe = reverse ? PE_IndicatorArrowRight : PE_IndicatorArrowLeft;
		} else {
			if (control == CE_ScrollBarAddLine)
				pe = PE_IndicatorArrowDown;
			else
				pe = PE_IndicatorArrowUp;
		}

		// Draw arrow
		QStyleOption arrow(*scrollbar);
		arrow.palette = pal;
		const int margin = proxy()->pixelMetric(PM_DefaultFrameWidth, scrollbar, widget) + 1;
		arrow.rect = scrollbar->rect.adjusted(margin,margin,-margin,-margin);
		arrow.state = state;
		proxy()->drawPrimitive(pe, &arrow, p, widget);
	  
		break;
	}

	case CE_ScrollBarSubPage:
	case CE_ScrollBarAddPage: {
		if (opt->rect.isEmpty())
			break;
		p->fillRect(opt->rect, cdata->bgShades[3]);

		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		p->setPen(cdata->bgShades[5]);
		if (opt->state & State_Horizontal) {
			p->drawLine(r.left(), r.top(), r.right(), r.top());
			p->drawLine(r.left(), r.bottom(), r.right(), r.bottom());
		} else {
			p->drawLine(r.left(), r.top(), r.left(), r.bottom());
			p->drawLine(r.right(), r.top(), r.right(), r.bottom());
		}

		p->restore();		
		break;
	}

	case CE_ScrollBarSlider: {
		// Slider background				
		drawLightBevel(p, opt->rect, opt->palette, false, proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget),
					   ((opt->state & State_Enabled) && (opt->state & State_MouseOver)) ?
					   &opt->palette.midlight() : &opt->palette.button(), true, true);

		const bool horizontal = opt->state & State_Horizontal;
		const int minLength = proxy()->pixelMetric(PM_ScrollBarSliderMin, opt, widget);
		if (horizontal && opt->rect.width() < minLength)
			break;
		if (!horizontal && opt->rect.height() < minLength)
			break;

		p->save();
		const QRect r = scalePainter(p, opt->rect);
		const int x1 = horizontal ? (r.x() + r.width() / 2 - 8) : (r.x() + (r.width() - 6) / 2);
		const int y1 = horizontal ? (r.y() + (r.height() - 6) / 2) : (r.y() + r.height() / 2 - 8);
		
		// Scrollbar diagonal handle
		p->setPen(cdata->btnShades[5]);
		if (horizontal) {
			p->drawLine(x1 + 5, y1, x1, y1 + 5);
			p->drawLine(x1 + 5 + 5, y1,	x1 + 5, y1 + 5);
			p->drawLine(x1 + 5 + 5*2, y1, x1 + 5*2, y1 + 5);
		} else {
			p->drawLine(x1 + 5, y1,	x1, y1 + 5);
			p->drawLine(x1 + 5, y1 + 5,	x1, y1 + 5 + 5);
			p->drawLine(x1 + 5, y1 + 5*2, x1, y1 + 5 + 5*2);
		}

		p->setPen(Qt::white);
		if (horizontal) {
			p->drawLine(x1 + 5, y1+1, x1 + 1, y1 + 5);
			p->drawLine(x1 + 5 + 5, y1 + 1,	x1 + 1 + 5, y1 + 5);
			p->drawLine(x1 + 5 + 5*2, y1 + 1, x1 + 1 + 5*2, y1 + 5);
		} else {
			p->drawLine(x1 + 5, y1 + 1,	x1 + 1, y1 + 5);
			p->drawLine(x1 + 5, y1 + 1 + 5,	x1 + 1, y1 + 5 + 5);
			p->drawLine(x1 + 5, y1 + 1 + 5*2, x1 + 1, y1 + 5 + 5*2);
		}

		p->restore();		
		break;
	}

	// HEADER SECTION
	// -------------------------------------------------------------------		
	case CE_HeaderSection: {
		// here, gtk 2 would draw a button, however we follow qt3's convention instead
		drawLightBevel(p, opt->rect, opt->palette, opt->state & State_Sunken,
					   proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget),
					   &opt->palette.button(), true);
		break;
	}

	case CE_HeaderLabel: {
		const QStyleOptionHeader *header = qstyleoption_cast<const QStyleOptionHeader *>(opt);
		if (!header)
			break;

		p->save();
		const bool enabled = header->state & State_Enabled;
		QRect rect = header->rect;
		if (!header->icon.isNull()) {
			const int iconExtent = proxy()->pixelMetric(PM_SmallIconSize, header, widget);
			const QRect aligned = alignedRect(header->direction, header->iconAlignment,
											  QSize(iconExtent, iconExtent), rect);
			const QPixmap pixmap = iconPixmap(header->icon, QSize(iconExtent, iconExtent),
											  enabled ? QIcon::Normal : QIcon::Disabled, 
											  QIcon::Off, header, p, widget);
			proxy()->drawItemPixmap(p, aligned, Qt::AlignCenter, pixmap);

			const int margin = proxy()->pixelMetric(QStyle::PM_HeaderMargin, header, widget);
			if (header->direction == Qt::LeftToRight)
				rect.setLeft(rect.left() + iconExtent + margin);
			else
				rect.setRight(rect.right() - iconExtent - margin);
		}
		QFontMetrics fm(header->fontMetrics);
		if (header->state & QStyle::State_On) {
			QFont fnt = p->font();
			// the font already has a weight set; don't override that
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
			const uint resolveMask = fnt.resolveMask();
#else
			const uint resolveMask = fnt.resolve();
#endif			
			if (!(resolveMask & QFont::WeightResolved)) {
				fnt.setBold(true);
				p->setFont(fnt);
				fm = QFontMetrics((p->font()));
			}
		}
		QString text = header->text;
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
		if (const QStyleOptionHeaderV2 *headerV2 = qstyleoption_cast<const QStyleOptionHeaderV2 *>(header)) {
			if (headerV2->textElideMode != Qt::ElideNone)
				text = fm.elidedText(header->text, headerV2->textElideMode, rect.width());
		}
#endif
		proxy()->drawItemText(p, rect, visualAlignment(header->direction, header->textAlignment),
							  header->palette, enabled, text, QPalette::ButtonText);
		p->restore();
		break;
	}

	// DOCK WIDGET TITLE
	// -------------------------------------------------------------------
	case CE_DockWidgetTitle: {
		const QStyleOptionDockWidget *dwOpt = qstyleoption_cast<const QStyleOptionDockWidget *>(opt);
		if (!dwOpt)
			break;

		drawLightBevel(p, dwOpt->rect, dwOpt->palette, false,
					   proxy()->pixelMetric(PM_DefaultFrameWidth, dwOpt, widget),
					   &dwOpt->palette.window());

		if (!dwOpt->title.isEmpty()) {
			const bool verticalTitleBar = dwOpt->verticalTitleBar;
			QRect r = proxy()->subElementRect(SE_DockWidgetTitleBarText, dwOpt, widget);
			if (!r.isValid())
				break;

			p->save();
			if (verticalTitleBar) {
				r = r.transposed();

				p->translate(r.left(), r.top() + r.width());
				p->rotate(-90);
				p->translate(-r.left(), -r.top());
			}

			const int indent = dwOpt->fontMetrics.descent();
			const QRect textRect = r.adjusted(indent, 0, -indent, 0);
			if (textRect.isValid()) {
				const QString title = dwOpt->fontMetrics.elidedText(
					dwOpt->title, Qt::ElideRight, textRect.width());
				const int align = visualAlignment(dwOpt->direction, Qt::AlignLeft) |
					Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextHideMnemonic;
				proxy()->drawItemText(p, textRect, align, dwOpt->palette,
									  dwOpt->state & State_Enabled, title,
									  QPalette::WindowText);
			}
			p->restore();
		}
		break;
	}
		
	// BUTTON LABELS
	// -------------------------------------------------------------------
	case CE_PushButtonLabel: {
		const QStyleOptionButton *button = qstyleoption_cast<const QStyleOptionButton *>(opt);
		if (!button)
			break;

		// set text flags
		int tf = Qt::AlignVCenter | Qt::TextShowMnemonic;
		if (!proxy()->styleHint(SH_UnderlineShortcut, button, widget))
			tf |= Qt::TextHideMnemonic;

		// rect in which we draw the button text!
		QRect textRect = button->rect;
		if (button->state & (State_Sunken | State_On))
			textRect.translate(proxy()->pixelMetric(PM_ButtonShiftHorizontal, button, widget),
							   proxy()->pixelMetric(PM_ButtonShiftVertical, button, widget));

		if (button->features & QStyleOptionButton::HasMenu) {
			// If the button has a menu, we need to shift the contents to make way for the
			// menu indicator
			const int indicatorSize = proxy()->pixelMetric(PM_MenuButtonIndicator, button, widget);
			if (button->direction == Qt::RightToLeft)
				textRect.adjust(indicatorSize, 0, 0, 0);
			else
				textRect.adjust(0, 0, -indicatorSize, 0);
		}

		if (!button->icon.isNull()) {
			// Draw the pixmap
			const QIcon::Mode mode = button->state & State_Enabled ?
				((button->state & State_MouseOver) && !(button->state & State_Sunken) ? QIcon::Active : QIcon::Normal)
				: QIcon::Disabled;
			const QIcon::State state = (button->state & State_On) ? QIcon::On : QIcon::Off;
			QSize iconSize = button->iconSize;
			if (!iconSize.isValid()) {
				const int iconExtent = proxy()->pixelMetric(PM_ButtonIconSize, button, widget);
				iconSize = QSize(iconExtent, iconExtent);
			}
			const QPixmap pixmap = iconPixmap(button->icon, iconSize,
											  mode, state, button, p, widget);
			
			const int pixmapWidth = pixmap.width() / pixmap.devicePixelRatio();
			const int pixmapHeight = pixmap.height() / pixmap.devicePixelRatio();
			const int iconSpacing = 4;//### 4 is currently hardcoded in QPushButton::sizeHint()
			
			int labelWidth = pixmapWidth;
			const int labelHeight = pixmapHeight;			
			if (!button->text.isEmpty()) {
				const int textWidth = button->fontMetrics.boundingRect(button->rect, tf, button->text).width();
				labelWidth += (textWidth + iconSpacing);
			}

			QRect iconRect(textRect.x() + (textRect.width() - labelWidth) / 2,
						   textRect.y() + (textRect.height() - labelHeight) / 2,
						   pixmapWidth, pixmapHeight);
			iconRect = visualRect(button->direction, textRect, iconRect);

			if (button->direction == Qt::RightToLeft)
				textRect.setRight(iconRect.left() - iconSpacing / 2);
			else
				textRect.setLeft(iconRect.left() + iconRect.width() + iconSpacing / 2 - 1);

			proxy()->drawItemPixmap(p, iconRect, Qt::AlignCenter, pixmap);

			// If we have a pixmap, align the text to the left
			tf |= visualAlignment(button->direction, Qt::AlignLeft);
		} else {
			// For an iconless button, align the text in the middle
			tf |= Qt::AlignHCenter;
		}

		proxy()->drawItemText(p, textRect, tf, button->palette, (button->state & State_Enabled),
					 button->text, QPalette::ButtonText);
		
		break;
	}
		
	case CE_ToolButtonLabel: {
		const QStyleOptionToolButton *toolbutton = qstyleoption_cast<const QStyleOptionToolButton *>(opt);
		if (!toolbutton)
			break;

		QRect rect = toolbutton->rect;
		if (toolbutton->state & (State_Sunken | State_On))
			rect.translate(proxy()->pixelMetric(PM_ButtonShiftHorizontal, toolbutton, widget),
						   proxy()->pixelMetric(PM_ButtonShiftVertical, toolbutton, widget));

		Qt::ToolButtonStyle buttonStyle = toolbutton->toolButtonStyle;
		if (buttonStyle == Qt::ToolButtonFollowStyle)
			// By default this is resolved by QStyleOptionToolButton automatically, but just in case it isn't
			// we do it ourselves...
			buttonStyle = static_cast<Qt::ToolButtonStyle>(proxy()->styleHint(SH_ToolButtonStyle, toolbutton, widget));
		const bool hasArrow = toolbutton->features & QStyleOptionToolButton::Arrow;
		
		if (((!hasArrow && toolbutton->icon.isNull()) && !toolbutton->text.isEmpty())
			|| buttonStyle == Qt::ToolButtonTextOnly) {
			int alignment = Qt::AlignCenter | Qt::TextShowMnemonic;
			if (!proxy()->styleHint(SH_UnderlineShortcut, toolbutton, widget))
				alignment |= Qt::TextHideMnemonic;
			p->save();
			p->setFont(toolbutton->font);
			const auto *d = static_cast<const QCommonStylePrivate *>(d_ptr.data());
			const QString text = d ? d->toolButtonElideText(toolbutton, rect, alignment) : toolbutton->text;
			proxy()->drawItemText(p, rect, alignment, toolbutton->palette,
								  toolbutton->state & State_Enabled, text,
								  QPalette::ButtonText);
			p->restore();
		} else {
			auto drawToolArrow = [this, toolbutton, p, widget](const QRect &arrowRect) {
				PrimitiveElement pe;
				switch (toolbutton->arrowType) {
				case Qt::LeftArrow:
					pe = PE_IndicatorArrowLeft;
					break;
				case Qt::RightArrow:
					pe = PE_IndicatorArrowRight;
					break;
				case Qt::UpArrow:
					pe = PE_IndicatorArrowUp;
					break;
				case Qt::DownArrow:
					pe = PE_IndicatorArrowDown;
					break;
				default:
					return;
				}
				QStyleOption arrowOpt(*toolbutton);
				arrowOpt.rect = arrowRect;
				arrowOpt.state &= ~State_Selected;
				proxy()->drawPrimitive(pe, &arrowOpt, p, widget);				
			};
			
			QPixmap pm;
			QSize pmSize = toolbutton->iconSize;
			if (!pmSize.isValid()) {
				const int iconExtent = proxy()->pixelMetric(PM_ToolBarIconSize, toolbutton, widget);
				pmSize = QSize(iconExtent, iconExtent);
			}
			if (!hasArrow && !toolbutton->icon.isNull()) {
				const QIcon::Mode mode = toolbutton->state & State_Enabled ?
					((toolbutton->state & State_MouseOver) && !(toolbutton->state & State_Sunken) ? QIcon::Active : QIcon::Normal)
					: QIcon::Disabled;
				const QIcon::State state = toolbutton->state & State_On ? QIcon::On : QIcon::Off;
				pm = iconPixmap(toolbutton->icon, toolbutton->rect.size().boundedTo(pmSize),
								mode, state, toolbutton, p, widget);
				pmSize = pm.size() / pm.devicePixelRatio();
			}

			if ((buttonStyle != Qt::ToolButtonIconOnly) && !toolbutton->text.isEmpty()) {
				p->save();
				p->setFont(toolbutton->font);
				QRect pr = rect,
					tr = rect;
				int alignment = Qt::TextShowMnemonic;
				if (!proxy()->styleHint(SH_UnderlineShortcut, toolbutton, widget))
					alignment |= Qt::TextHideMnemonic;

				if (buttonStyle == Qt::ToolButtonTextUnderIcon) {
					pr.setHeight(pmSize.height() + 4); //### 4 is currently hardcoded in QToolButton::sizeHint()
					tr.adjust(0, pr.height() - 1, 0, -1);
					if (!hasArrow) {
						proxy()->drawItemPixmap(p, visualRect(toolbutton->direction, rect, pr),
												Qt::AlignCenter, pm);
					} else {
						drawToolArrow(visualRect(toolbutton->direction, rect, pr));
					}
					alignment |= Qt::AlignCenter;					
				} else {
					pr.setWidth(pmSize.width() + 4); //### 4 is currently hardcoded in QToolButton::sizeHint()
					tr.adjust(pr.width(), 0, 0, 0);
					if (!hasArrow) {
						proxy()->drawItemPixmap(p, visualRect(toolbutton->direction, rect, pr),
												Qt::AlignCenter, pm);
					} else {
						drawToolArrow(visualRect(toolbutton->direction, rect, pr));
					}
					alignment |= visualAlignment(toolbutton->direction, Qt::AlignLeft) | Qt::AlignVCenter;
				}
				const auto *d = static_cast<const QCommonStylePrivate *>(d_ptr.data());
				const QString text = d ? d->toolButtonElideText(toolbutton, tr, alignment) : toolbutton->text;
				proxy()->drawItemText(p, visualRect(toolbutton->direction, rect, tr),
									  alignment, toolbutton->palette,
									  toolbutton->state & State_Enabled, text,
									  QPalette::ButtonText);
				p->restore();
			} else {
				if (hasArrow) {
					drawToolArrow(rect);
				} else {
					proxy()->drawItemPixmap(p, rect, Qt::AlignCenter, pm);
				}
			}
		}
		
		break;
	}

	// COMBOBOX LABEL
	// -------------------------------------------------------------------
	case CE_ComboBoxLabel: {
		const QStyleOptionComboBox *cb = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
		if (!cb || cb->rect.isEmpty())
			break;

		QRect editRect = proxy()->subControlRect(CC_ComboBox, cb, SC_ComboBoxEditField, widget);
		p->save();
		p->setClipRect(editRect);
		if (!cb->currentIcon.isNull()) {
			const QIcon::Mode mode = (cb->state & State_Enabled)
				? ((!cb->editable && (cb->state & State_MouseOver) && !(cb->state & State_Sunken)) ? QIcon::Active : QIcon::Normal)
				: QIcon::Disabled;
			const QPixmap pixmap = iconPixmap(cb->currentIcon, cb->iconSize,
											  mode, QIcon::Off, cb, p, widget);
			QRect iconRect(editRect);
			iconRect.setWidth(cb->iconSize.width() + 4);
			iconRect = alignedRect(cb->direction,
								   Qt::AlignLeft | Qt::AlignVCenter,
								   iconRect.size(), editRect);
			if (cb->editable)
				p->fillRect(iconRect, opt->palette.brush(QPalette::Base));
			proxy()->drawItemPixmap(p, iconRect, Qt::AlignCenter, pixmap);

			if (cb->direction == Qt::RightToLeft)
				editRect.translate(-4 - cb->iconSize.width(), 0);
			else
				editRect.translate(cb->iconSize.width() + 4, 0);
		}
		if (!cb->currentText.isEmpty() && !cb->editable) {
			// keep in sync with QLineEditPrivate::horizontalMargin = 2
#if QT_VERSION >= QT_VERSION_CHECK(6, 7, 0)
			const Qt::Alignment alignment = visualAlignment(cb->direction, cb->textAlignment);
#else
			const Qt::Alignment alignment = visualAlignment(cb->direction, Qt::AlignLeft | Qt::AlignVCenter);
#endif
			proxy()->drawItemText(p, editRect.adjusted(2, 0, -2, 0),
								  alignment,
								  cb->palette, cb->state & State_Enabled, cb->currentText);
		}
		p->restore();		
		break;
	}

	// TABBAR TABS
	// -------------------------------------------------------------------
	case CE_TabBarTabShape: {
		const QStyleOptionTab *tb = qstyleoption_cast<const QStyleOptionTab *>(opt);
		if (!tb || tb->rect.isEmpty())
			break;
		const QTabBar::Shape tbs = tb->shape;
		const bool selected = tb->state & State_Selected;
		const bool first = tb->position == QStyleOptionTab::Beginning || tb->position == QStyleOptionTab::OnlyOneTab;
		const bool last = tb->position == QStyleOptionTab::End || tb->position == QStyleOptionTab::OnlyOneTab;
		const bool reverse = tb->direction == Qt::RightToLeft;
		const bool leftmost = reverse ? last : first;
		const bool rightmost = reverse ? first : last;
		const int baseOverlap = proxy()->pixelMetric(PM_TabBarBaseOverlap, tb, widget);
		QRect tr, fr;	

		p->save();
		const QTransform dt = p->deviceTransform();
		const bool scaled = !qFuzzyCompare(getDpr(p), qreal(1.0))
			&& dt.type() <= QTransform::TxScale && !dt.isIdentity();
		tr = scalePainter(p, tb->rect);
		
		switch (tbs) {
		case QTabBar::RoundedNorth:
		case QTabBar::TriangularNorth: {
			// Rect calculations
			if (scaled)
				tr.setBottom(qRound(dt.map(QPointF(0, tb->rect.y() + tb->rect.height() - baseOverlap)).y()) + baseOverlap - 1);
			tr.adjust((selected && !leftmost) ? -1 : 0, !selected ? 1 : 0, !rightmost ? 1 : 0, 0);
			
			// Tab border
			p->setPen(cdata->bgShades[6]);
			p->drawLine(tr.left(), tr.top(), tr.right(), tr.top()); // top
			p->drawLine(tr.left(), tr.top(), tr.left(), tr.bottom() - baseOverlap); // left
			p->drawLine(tr.right(), tr.top(), tr.right(), tr.bottom() - baseOverlap); // right

			// Inner shading
			p->setPen(Qt::white);
			p->drawLine(tr.left() + 1, tr.top() + 1, tr.right() - 1, tr.top() + 1); // top
			if (selected || leftmost)
				p->drawLine(tr.left() + 1, tr.top() + 1, tr.left() + 1, tr.bottom() - (selected ? 0 : baseOverlap)); // left
			p->setPen(cdata->bgShades[2]);
			p->drawLine(tr.right() - 1, tr.top() + 1, tr.right() -1, tr.bottom() - (selected ? 0 : baseOverlap)); // right

			// Fill rectangle
			fr = tr.adjusted((selected || leftmost) ? 2 : 1, 2, -2, selected ? 0 : -baseOverlap);
			
			break;
		}

		case QTabBar::RoundedSouth:
		case QTabBar::TriangularSouth: {
			// Rect calculations
			if (scaled)
				tr.setTop(qRound(dt.map(QPointF(0, tb->rect.y() + baseOverlap)).y()) - baseOverlap);
			tr.adjust((selected && !leftmost) ? -1 : 0, 0, !rightmost ? 1 : 0, !selected ? -1 : 0);
			
			// Tab border
			p->setPen(cdata->bgShades[6]);
			p->drawLine(tr.left(), tr.bottom(), tr.right(), tr.bottom()); // bottom
			p->drawLine(tr.left(), tr.top() + baseOverlap, tr.left(), tr.bottom()); // left
			p->drawLine(tr.right(), tr.top() + baseOverlap, tr.right(), tr.bottom()); // right

			// Inner shading
			p->setPen(cdata->bgShades[2]);
			p->drawLine(tr.left() + 1, tr.bottom() - 1, tr.right() - 1, tr.bottom() - 1); // bottom
			p->drawLine(tr.right() - 1, tr.top() + (selected ? 0 : baseOverlap), tr.right() - 1, tr.bottom() - 1); // right
			if (selected || leftmost) {
				p->setPen(Qt::white);
				p->drawLine(tr.left() + 1, tr.top() + (selected ? 0 : baseOverlap), tr.left() + 1, tr.bottom() - 1); // left
			}

			// Fill rectangle
			fr = tr.adjusted((selected || leftmost) ? 2 : 1, selected ? 0 : baseOverlap, -2, -2);
			
			break;
		}

		case QTabBar::RoundedWest:
		case QTabBar::TriangularWest: {
			// Rect calculations
			if (scaled)
				tr.setRight(qRound(dt.map(QPointF(tb->rect.x() + tb->rect.width() - baseOverlap, 0)).x()) + baseOverlap - 1);
			tr.adjust(!selected ? 1 : 0, (selected && !first) ? -1 : 0, 0, !last ? 1 : 0);
			
			// Tab border
			p->setPen(cdata->bgShades[6]);
			p->drawLine(tr.left(), tr.top(), tr.left(), tr.bottom()); // left
			p->drawLine(tr.left(), tr.top(), tr.right() - baseOverlap, tr.top()); // top
			p->drawLine(tr.left(), tr.bottom(), tr.right() - baseOverlap, tr.bottom()); // bottom

			// Inner shading
			p->setPen(Qt::white);
			p->drawLine(tr.left() + 1, tr.top() + 1, tr.left() + 1, tr.bottom() - 1); // left
			if (selected || first)
				p->drawLine(tr.left() + 1, tr.top() + 1, tr.right() - (selected ? 0 : baseOverlap), tr.top() + 1); // top
			p->setPen(cdata->bgShades[2]);
			p->drawLine(tr.left() + 1, tr.bottom() - 1, tr.right() - (selected ? 0 : baseOverlap), tr.bottom() - 1); // bottom

			// Fill rectangle
			fr = tr.adjusted(2, (selected || first) ? 2 : 1, selected ? 0 : -baseOverlap, -2);
			
			break;
		}

		case QTabBar::RoundedEast:
		case QTabBar::TriangularEast: {
			// Rect calculations
			if (scaled)
				tr.setLeft(qRound(dt.map(QPointF(tb->rect.x() + baseOverlap, 0)).x()) - baseOverlap);
			tr.adjust(0, (selected && !first) ? -1 : 0, !selected ? -1 : 0, !last ? 1 : 0);
			
			// Tab border
			p->setPen(cdata->bgShades[6]);
			p->drawLine(tr.right(), tr.top(), tr.right(), tr.bottom()); // right
			p->drawLine(tr.left() + baseOverlap, tr.top(), tr.right(), tr.top()); // top
			p->drawLine(tr.left() + baseOverlap, tr.bottom(), tr.right(), tr.bottom()); // bottom

			// Inner shading
			p->setPen(cdata->bgShades[2]);
			p->drawLine(tr.right() - 1, tr.top() + 1, tr.right() - 1, tr.bottom() - 1); // right
			p->drawLine(tr.left() + (selected ? 0 : baseOverlap), tr.bottom() - 1, tr.right() - 1, tr.bottom() - 1); // bottom
			if (selected || first) {
				p->setPen(Qt::white);
				p->drawLine(tr.left() + (selected ? 0 : baseOverlap), tr.top() + 1, tr.right() - 1, tr.top() + 1); // top
			}

			// Fill rectangle
			fr = tr.adjusted(selected ? 0 : baseOverlap, (selected || first) ? 2 : 1, -2, -2);
			
			break;
		}			
		}

		// Apply the fill
		if (fr.isValid())
			p->fillRect(fr, selected ? tb->palette.window() : tb->palette.mid());
		
		p->restore();		
		break;
	}

	case CE_TabBarTabLabel: {
		const QStyleOptionTab *tab = qstyleoption_cast<const QStyleOptionTab *>(opt);
		if (!tab)
			break;

		QRect tr = tab->rect;
		const bool verticalTabs = tab->shape == QTabBar::RoundedEast
			|| tab->shape == QTabBar::RoundedWest
			|| tab->shape == QTabBar::TriangularEast
			|| tab->shape == QTabBar::TriangularWest;

		int alignment = Qt::AlignCenter | Qt::TextShowMnemonic;
		if (!proxy()->styleHint(SH_UnderlineShortcut, tab, widget))
			alignment |= Qt::TextHideMnemonic;

		if (verticalTabs) {
			p->save();
			int newX, newY, newRot;
			if (tab->shape == QTabBar::RoundedEast || tab->shape == QTabBar::TriangularEast) {
				newX = tr.width() + tr.x();
				newY = tr.y();
				newRot = 90;
			} else {
				newX = tr.x();
				newY = tr.y() + tr.height();
				newRot = -90;
			}
			QTransform m = QTransform::fromTranslate(newX, newY);
			m.rotate(newRot);
			p->setTransform(m, true);
		}

		QRect iconRect;
		const auto *d = static_cast<const QCommonStylePrivate *>(d_ptr.data());
		if (!d) {
			if (verticalTabs)
				p->restore();
			break;
		}
		d->tabLayout(tab, widget, &tr, &iconRect);

		if (!tab->icon.isNull()) {
			QSize iconSize = tab->iconSize;
			if (!iconSize.isValid()) {
				const int iconExtent = proxy()->pixelMetric(PM_SmallIconSize, tab, widget);
				iconSize = QSize(iconExtent, iconExtent);
			}
			const QIcon::Mode mode = (tab->state & State_Enabled) ? QIcon::Normal : QIcon::Disabled;
			const QIcon::State state = (tab->state & State_Selected) ? QIcon::On : QIcon::Off;
			const QPixmap pixmap = iconPixmap(tab->icon, iconSize, mode, state, tab, p, widget);
			proxy()->drawItemPixmap(p, iconRect, Qt::AlignCenter, pixmap);
		}

		proxy()->drawItemText(p, tr, alignment, tab->palette, tab->state & State_Enabled, tab->text,
							  widget ? widget->foregroundRole() : QPalette::WindowText);
		if (verticalTabs)
			p->restore();

		if (tab->state & State_HasFocus) {
			const int OFFSET = 1 + proxy()->pixelMetric(PM_DefaultFrameWidth, tab, widget);

			const int x1 = tab->rect.left();
			const int x2 = tab->rect.right() - 1;

			QStyleOptionFocusRect fropt;
			fropt.QStyleOption::operator=(*tab);
			fropt.rect.setRect(x1 + 1 + OFFSET, tab->rect.y() + OFFSET,
							   x2 - x1 - 2*OFFSET, tab->rect.height() - 2*OFFSET);
			proxy()->drawPrimitive(PE_FrameFocusRect, &fropt, p, widget);
		}
		
		break;
	}

	// TOOLBOX TABS
	// -------------------------------------------------------------------
	case CE_ToolBoxTabShape: {
		if (opt->rect.isEmpty())
			break;
		
		// Use the same background as a regular tab
		const bool selected = opt->state & State_Selected;
		
		p->save();
		const QRect r = scalePainter(p, opt->rect);
			
		// Tab border
		p->setPen(cdata->bgShades[6]);
		p->drawLine(r.left(), r.top(), r.right(), r.top()); // top
		p->drawLine(r.left(), r.top(), r.left(), r.bottom()); // left
		p->drawLine(r.right(), r.top(), r.right(), r.bottom()); // right

		// Inner shading
		p->setPen(Qt::white);
		p->drawLine(r.left() + 1, r.top() + 1, r.right() - 1, r.top() + 1); // top
		p->drawLine(r.left() + 1, r.top() + 1, r.left() + 1, r.bottom()); // left
		p->setPen(cdata->bgShades[2]);
		p->drawLine(r.right() - 1, r.top() + 1, r.right() -1, r.bottom()); // right

		// Fill rectangle
		const QRect fr = r.adjusted(2, 2, -2, 0);
		if (fr.isValid())
			p->fillRect(fr, selected ? opt->palette.window() : opt->palette.mid());
		p->restore();
		
		break;
	}

	case CE_ToolBoxTabLabel: {
		const QStyleOptionToolBox *tb = qstyleoption_cast<const QStyleOptionToolBox *>(opt);
		if (!tb)
			break;

		const bool enabled = tb->state & State_Enabled;
		const int iconExtent = proxy()->pixelMetric(QStyle::PM_SmallIconSize, tb, widget);
		const QPixmap pm = iconPixmap(tb->icon, QSize(iconExtent, iconExtent),
									  enabled ? QIcon::Normal : QIcon::Disabled,
									  (tb->state & State_Selected) ? QIcon::On : QIcon::Off,
									  tb, p, widget);
		const QRect cr = proxy()->subElementRect(QStyle::SE_ToolBoxTabContents, tb, widget);
		QRect tr, ir;
		if (pm.isNull()) {
			tr = cr.adjusted(4, 0, -4, 0);
		} else {
			const int iw = pm.width() / pm.devicePixelRatio();
			ir = QRect(cr.left() + 4, cr.top(), iw, cr.height());
			tr = cr.adjusted(4 + iw + 6, 0, -4, 0);
			ir = visualRect(tb->direction, cr, ir);
			tr = visualRect(tb->direction, cr, tr);
		}

		const QString txt = tb->fontMetrics.elidedText(tb->text, Qt::ElideRight, tr.width());

		if (!pm.isNull())
			proxy()->drawItemPixmap(p, ir, Qt::AlignCenter, pm);

		int alignment = visualAlignment(tb->direction, Qt::AlignLeft) | Qt::AlignVCenter | Qt::TextShowMnemonic;
		if (!proxy()->styleHint(QStyle::SH_UnderlineShortcut, tb, widget))
			alignment |= Qt::TextHideMnemonic;
		proxy()->drawItemText(p, tr, alignment, tb->palette, enabled, txt, QPalette::ButtonText);

		if (!txt.isEmpty() && tb->state & State_HasFocus) {
			QStyleOptionFocusRect focus;
			focus.rect = tr;
			focus.palette = tb->palette;
			focus.state = QStyle::State_None;
			proxy()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, p, widget);
		}
		break;		
	}

	// MENU ITEMS
	// -------------------------------------------------------------------
	case CE_MenuItem: {
		const QStyleOptionMenuItem *menuitem = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
		if (!menuitem || menuitem->rect.isEmpty())
			break;
		
		// Separator
		if ( menuitem->menuItemType == QStyleOptionMenuItem::Separator ) {
			p->fillRect(menuitem->rect, menuitem->palette.button());

			p->save();
			const QRect r = scalePainter(p, menuitem->rect);
			if (r.width() >= 13 && r.height() >= 3) {
				p->setPen(cdata->btnShades[2]);
				p->drawLine(r.left() + 6, r.center().y() - 1, r.right() - 6, r.center().y() - 1);
				p->setPen(Qt::white);
				p->drawLine(r.left() + 6, r.center().y(), r.right() - 6, r.center().y());
			}		   
			p->restore();
			break;
		}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
		const int tab = menuitem->reservedShortcutWidth;
#else
		const int tab = menuitem->tabWidth;
#endif
		const int toggleSize = qMax(menuitem->maxIconWidth - 4, RADIO_SIZE) + MENU_TOGGLE_SPACING;
		const int iconExtent = proxy()->pixelMetric(PM_SmallIconSize, menuitem, widget);
		const QStringView s(menuitem->text);
		const qsizetype t = s.indexOf(u'\t');
		
		const bool enabled = menuitem->state & State_Enabled;
		const bool checked = menuitem->checkType != QStyleOptionMenuItem::NotCheckable
			? menuitem->checked : false;
		const bool active = menuitem->state & State_Selected;
		const bool reverse = menuitem->direction == Qt::RightToLeft;
		const bool subMenu = menuitem->menuItemType == QStyleOptionMenuItem::SubMenu;

		// Menu background
		if (enabled && active)
			drawGradientBox(p, menuitem->rect, menuitem->palette);
		else 
			p->fillRect(menuitem->rect, menuitem->palette.button());

		// compute rects
		int x,y,w,h;
		menuitem->rect.getRect(&x,&y,&w,&h);
		const int crPadding = qBound(0, menuitem->rect.height() / 2, proxy()->pixelMetric(PM_DefaultFrameWidth, menuitem, widget)); // Vertical padding for check mark
		QRect cr(x + MENU_XTHICKNESS, y + crPadding, toggleSize - MENU_TOGGLE_SPACING + 2*MENU_HPADDING, h - crPadding*2); // Check mark rect
		QRect sr(x + w - MENU_HPADDING - MENU_ARROW_WIDTH - 1, y + (h - MENU_ARROW_HEIGHT)/2, MENU_ARROW_WIDTH, MENU_ARROW_HEIGHT); // arrow indicator rect
		QRect tr((subMenu ? sr.left() : (x + w - MENU_XTHICKNESS - MENU_HPADDING))
				 - ((t >= 0) ? MENU_ACCEL_PADDING : 0) - tab, y, tab, h); // tab/accelerator rect
		QRect ir(x + MENU_XTHICKNESS + MENU_HPADDING + toggleSize, y,
				 qMax(0, tr.left() - (x + MENU_XTHICKNESS + MENU_HPADDING + toggleSize)), h); // main text rect

		if ( reverse ) {
			cr = visualRect( menuitem->direction, menuitem->rect, cr );
			sr = visualRect( menuitem->direction, menuitem->rect, sr );
			tr = visualRect( menuitem->direction, menuitem->rect, tr );
			ir = visualRect( menuitem->direction, menuitem->rect, ir );
		}
		
		// If the menu item has an icon and is checkable, draw a sunken shaded rect around the icon if checked
		// If the menu item does not have an icon and is checkable, draw a standard checkmark
		if (!menuitem->icon.isNull()) {
			if (checked) { // Draw the sunken background
				drawLightBevel(p, cr, menuitem->palette, true,
							   proxy()->pixelMetric(PM_DefaultFrameWidth, menuitem, widget),
							   (enabled && active) ? &menuitem->palette.midlight() : &menuitem->palette.mid(),
							   true, true);
			}

			const QIcon::Mode mode = enabled ? (active ? QIcon::Active : QIcon::Normal) : QIcon::Disabled;
			const QIcon::State state = checked ? QIcon::On : QIcon::Off;
			const QPixmap pixmap = iconPixmap(menuitem->icon, QSize(iconExtent, iconExtent),
											  mode, state, menuitem, p, widget);
			proxy()->drawItemPixmap(p, cr, Qt::AlignCenter, pixmap);
		} else if (checked) {
			QStyleOption check(*menuitem);
			check.rect = cr;
			proxy()->drawPrimitive(PE_IndicatorMenuCheckMark, &check, p, widget);
		}

		// Draw the text
		if (!s.isEmpty()) {
			// Set up text
			int tf = Qt::AlignVCenter | Qt::TextShowMnemonic | Qt::TextDontClip | Qt::TextSingleLine;
			if (!proxy()->styleHint(SH_UnderlineShortcut, menuitem, widget))
				tf |= Qt::TextHideMnemonic;
			const QPalette::ColorRole textRole = (enabled && active) ? QPalette::HighlightedText : QPalette::ButtonText;

			// draw accelerator/tab-text
			if (t >= 0) {
				const QString textToDraw = s.mid(t + 1).toString();
				const int alignFlag = tf | visualAlignment(menuitem->direction, Qt::AlignRight);
				proxy()->drawItemText(p, tr, alignFlag, menuitem->palette, enabled,
									  textToDraw, textRole);
			}

			// Draw main item text
			const QString textToDraw = (t >= 0 ? s.left(t) : s).toString();
			const int alignFlag = tf | visualAlignment(menuitem->direction, Qt::AlignLeft);
			p->save();
			p->setFont(menuitem->font);
			proxy()->drawItemText(p, ir, alignFlag, menuitem->palette, enabled,
								  textToDraw, textRole);
			p->restore();
		}

		if (subMenu) {
			QStyleOption arrow(*menuitem);
			arrow.rect = sr;
			proxy()->drawPrimitive((reverse ? PE_IndicatorArrowLeft : PE_IndicatorArrowRight), &arrow, p, widget);
		}

		break;
	}

	case CE_MenuScroller: {
		// background		
		drawLightBevel(p, opt->rect, opt->palette, false,
					   proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget),
					   &opt->palette.button(), true);

		// indicator arrow
		QStyleOption arrow = *opt;
		arrow.state |= State_Enabled;
		arrow.state &= ~State_Selected;
		arrow.rect = QRect(0, 0, // use the same size as submenu indicators, for consistency
						   qMin(MENU_ARROW_HEIGHT, opt->rect.width() - 2*MENU_XTHICKNESS),
						   qMin(MENU_ARROW_WIDTH, opt->rect.height() - 2*MENU_YTHICKNESS));
		if (!arrow.rect.isValid())
			break;
		arrow.rect.moveCenter(opt->rect.center());
		proxy()->drawPrimitive(((opt->state & State_DownArrow) ? PE_IndicatorArrowDown : PE_IndicatorArrowUp),
							   &arrow, p, widget);
		break;
	}

	case CE_MenuTearoff: {
		if (opt->rect.isEmpty())
			break;
		
		// background
		if (opt->state & State_Selected)
			drawGradientBox(p, opt->rect, opt->palette);
		else 
			p->fillRect(opt->rect, opt->palette.button());

		// dashed line
		p->save();
		const QRect r = scalePainter(p, opt->rect);

		const int left = r.left() + MENU_XTHICKNESS;
		const int right = r.right() - MENU_XTHICKNESS;
		
		for (int x = left; x <= right; x += 10) {
			p->setPen(cdata->btnShades[2]);
			p->drawLine(x, r.center().y() - 1, qMin(x + 5, right), r.center().y() - 1);
			p->setPen(Qt::white);
			p->drawLine(x, r.center().y(), qMin(x + 5, right), r.center().y());
		}
		p->restore();
		
		break;
	}

	case CE_MenuEmptyArea: {
		if (opt->rect.isEmpty())
			break;
		p->fillRect(opt->rect, opt->palette.button());
		break;
	}

	// MENU BAR
	// -------------------------------------------------------------------	   
	case CE_MenuBarItem: {
		const QStyleOptionMenuItem *menuitem = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
		if (!menuitem || menuitem->rect.isEmpty())
			break;

		// Menu item background
		if ((menuitem->state & State_Enabled) && (menuitem->state & State_Sunken))
			drawGradientBox(p, menuitem->rect, menuitem->palette);
		else
			p->fillRect(menuitem->rect, menuitem->palette.button());

		// Draw the text
		int tf = Qt::AlignCenter | Qt::TextShowMnemonic | Qt::TextDontClip | Qt::TextSingleLine;
		if (!proxy()->styleHint(SH_UnderlineShortcut, menuitem, widget))
			tf |= Qt::TextHideMnemonic;
		
		proxy()->drawItemText(p, menuitem->rect, tf, menuitem->palette, menuitem->state & State_Enabled,
							  menuitem->text, ((menuitem->state & State_Enabled) && (menuitem->state & State_Sunken))
							  ? QPalette::HighlightedText : QPalette::ButtonText);
		
		break;
	}

	case CE_MenuBarEmptyArea: {
		p->fillRect(opt->rect, opt->palette.button());
		break;
	}

	// PROGRESS BAR
	// -------------------------------------------------------------------
	case CE_ProgressBarGroove: {
		if (opt->rect.isEmpty())
			break;
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		p->setBrush(cdata->bgShades[3]);
		p->setPen(cdata->bgShades[5]);
		p->drawRect(r.adjusted(0,0,-1,-1));

		p->restore();
		break;
	}

	case CE_ProgressBarContents: {
		const QStyleOptionProgressBar *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(opt);
		if (!bar || bar->rect.isEmpty())
			break;

#if QT_CONFIG(animation)		
		// private class
		const auto *d = static_cast<const QCommonStylePrivate *>(d_ptr.data());
		if (!d)
			break;
#endif		

		// progress bar properties
		const bool indeterminate = (bar->minimum == 0 && bar->maximum == 0);
		const bool horizontal = bar->state & State_Horizontal;
		const bool inverted = bar->invertedAppearance;

		// progress bar dimensions
		int x,y,w,h;
		bar->rect.getRect(&x,&y,&w,&h);

		// Compute the area over which to draw the bar
		QRect progressBar;
		if (indeterminate) {
			const int length = qMax(2, (horizontal ? w : h) / 5);
			const int remains = qMax((horizontal ? w : h) - length, 1);
			int start = qMax(0, bar->progress) % (remains * 2);
			if (start > remains)
				start = 2 * remains - start;

#if QT_CONFIG(animation)
			if (auto *anim = qobject_cast<QProgressStyleAnimation *>(d->animation(bar->styleObject)))
				start = anim->progressStep(remains);
			else if (bar->styleObject)
				d->startAnimation(new QProgressStyleAnimation(d->animationFps, bar->styleObject));
#endif

			if (horizontal)
				progressBar = visualRect( bar->direction, bar->rect,
										  QRect(x + start, y, length, h) );
			else
				progressBar.setRect(x, y + start, w, length);				
		} else {
#if QT_CONFIG(animation)
			d->stopAnimation(bar->styleObject);
#endif			
			const int progress = qBound(bar->minimum, bar->progress, qMax(bar->minimum, bar->maximum));
			const qint64 totalSteps = qMax(Q_INT64_C(1), qint64(bar->maximum) - bar->minimum);
			const qint64 progressSteps = qint64(progress) - bar->minimum;
			const int length = progressSteps * (horizontal ? w : h) / totalSteps;

			if (horizontal)
				progressBar = visualRect( bar->direction, bar->rect,
										  QRect(x, y, length, h) );
			else
				progressBar.setRect(x, y + h - length, w, length);			
		}

		// Invert the progress bar if needed
		if (inverted) {
			if (horizontal)
				progressBar.moveLeft(x + (w - (progressBar.x() - x) - progressBar.width()));
			else
				progressBar.moveTop(y + (h - (progressBar.y() - y) - progressBar.height()));
		}

		// Draw the progress bar
		QStyleOptionProgressBar chunk(*bar);
		chunk.rect = progressBar;
		proxy()->drawPrimitive(PE_IndicatorProgressChunk, &chunk, p, widget);
		
		break;
	}

	case CE_ProgressBarLabel: {
		const QStyleOptionProgressBar *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(opt);
		if (!bar || bar->text.isEmpty() || bar->rect.isEmpty())
			break;

		const QRect &rect = bar->rect;
		const QColor textColor = bar->palette.text().color();
		const QColor highlightedTextColor = bar->palette.highlightedText().color();
		const QTextOption textOpt(Qt::AlignAbsolute | Qt::AlignHCenter | Qt::AlignVCenter);

		if (bar->minimum == 0 && bar->maximum == 0) {
			p->save();
			p->setPen(textColor);
			p->drawText(rect, bar->text, textOpt);
			p->restore();
			break;
		}

		QRect leftRect = rect;
		QRect rightRect = rect;

		const bool vertical = !(bar->state & QStyle::State_Horizontal);
		const bool inverted = bar->invertedAppearance;
		const bool reverse = (bar->direction == Qt::RightToLeft) ^ inverted;
		const int progress = qBound(bar->minimum, bar->progress, qMax(bar->minimum, bar->maximum));
		const qint64 totalSteps = qMax(Q_INT64_C(1), qint64(bar->maximum) - bar->minimum);
		const qint64 progressSteps = qint64(progress) - bar->minimum;
		const int progressIndicatorPos = progressSteps * (vertical ? rect.height() : rect.width()) / totalSteps;

		if (vertical) {
			if (inverted) {
				leftRect.setHeight(progressIndicatorPos);
				rightRect.setY(rect.y() + progressIndicatorPos);
			} else {
				leftRect.setHeight(rect.height() - progressIndicatorPos);
				rightRect.setY(rect.y() + rect.height() - progressIndicatorPos);
			}
		} else {
			if (reverse) {
				leftRect.setWidth(rect.width() - progressIndicatorPos);
				rightRect.setX(rect.x() + rect.width() - progressIndicatorPos);
			} else {
				leftRect.setWidth(progressIndicatorPos);
				rightRect.setX(rect.x() + progressIndicatorPos);
			}
		}

		const bool firstIsHighlightedColor = (vertical && !inverted) || (!vertical && reverse);
		p->save();
		p->setClipRect(rightRect, Qt::IntersectClip);
		p->setPen(firstIsHighlightedColor ? highlightedTextColor : textColor);
		p->drawText(rect, bar->text, textOpt);
		p->restore();

		p->save();
		p->setClipRect(leftRect, Qt::IntersectClip);
		p->setPen(firstIsHighlightedColor ? textColor : highlightedTextColor);
		p->drawText(rect, bar->text, textOpt);
		p->restore();

		break;
	}

	// RESIZE GRIP
	// -------------------------------------------------------------------	
	case CE_SizeGrip: {
		const QStyleOptionSizeGrip *grip = qstyleoption_cast<const QStyleOptionSizeGrip *>(opt);
		if (!grip)
			break;

		p->save();
		const QRect r = scalePainter(p, grip->rect);

		int x = r.x();
		int y = r.y();
		int width = r.width();
		int height = r.height();

		// Make the resize grip square, aligned to its corner
		if (width < height) {
			if (grip->corner == Qt::BottomLeftCorner || grip->corner == Qt::BottomRightCorner)
				y += (height - width);
			height = width;
		} else if (height < width) {
			if (grip->corner == Qt::TopRightCorner || grip->corner == Qt::BottomRightCorner)
				x += (width - height);
			width = height;
		}

		switch (grip->corner) {
		case Qt::TopLeftCorner: {
			x += 1;
			y += 1;
			width -= 2;
			height -= 2;
			
			int xi, yi;

			xi = x + width;
			yi = y + height;

			while (xi > x + 3) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(xi, y, x, yi);

				--xi;
				--yi;

				p->setPen(Qt::white);
				p->drawLine(xi, y, x, yi);

				xi -= 3;
				yi -= 3;		
			}
			
			break;
		}

		case Qt::TopRightCorner: {
			y += 1;
			width -= 2;
			height -= 2;
			
			int xi, yi;

			xi = x;
			yi = y + height;

			while (xi < (x + width - 3)) {
				p->setPen(Qt::white);
				p->drawLine(xi, y, x + width, yi);

				++xi;
				--yi;

				p->setPen(cdata->bgShades[5]);
				p->drawLine(xi, y, x + width, yi);

				xi += 3;
				yi -= 3;
			}
			
			break;
		}

		case Qt::BottomLeftCorner: {
			x += 1;
			width -= 2;
			height -= 2;
			
			int xi, yi;

			xi = x + width;
			yi = y;

			while (xi > x + 3) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(x, yi, xi, y + height);

				--xi;
				++yi;

				p->setPen(Qt::white);
				p->drawLine(x, yi, xi, y + height);

				xi -= 3;
				yi += 3;
			}
	   
			break;
		}
			
		case Qt::BottomRightCorner: {
			width -= 2;
			height -= 2;
			
			int xi, yi;

			xi = x;
			yi = y;

			while (xi < (x + width - 3)) {
				p->setPen(Qt::white);
				p->drawLine(xi, y + height, x + width, yi);

				++xi;
				++yi;

				p->setPen(cdata->bgShades[5]);
				p->drawLine(xi, y + height, x + width, yi);
			
				xi += 3;
				yi += 3;
			}
			
			break;
		}
		}

		p->restore();
		break;
	}
		
	default: {
		QCommonStyle::drawControl(control, opt, p, widget);
		break;
	}
	}
	
}

QRect
BluecurveStyle::subElementRect(SubElement element, const QStyleOption *opt,
							   const QWidget *widget) const
{
	QRect r = QCommonStyle::subElementRect(element, opt, widget);
	if (!opt)
		return r;
	
	switch (element) {
	case SE_CheckBoxIndicator:
	case SE_RadioButtonIndicator: {
		// We need to shift the radio/check indicator 2px to provide
		// a little bit of padding. NB: the contents are automatically shifted
		r.translate(opt->direction == Qt::RightToLeft ? -INDICATOR_SPACING : INDICATOR_SPACING, 0);
		break;
	}

	case SE_CheckBoxContents:
	case SE_RadioButtonContents: {
		r = r.intersected(opt->rect);
		break;
	}

	case SE_ComboBoxFocusRect: {
		if (const QStyleOptionComboBox *combobox = qstyleoption_cast<const QStyleOptionComboBox *>(opt))
			r = proxy()->subControlRect(CC_ComboBox, combobox, SC_ComboBoxEditField, widget).adjusted(
				-FOCUS_LINE_WIDTH, -FOCUS_LINE_WIDTH, FOCUS_LINE_WIDTH, FOCUS_LINE_WIDTH);
		break;
	}

	case SE_ProgressBarLabel:
	case SE_ProgressBarContents:
	case SE_ProgressBarGroove: {
		r = opt->rect;
		break;
	}
		
	default: {
		break;
	}
	}

	return r;
}

void
BluecurveStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex *opt,
								   QPainter *p, const QWidget *widget) const
{
	if (!p || !opt)
		return;
	const auto cdata = lookupData(opt->palette);
	
	switch (control) {
	// COMBOBOX
	// -------------------------------------------------------------------
	case CC_ComboBox: {
		const QStyleOptionComboBox *combobox = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
		if (!combobox)
			break;
		
		const QRect frame = proxy()->subControlRect(CC_ComboBox, combobox, SC_ComboBoxFrame, widget);
		const QRect arrow = proxy()->subControlRect(CC_ComboBox, combobox, SC_ComboBoxArrow, widget);

		// We make two entirely separate branches for editable/non-editable comboboxes.
		// This is because the drawing behaviour is entirely different!
		if (combobox->editable) {
			// Text entry frame
			if ((combobox->subControls & SC_ComboBoxFrame) && frame.isValid()) {
				QStyleOptionFrame lineedit;
				lineedit.QStyleOption::operator=(*combobox);
				lineedit.rect = frame;
				lineedit.lineWidth = combobox->frame ? proxy()->pixelMetric(PM_ComboBoxFrameWidth, combobox, widget) : 0;
				proxy()->drawPrimitive(PE_PanelLineEdit, &lineedit, p, widget);
			}

			// Arrow
			if ((combobox->subControls & SC_ComboBoxArrow) && arrow.isValid()) {
				// First we draw a button for the arrow!
				QStyleOptionButton button;
				button.QStyleOption::operator=(*combobox);
				button.rect = arrow;
				if (!(combobox->activeSubControls & SC_ComboBoxArrow))
					button.state &= ~(State_Sunken | State_On | State_MouseOver);
				if (!(button.state & State_Sunken))
					button.state |= State_Raised;
				proxy()->drawPrimitive(PE_PanelButtonBevel, &button, p, widget);

				// Now draw the indicator arrow itself!
				const int bfw = proxy()->pixelMetric(PM_DefaultFrameWidth, combobox, widget);
				const int bm = proxy()->pixelMetric(PM_ButtonMargin, combobox, widget);
				const int w = arrow.width() - 2*bfw - bm - 1;
				const int h = arrow.height() - 2*bfw - bm - 1;
				if (w>0 && h>0) {				
					QStyleOption arrowOpt(button);
					arrowOpt.state &= ~State_Selected;
					arrowOpt.rect = QRect(0,0,w,h);
					arrowOpt.rect.moveCenter(arrow.center());
					proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrowOpt, p, widget);
				}
			}

		} else {
			// Combobox frame (same as standard button)
			if (combobox->frame && (combobox->subControls & SC_ComboBoxFrame) && frame.isValid()) {
				QStyleOptionButton button;
				button.QStyleOption::operator=(*combobox);
				if (!(button.state & State_Sunken))
					button.state |= State_Raised;
				button.rect = frame;
				proxy()->drawPrimitive(PE_PanelButtonBevel, &button, p, widget);
			}

			// Combobox arrow
			if ((combobox->subControls & SC_ComboBoxArrow) && arrow.isValid()) {
				// Indicator arrow
				QStyleOption arrowOpt(*combobox);
				arrowOpt.state &= ~State_Selected;
				arrowOpt.rect = QRect(0,0,9,8);
				arrowOpt.rect.moveCenter(arrow.center());
				arrowOpt.rect.translate(0,-2);
				proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrowOpt, p, widget);

				// Shadow underneath the arrow
				p->save();
				const QRect r = scalePainter(p, QRect(arrowOpt.rect.x() + 2,
													  arrowOpt.rect.bottom() + 1,
													  5, 2));
				p->fillRect(r, cdata->btnShades[3]);
				p->restore();
			}

			// Separator
			if (combobox->frame &&
				(combobox->subControls & SC_ComboBoxEditField) &&
				(combobox->subControls & SC_ComboBoxArrow) &&
				arrow.isValid()) {
				const bool reverse = (combobox->direction == Qt::RightToLeft);
				const bool sunken = (combobox->state & (State_On | State_Sunken));

				p->save();
				const QRect r = scalePainter(p, QRect(arrow.left(), combobox->rect.top(),
													  arrow.width(), combobox->rect.height()));

				if (reverse) {
					p->setPen(cdata->btnShades[3]);
					p->drawLine(r.right() + 1, r.top() + 1, r.right() + 1, r.bottom() - 1);
					p->setPen(sunken ? cdata->btnShades[2] : Qt::white);
					p->drawLine(r.right() + 2, r.top() + 2, r.right() + 2, r.bottom() - 2);
				} else {
					p->setPen(cdata->btnShades[3]);
					p->drawLine(r.left() - 2, r.top() + 1, r.left() - 2, r.bottom() - 1);
					p->setPen(sunken ? cdata->btnShades[2] : Qt::white);
					p->drawLine(r.left() - 1, r.top() + 2, r.left() - 1, r.bottom() - 2);
				}

				p->restore();
			}
		
			// Focus rect
			if ((combobox->subControls & SC_ComboBoxEditField) && (combobox->state & State_HasFocus)) {
				QStyleOptionFocusRect focus;
				focus.QStyleOption::operator=(*combobox);
				focus.rect = proxy()->subElementRect(SE_ComboBoxFocusRect, combobox, widget);
				focus.state |= State_FocusAtBorder;
				proxy()->drawPrimitive(PE_FrameFocusRect, &focus, p, widget);
			}
		}
		
		break;
	}

	// SPINBOX
	// -------------------------------------------------------------------		
	case CC_SpinBox: {
		const QStyleOptionSpinBox *spinbox = qstyleoption_cast<const QStyleOptionSpinBox *>(opt);
		if (!spinbox)
			break;

		const int fw = proxy()->pixelMetric(PM_DefaultFrameWidth, spinbox, widget);

		// Draw spin box text area
		if (spinbox->frame && (spinbox->subControls & SC_SpinBoxFrame)) {
			QStyleOptionFrame lineedit;
			lineedit.QStyleOption::operator=(*spinbox);
			lineedit.rect = proxy()->subControlRect(CC_SpinBox, spinbox, SC_SpinBoxFrame, widget);
			lineedit.lineWidth = proxy()->pixelMetric(PM_SpinBoxFrameWidth, spinbox, widget);
			proxy()->drawPrimitive(PE_PanelLineEdit, &lineedit, p, widget);
		}

		// Draw buttons now...
		if (spinbox->buttonSymbols == QAbstractSpinBox::NoButtons)
			break;
		auto drawBtn = [this, p, spinbox, widget, fw](SubControl sc) {
			if (!(spinbox->subControls & sc) || ((sc != SC_SpinBoxUp) && (sc != SC_SpinBoxDown)))
				return;
			QStyleOption spinBtn(*spinbox);
			spinBtn.rect = proxy()->subControlRect(CC_SpinBox, spinbox, sc, widget);
			if (spinBtn.rect.isEmpty())
				return;

			const bool enabled = (spinbox->state & State_Enabled) &&
				(spinbox->stepEnabled & ((sc == SC_SpinBoxUp) ? QAbstractSpinBox::StepUpEnabled : QAbstractSpinBox::StepDownEnabled));
			const bool active = (spinbox->activeSubControls & sc);
			const bool sunken = enabled && active && (spinbox->state & State_Sunken);
			const bool hovered = enabled && active && (spinbox->state & State_MouseOver);

			// Configure the state/palette/fill for the button, using the same logic as a push button			
			if (!enabled) {
				spinBtn.palette.setCurrentColorGroup(QPalette::Disabled);
				spinBtn.state &= ~State_Enabled;
			}

			const QBrush *fill = &spinBtn.palette.button();
			if (sunken) {
				spinBtn.state |= State_On | State_Sunken;
				spinBtn.state &= ~State_Raised;
				fill = &spinBtn.palette.mid();
			} else {
				spinBtn.state |= State_Raised;
				spinBtn.state &= ~(State_On | State_Sunken);
				if (hovered) {
					spinBtn.state |= State_MouseOver;
					fill = &spinBtn.palette.midlight();
				} else {
					spinBtn.state &= ~State_MouseOver;
				}
			}

			// Draw the button
			drawLightBevel(p, spinBtn.rect, spinBtn.palette, sunken,
						   fw, fill, true);			

			// Draw the indicator
			const int margin = fw + 1;
			spinBtn.rect.adjust(margin, margin, -margin, -margin);
			const PrimitiveElement pe = (spinbox->buttonSymbols == QAbstractSpinBox::PlusMinus ? (sc == SC_SpinBoxUp ? PE_IndicatorSpinPlus : PE_IndicatorSpinMinus)
										 : (sc == SC_SpinBoxUp ? PE_IndicatorSpinUp : PE_IndicatorSpinDown));
			proxy()->drawPrimitive(pe, &spinBtn, p, widget);
		};
		drawBtn(SC_SpinBoxUp); drawBtn(SC_SpinBoxDown);		
		
		break;
	}

	// SLIDER
	// -------------------------------------------------------------------		
	case CC_Slider: {
		const QStyleOptionSlider *slider = qstyleoption_cast<const QStyleOptionSlider *>(opt);
		if (!slider)
			break;

		const QRect groove = proxy()->subControlRect(CC_Slider, slider, SC_SliderGroove, widget);
		const QRect handle = proxy()->subControlRect(CC_Slider, slider, SC_SliderHandle, widget);
		
		// Groove
		if ((slider->subControls & SC_SliderGroove) && groove.isValid()) {
			p->save();
			const QRect r = scalePainter(p, groove);

			p->setPen(cdata->bgShades[5]);
			p->setBrush(cdata->bgShades[3]);
			p->drawRect(r.adjusted(0,0,-1,-1));				
			p->setPen(cdata->bgShades[4]);
			p->drawLine(r.left()+1, r.top()+1,
						r.left()+1, r.bottom()-1);
			p->drawLine(r.left()+1, r.top()+1,
						r.right()-1, r.top()+1);
			
			p->restore();
		}

		// Handle
		if ((slider->subControls & SC_SliderHandle) && handle.isValid()) {
			p->save();
			const QRect r = scalePainter(p, handle);	
			const bool enabled = slider->state & State_Enabled;
			const bool hovered = enabled && (slider->state & State_MouseOver) &&
				(slider->activeSubControls & SC_SliderHandle);

			// Background area (draw it underneath the white bevel border to ensure no gaps appear in QtQuick)
			p->fillRect(r.adjusted(1,1,-1,-1),
						slider->palette.brush(hovered ? QPalette::Midlight : QPalette::Button));

			// Handle border
			p->setPen(cdata->btnShades[6]);
			p->drawLine(r.x() + 2, r.y(),
						r.right() - 2, r.y());
			p->drawLine(r.x(), r.y() + 2,
						r.x(), r.bottom() - 2);
			p->drawLine(r.right(), r.y() + 2,
						r.right(), r.bottom() - 2);
			p->drawLine(r.x() + 2, r.bottom(),
						r.right() - 2, r.bottom());
			p->drawPoint(r.x() + 1, r.y() + 1);
			p->drawPoint(r.right() - 1, r.y() + 1);
			p->drawPoint(r.right() - 1, r.bottom() - 1);
			p->drawPoint (r.x() + 1, r.bottom() - 1);
			  
			// Handle bevel
			p->setPen(cdata->btnShades[2]);
			p->drawLine(r.x() + 2, r.bottom() - 1,
						r.right() - 2, r.bottom() - 1);
			p->drawLine(r.right() - 1, r.top() + 2,
						r.right() - 1, r.bottom() - 2);
			p->drawPoint (r.x() + 1, r.y());
			p->drawPoint (r.right() - 1, r.y());
			p->drawPoint (r.x(), r.y() + 1);
			p->drawPoint (r.right(), r.y() + 1);
			p->drawPoint (r.x(), r.bottom() - 1);
			p->drawPoint (r.right(), r.bottom() - 1);
			p->drawPoint (r.x() + 1, r.bottom() );
			p->drawPoint (r.right() - 1, r.bottom());			  
			p->setPen(Qt::white);
			p->drawLine (r.x() + 2, r.y() + 1,
						 r.right() - 2, r.y() + 1);
			p->drawLine (r.x() + 1, r.y() + 2,
						 r.x() + 1, r.bottom() - 2);

			// Stipple
			if ((slider->orientation == Qt::Horizontal) &&
				r.width() >= 15 && r.height() >= 11) {
				const int x1 = r.x() + r.width() / 2 - 5;
				const int y1 = r.y() + (r.height() - 7) / 2;

				p->setPen(cdata->btnShades[5]);
				p->drawLine(x1 + 0, y1 + 4,
							x1 + 3, y1 + 1);
				p->drawLine(x1 + 2, y1 + 6,
							x1 + 8, y1 + 0);
				p->drawLine(x1 + 7, y1 + 5,
							x1 + 10, y1 + 2);

				p->setPen(Qt::white);
				p->drawLine(x1 + 1, y1 + 4,
							x1 + 3, y1 + 2);
				p->drawLine(x1 + 3, y1 + 6,
							x1 + 8, y1 + 1);
				p->drawLine(x1 + 8, y1 + 5,
							x1 + 10, y1 + 3);
			} else if ((slider->orientation == Qt::Vertical) &&
					   r.width() >= 11 && r.height() >= 15) {
				const int x1 = r.x() + (r.width() - 7) / 2;
				const int y1 = r.y() + r.height() / 2 - 5;

				p->setPen(cdata->btnShades[5]);
				p->drawLine(x1 + 4, y1 + 0,
							x1 + 1, y1 + 3);
				p->drawLine(x1 + 6, y1 + 2,
							x1 + 0, y1 + 8);
				p->drawLine(x1 + 5, y1 + 7,
							x1 + 2, y1 + 10);

				p->setPen(Qt::white);
				p->drawLine(x1 + 4, y1 + 1,
							x1 + 2, y1 + 3);
				p->drawLine(x1 + 6, y1 + 3,
							x1 + 1, y1 + 8);
				p->drawLine(x1 + 5, y1 + 8,
							x1 + 3, y1 + 10);
			}
			
			p->restore();
		}

		// Tick marks
		if (slider->subControls & SC_SliderTickmarks) {
			QStyleOptionSlider copy(*slider);
			copy.subControls = SC_SliderTickmarks;
			copy.rect = proxy()->subControlRect(CC_Slider, slider, SC_SliderTickmarks, widget);
			if (!copy.rect.isEmpty())
				QCommonStyle::drawComplexControl(CC_Slider, &copy, p, widget);
		}

		// Focus rect
		if (slider->state & State_HasFocus) {
			QStyleOptionFocusRect focus;
			focus.QStyleOption::operator=(*slider);
			proxy()->drawPrimitive(PE_FrameFocusRect, &focus, p, widget);
		}
		
		break;
	}

	// TOOL BUTTON
	// -------------------------------------------------------------------		
	case CC_ToolButton: {
		const QStyleOptionToolButton *toolbutton = qstyleoption_cast<const QStyleOptionToolButton *>(opt);
		if (!toolbutton)
			break;

		// By default, Qt has both the main tool button and menu button highlight if the mouse hovers
		// over it. Instead, here we have the tool and menu buttons behave independantly, as they do
		// on GTK+2.0.

		const int fw = proxy()->pixelMetric(PM_DefaultFrameWidth, toolbutton, widget);
		const bool enabled = (toolbutton->state & State_Enabled);
		const bool hasMenuButton = (toolbutton->subControls & SC_ToolButtonMenu);

		// Check which widget is being hovered by the mouse (if any). We must use
		// hittestcomplexcontrol here, as Qt does not set the active control state upon
		// hovering for toolbuttons (unlike e.g. spin buttons)
		SubControls hoveredControls = SC_None;
		if (enabled && (toolbutton->state & State_MouseOver)) {
			hoveredControls = (widget && hasMenuButton)
				? SubControls(proxy()->hitTestComplexControl(CC_ToolButton, toolbutton, widget->mapFromGlobal(QCursor::pos()), widget))
				: toolbutton->subControls;
		}

		const QRect mainButton = proxy()->subControlRect(CC_ToolButton, toolbutton, SC_ToolButton, widget);
		const QRect menuButton = proxy()->subControlRect(CC_ToolButton, toolbutton, SC_ToolButtonMenu, widget);
		
		// Main toolbutton
		if ((toolbutton->subControls & SC_ToolButton) && mainButton.isValid()) {
			QStyleOptionButton button;
			button.QStyleOption::operator=(*toolbutton);
			button.rect = mainButton; 

			// Set state flags
			if (hasMenuButton && !(toolbutton->activeSubControls & SC_ToolButton))
				button.state &= ~State_Sunken;
			if (!enabled || !(hoveredControls & SC_ToolButton))
				button.state &= ~State_MouseOver;
			if ((button.state & State_AutoRaise) && (!(button.state & State_MouseOver) || !enabled))
				button.state &= ~State_Raised;

			// Draw the button
			if (button.state & (State_Sunken | State_On | State_Raised))
				proxy()->drawPrimitive(PE_PanelButtonTool, &button, p, widget);

			// Draw the label			
			QStyleOptionToolButton label = *toolbutton;
			label.state = button.state;
			label.rect = button.rect.adjusted(fw, fw, -fw, -fw);
			proxy()->drawControl(CE_ToolButtonLabel, &label, p, widget);

			// If there is no menu button, but a submenu is present, we draw an indicator arrow
			// directly on the main tool button
			if (toolbutton->features & QStyleOptionToolButton::HasMenu && !hasMenuButton) {
				const int mbi = qMax(1, proxy()->pixelMetric(PM_MenuButtonIndicator, toolbutton, widget) - 5);
				QStyleOption arrow = button;
				arrow.rect = QRect(button.rect.right() + 1 - fw - mbi, button.rect.bottom() + 1 - fw - mbi, mbi, mbi);
				arrow.rect = visualRect(toolbutton->direction, button.rect, arrow.rect);
				arrow.state &= ~State_Selected; 
				proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrow, p, widget);
			}

			// Finally, draw the focus rect
			if (toolbutton->state & State_HasFocus) {
				const int margin = fw + FOCUS_PADDING;
				QStyleOptionFocusRect focus;
				focus.QStyleOption::operator=(button);
				focus.rect = button.rect.adjusted(margin, margin, -margin, -margin);
				proxy()->drawPrimitive(PE_FrameFocusRect, &focus, p, widget);
			}
		}

		// Menu button
		if (hasMenuButton && menuButton.isValid()) {
			QStyleOptionButton button;
			button.QStyleOption::operator=(*toolbutton);
			button.rect = menuButton;

			// Set state flags
			button.state &= ~State_On; // The menu button should never be checked
			if ((toolbutton->subControls & SC_ToolButton) && !(toolbutton->activeSubControls & SC_ToolButtonMenu))
				button.state &= ~State_Sunken;
			if (!enabled || !(hoveredControls & SC_ToolButtonMenu))
				button.state &= ~State_MouseOver;
			if ((button.state & State_AutoRaise) && (!(button.state & State_MouseOver) || !enabled))
				button.state &= ~State_Raised;

			// Draw the button
			if (button.state & (State_Sunken | State_Raised))
				proxy()->drawPrimitive(PE_IndicatorButtonDropDown, &button, p, widget);

			// Draw the indicator arrow
			const int bm = proxy()->pixelMetric(PM_ButtonMargin, toolbutton, widget);
			const int xmargin = (bm/2) + fw + 2;
			const int ymargin = fw + 1; // don't needlessly squish the arrow vertically
			QStyleOption arrow = button;
			arrow.rect.adjust(xmargin, ymargin, -xmargin, -ymargin);
			arrow.state &= ~State_Selected; 
			proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrow, p, widget);
		}
		break;
	}
		
	default: {
		QCommonStyle::drawComplexControl(control, opt, p, widget);
		break;
	}
	}
}

QRect
BluecurveStyle::subControlRect(ComplexControl control, const QStyleOptionComplex *opt,
							   SubControl sc, const QWidget *widget) const
{
	QRect ret;
	if (!opt)
		return ret;
	
	switch (control) {
	// TOOLBUTTON
	// -------------------------------------------------------------------
	case CC_ToolButton: {
		const QStyleOptionToolButton *toolbutton = qstyleoption_cast<const QStyleOptionToolButton *>(opt);
		if (!toolbutton)
			break;

		ret = toolbutton->rect;
		const bool hasMenuButton = toolbutton->features & QStyleOptionToolButton::MenuButtonPopup;
		const int fw = proxy()->pixelMetric(PM_DefaultFrameWidth, toolbutton, widget);
		const int bm = proxy()->pixelMetric(PM_ButtonMargin, toolbutton, widget);
		const int menuButtonWidth = qMin(ret.width(), 2*fw + bm + COMBO_MIN_ARROW_SIZE);
		
		switch (sc) {
		case SC_ToolButton:
			if (hasMenuButton)
				ret.adjust(0, 0, -menuButtonWidth, 0);
			break;
		case SC_ToolButtonMenu:
			if (hasMenuButton)
				ret.adjust(ret.width() - menuButtonWidth, 0, 0, 0);
			else
				return QRect();
			break;
		default:
			return QRect();
		}
		ret = visualRect(toolbutton->direction, toolbutton->rect, ret);
		break;
	}
		
		// SCROLLBAR
		// -------------------------------------------------------------------
	case CC_ScrollBar: {
		/* taken from qcommonstyle.cpp */
		const QStyleOptionSlider *scrollbar = qstyleoption_cast<const QStyleOptionSlider *>(opt);
		if (!scrollbar)
			break;
		const QRect rect = scrollbar->rect;
		const int sbextent = proxy()->pixelMetric(PM_ScrollBarExtent, scrollbar, widget);
		const int maxlen = qMax(0, ((scrollbar->orientation == Qt::Horizontal) ?
									rect.width() : rect.height()) - (sbextent * 2) + 2);

		int sliderlen;

		// calculate slider length
		if (scrollbar->maximum != scrollbar->minimum) {
			const uint range = scrollbar->maximum - scrollbar->minimum;
			sliderlen = (qint64(scrollbar->pageStep) * maxlen) / (range + scrollbar->pageStep);

			const int slidermin = proxy()->pixelMetric(PM_ScrollBarSliderMin, scrollbar, widget);
			if (sliderlen < slidermin || range > INT_MAX / 2)
				sliderlen = slidermin;
			if (sliderlen > maxlen)
				sliderlen = maxlen;
		} else {
			sliderlen = maxlen;
		}

		const int sliderstart = sbextent - 1 + sliderPositionFromValue(scrollbar->minimum,
																	   scrollbar->maximum,
																	   scrollbar->sliderPosition,
																	   maxlen - sliderlen,
																	   scrollbar->upsideDown);

		switch (sc) {
		case SC_ScrollBarSubLine:			 // top/left button
			if (scrollbar->orientation == Qt::Horizontal) {
				const int buttonWidth = qMin(rect.width() / 2, sbextent);
				ret.setRect(rect.x(), rect.y(),
							buttonWidth, rect.height());
			} else {
				const int buttonHeight = qMin(rect.height() / 2, sbextent);
				ret.setRect(rect.x(), rect.y(),
							rect.width(), buttonHeight);
			}
			break;
		case SC_ScrollBarAddLine:			 // bottom/right button
			if (scrollbar->orientation == Qt::Horizontal) {
				const int buttonWidth = qMin(rect.width()/2, sbextent);
				ret.setRect(rect.x() + rect.width() - buttonWidth, rect.y(),
							buttonWidth, rect.height());
			} else {
				const int buttonHeight = qMin(rect.height()/2, sbextent);
				ret.setRect(rect.x(), rect.y() + rect.height() - buttonHeight,
							rect.width(), buttonHeight);
			}
			break;
		case SC_ScrollBarSubPage:			 // between top/left button and slider
			if (scrollbar->orientation == Qt::Horizontal)
				ret.setRect(rect.x() + sbextent, rect.y(), qMax(0, sliderstart - sbextent), rect.height());
			else
				ret.setRect(rect.x(), rect.y() + sbextent, rect.width(), qMax(0, sliderstart - sbextent));
			break;
		case SC_ScrollBarAddPage:			 // between bottom/right button and slider
			if (scrollbar->orientation == Qt::Horizontal)
				ret.setRect(rect.x() + sliderstart + sliderlen, rect.y(),
							qMax(0, maxlen - sliderstart - sliderlen + sbextent - 2), rect.height());
			else
				ret.setRect(rect.x(), rect.y() + sliderstart + sliderlen, rect.width(),
							qMax(0, maxlen - sliderstart - sliderlen + sbextent - 2));
			break;
		case SC_ScrollBarGroove:
			if (scrollbar->orientation == Qt::Horizontal)
				ret.setRect(rect.x() + sbextent, rect.y(), qMax(0, maxlen - 2), rect.height());
			else
				ret.setRect(rect.x(), rect.y() + sbextent, rect.width(), qMax(0, maxlen - 2));
			break;
		case SC_ScrollBarSlider:
			if (scrollbar->orientation == Qt::Horizontal)
				ret.setRect(rect.x() + sliderstart, rect.y(), qMax(0, sliderlen), rect.height());
			else
				ret.setRect(rect.x(), rect.y() + sliderstart, rect.width(), qMax(0, sliderlen));
			break;
		default:
			break;
		}
		ret = visualRect(scrollbar->direction, rect, ret);
		break;
	}

	// COMBOBOX
	// -------------------------------------------------------------------		
	case CC_ComboBox: {
		const QStyleOptionComboBox *combobox = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
		if (!combobox)
			break;

		const QRect rect = combobox->rect;
		if (sc == SC_ComboBoxListBoxPopup) {
			// from qcommonstyle
			ret = rect;
			break;
		}
		
		const int fw = combobox->frame ? proxy()->pixelMetric(PM_ComboBoxFrameWidth, combobox, widget) : 0;		
		const int arrowSize = qMax(COMBO_MIN_ARROW_SIZE, combobox->fontMetrics.height());
		
		if (combobox->editable) {
			// For an editable combobox, we have a button next to the lineedit
			const int bm = proxy()->pixelMetric(PM_ButtonMargin, combobox, widget); // margin of arrow button
			const int bfw = proxy()->pixelMetric(PM_DefaultFrameWidth, combobox, widget); // Button frame width
			const int arrowWidth = qMin(rect.width(), arrowSize + 2*bfw + bm); // width of SC_ComboBoxArrow (the arrow button!)
			const int frameWidth = rect.width() - arrowWidth; // width of the entire frame... always >= 0		

			switch (sc) {
			case SC_ComboBoxFrame:
				ret.setRect(rect.x(), rect.y(), frameWidth, rect.height());
				break;
			case SC_ComboBoxArrow:
				ret.setRect(rect.x() + frameWidth, rect.y(),
							arrowWidth, rect.height());
				break;
			case SC_ComboBoxEditField: {
				ret.setRect(rect.x() + fw, rect.y() + fw,
							qMax(0, frameWidth - 2*fw),
							qMax(0, rect.height() - 2*fw));				
				break;
			}
			default:
				break;
			}
		} else {
			constexpr int padding = FOCUS_LINE_WIDTH + FOCUS_PADDING; // Area used by the focus rect
			const int sepWidth = fw; // If the combobox has no frame, we don't draw the separator, because it'd look stupid!
			const int arrowWidth = qMin(rect.width(), arrowSize + padding); // Arrow width
			const int editWidth = qMax(0, rect.width() - arrowWidth - sepWidth - 2*(fw + padding));
			
			switch (sc) {
			case SC_ComboBoxFrame:
				ret = rect;
				break;
			case SC_ComboBoxArrow:
				ret.setRect(rect.x() + qMax(0, rect.width() - fw - arrowWidth),
							rect.y(), arrowWidth, rect.height());
				break;
			case SC_ComboBoxEditField:
				ret.setRect(rect.x() + fw + padding, rect.y() + fw + padding,
							editWidth, qMax(0, rect.height() - 2*(fw + padding)));
				break;
			default:
				break;
			}
		}
		ret = visualRect(combobox->direction, rect, ret);
		break;
	}

	// SPINBOX
	// -------------------------------------------------------------------		
	case CC_SpinBox: {		
		const QStyleOptionSpinBox *spinbox = qstyleoption_cast<const QStyleOptionSpinBox *>(opt);
		if (!spinbox || spinbox->rect.isEmpty())
			break;

		// Button size
		QSize bs;
		bs.setHeight(spinbox->rect.height()/2 + 1); // We add 1 to account for the overlap

		// set width (in GTK 2 it's equal to arrowSize + 2*xthickness, with arrowSize = max(font_pt_px, 6))
		const QFont font = widget ? widget->font() : QFont();
		const int arrowSize = qMax((font.pixelSize() > 0) ? font.pixelSize() : qRound(font.pointSizeF()), 6) & ~1;		
		bs.setWidth(qMin(spinbox->rect.width(),
						 arrowSize + 2 * proxy()->pixelMetric(PM_DefaultFrameWidth, spinbox, widget)));

		// Button coordinates
		const int x = spinbox->rect.x() + spinbox->rect.width() - bs.width();
		const int y = spinbox->rect.y();
		
		switch ( sc ) {
		case SC_SpinBoxUp: {
			if (spinbox->buttonSymbols == QAbstractSpinBox::NoButtons)
				break;
			ret.setRect(x, y, bs.width(), bs.height());
			break;
		}
		case SC_SpinBoxDown: {
			if (spinbox->buttonSymbols == QAbstractSpinBox::NoButtons)
				break;
			ret.setRect(x, y + bs.height() - 1, bs.width(), spinbox->rect.height() - bs.height() + 1);
			break;
		}
		case SC_SpinBoxEditField: {
			const int fw = spinbox->frame ? proxy()->pixelMetric(PM_SpinBoxFrameWidth, spinbox, widget) : 0;
			if (spinbox->buttonSymbols == QAbstractSpinBox::NoButtons)
				ret = spinbox->rect.adjusted(fw, fw, -fw, -fw);
			else
				ret = spinbox->rect.adjusted(fw, fw, -bs.width(), -fw);
			break;
		}
		case SC_SpinBoxFrame: {
			// We draw the frame around the entire spinbox, and have the
			// buttons overlap the frame!
			ret = spinbox->rect;
			break;
		}
		default: {
			break;
		}
		}
		
		ret = visualRect(spinbox->direction, spinbox->rect, ret);
		break;
	}

	// SLIDER
	// -------------------------------------------------------------------		
	case CC_Slider: {
		const QStyleOptionSlider *slider = qstyleoption_cast<const QStyleOptionSlider *>(opt);
		if (!slider)
			break;

		constexpr int margin = FOCUS_LINE_WIDTH + FOCUS_PADDING;
		QStyleOptionSlider padded(*slider);
		padded.rect = slider->rect.adjusted(margin, margin, -margin, -margin);
		if (padded.rect.isEmpty())
			break;

		const int tickOffset = proxy()->pixelMetric(PM_SliderTickmarkOffset, &padded, widget);
		const int thickness = proxy()->pixelMetric(PM_SliderControlThickness, &padded, widget);
		const bool horizontal = slider->orientation == Qt::Horizontal;

		switch (sc) {
		case SC_SliderHandle: {
			const int len = proxy()->pixelMetric(PM_SliderLength, &padded, widget);			
			const int sliderPos = sliderPositionFromValue(slider->minimum, slider->maximum,
														  slider->sliderPosition,
														  (horizontal ? padded.rect.width()
														   : padded.rect.height()) - len,
														  slider->upsideDown);
			if (horizontal)
				ret.setRect(padded.rect.x() + sliderPos, padded.rect.y() + tickOffset, len, thickness);
			else
				ret.setRect(padded.rect.x() + tickOffset, padded.rect.y() + sliderPos, thickness, len);
			break;
		}
		case SC_SliderGroove: {
			constexpr int grooveThickness = 5;
			if (horizontal)
				ret.setRect(padded.rect.x(), padded.rect.y() + tickOffset + (thickness - grooveThickness) / 2,
							padded.rect.width(), grooveThickness);
			else
				ret.setRect(padded.rect.x() + tickOffset + (thickness - grooveThickness) / 2, padded.rect.y(),
							grooveThickness, padded.rect.height());
			break;
		}
		case SC_SliderTickmarks:
			if (slider->tickPosition != QSlider::NoTicks)
				ret = padded.rect;
			break;
		default:
			break;
		}

		ret = visualRect(slider->direction, slider->rect, ret);
		break;
	}

	default: {
		ret = QCommonStyle::subControlRect(control, opt, sc, widget);
		break;
	}
	}

	return ret;
}

int
BluecurveStyle::pixelMetric(PixelMetric metric, const QStyleOption *opt,
							const QWidget *widget) const
{
	int ret = 0;

	switch (metric) {
	// BUTTONS
	// -------------------------------------------------------------------
	case PM_ButtonMargin:
		// the 1 represents GTK 2's button inner border!
		ret = 2*(FOCUS_LINE_WIDTH + FOCUS_PADDING + 1);
		break;
		
	case PM_ButtonDefaultIndicator:
		ret = 0;
		break;

	case PM_MenuButtonIndicator:
		ret = opt ? qMax(12, (opt->rect.height() - 4) / 3) : 12;
		break;

	case PM_ButtonShiftHorizontal:
	case PM_ButtonShiftVertical:
		ret = 0;
		break;

	case PM_ButtonIconSize:
		ret = 20;
		break;

	case PM_HeaderMargin:
		// Headers use same sizing logic as buttons
		ret = proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget)
			+ proxy()->pixelMetric(PM_ButtonMargin, opt, widget) / 2;
		break;


	// CHECKBOXES / RADIO BUTTONS
	// -------------------------------------------------------------------
	case PM_IndicatorWidth:
	case PM_IndicatorHeight:
	case PM_ExclusiveIndicatorWidth:
	case PM_ExclusiveIndicatorHeight:
		ret = RADIO_SIZE;
		break;

	case PM_CheckBoxLabelSpacing:
	case PM_RadioButtonLabelSpacing:
		ret = 2*INDICATOR_SPACING + FOCUS_LINE_WIDTH + FOCUS_PADDING;
		break;

	// SPLITTERS / HANDLES
	// -------------------------------------------------------------------
	case PM_DockWidgetSeparatorExtent:
	case PM_SplitterWidth:
		ret = 6;
		break;

	case PM_ToolBarHandleExtent:
	case PM_DockWidgetHandleExtent:
		ret = 10;
		break;

	// TABS
	// -------------------------------------------------------------------
	case PM_TabBarTabOverlap:
		ret = 1;
		break;

	case PM_TabBarTabHSpace:
		ret = 11;
		break;

	case PM_TabBarTabVSpace:
		ret = 13;
		break;

	case PM_TabBarBaseHeight:
		ret = 0;
		break;

	case PM_TabBarBaseOverlap:
		ret = 2;
		break;

	case PM_TabBarTabShiftVertical:
		ret = 0;
		break;

	// MENUS
	// -------------------------------------------------------------------
	case PM_MenuBarPanelWidth:
		ret = 1;
		break;

	case PM_MenuHMargin:
		ret = 1;
		break;
		
	case PM_MenuVMargin:
		ret = 2;
		break;

	case PM_SubMenuOverlap:
		ret = 2;
		break;

	case PM_MenuScrollerHeight:
		ret = 16;
		break;

	case PM_MenuTearoffHeight:
		ret = 3*MENU_YTHICKNESS + 4;
		break;

	// SCROLLBAR
	// ------------------------------------------------------------------------
	case PM_ScrollBarExtent:
		ret = 15;
		break;
		
	case PM_ScrollBarSliderMin:
		ret = 30;
		break;

	// SLIDER
	// ------------------------------------------------------------------------
	case PM_SliderControlThickness: {
		ret = proxy()->pixelMetric(PM_ScrollBarExtent, opt, widget); // 15 - GTk 2 uses the same as scrollbar
		if (const QStyleOptionSlider *sl = qstyleoption_cast<const QStyleOptionSlider *>(opt)) {
			const int space = (sl->orientation == Qt::Horizontal) ? sl->rect.height() : sl->rect.width();
			if (space > 0 && space < ret)
				ret = space;
		}
		break;
	}

	case PM_SliderTickmarkOffset: {
		if (const QStyleOptionSlider *sl = qstyleoption_cast<const QStyleOptionSlider *>(opt)) {
			if (sl->tickPosition == QSlider::NoTicks) {
				const int space = (sl->orientation == Qt::Horizontal) ? sl->rect.height() : sl->rect.width();
				const int thickness = proxy()->pixelMetric(PM_SliderControlThickness, sl, widget);
				ret = qMax(0, (space - thickness) / 2);
				break;
			}
		}
		ret = QCommonStyle::pixelMetric(metric, opt, widget);
		break;
	}
		
	case PM_SliderLength: {
		ret = 31;
		if (const QStyleOptionSlider *slider = qstyleoption_cast<const QStyleOptionSlider *>(opt)) {
			const int space = (slider->orientation == Qt::Horizontal)
				? slider->rect.width() : slider->rect.height();
			if (space > 0 && space < ret)
				ret = space;
		}
		break;
	}

	case PM_SliderThickness:
		ret = proxy()->pixelMetric(PM_ScrollBarExtent, opt, widget)
			+ 2 * (FOCUS_LINE_WIDTH + FOCUS_PADDING);
		break;

	// TOOLBARS
	// ------------------------------------------------------------------------
	case PM_ToolBarFrameWidth:
		ret = 1;
		break;
		
	case PM_ToolBarItemSpacing:
		ret = 0;
		break;

	case PM_ToolBarIconSize:
		ret = 24;
		break;

	case PM_ToolBarSeparatorExtent: {
		ret = 12;
		break;
	}

	// GENERAL
	// ------------------------------------------------------------------------
	case PM_DefaultFrameWidth:
		ret = 2;
		break;

	case PM_DockWidgetTitleMargin:
		ret = proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget);
		break;
		
	case PM_MaximumDragDistance:
		ret = -1;
		break;

	case PM_ProgressBarChunkWidth:
		ret = 2;
		break;

	case PM_MessageBoxIconSize:
		ret = 48;
		break;

	case PM_SizeGripSize:
		ret = 18;
		break;

	case PM_ScrollView_ScrollBarSpacing:
		ret = 3;
		break;
		
	default:
		ret = QCommonStyle::pixelMetric(metric, opt, widget);
		break;
	}

	return ret;
}

QSize
BluecurveStyle::sizeFromContents(ContentsType contents,
								 const QStyleOption *opt,
								 const QSize &contentsSize,
								 const QWidget *widget) const
{
	QSize size(contentsSize);
	if (!opt)
		return size;

	switch (contents) {
	// BUTTONS
	// -------------------------------------------------------------------
	case CT_PushButton: {
		size = QCommonStyle::sizeFromContents( contents, opt, contentsSize, widget );
		if (widget && qobject_cast<QDialogButtonBox *>(widget->parentWidget())) {
			// Dialog buttons in GTK 2 have a hardcoded min width of 85 and min height of 27, and
			// an additional 4px of padding added horizontally
			size.rwidth() += 8;
			size = size.expandedTo(QSize(85, 27));
		}
		break;
	}

	case CT_ToolButton: {
		const QStyleOptionToolButton *toolbutton = qstyleoption_cast<const QStyleOptionToolButton *>(opt);
		if (!toolbutton)
			break;

		const int fw = proxy()->pixelMetric(PM_DefaultFrameWidth, toolbutton, widget);
		const int bm = proxy()->pixelMetric(PM_ButtonMargin, toolbutton, widget);

		if (toolbutton->features & QStyleOptionToolButton::MenuButtonPopup)
			size.rwidth() -= proxy()->pixelMetric(PM_MenuButtonIndicator, toolbutton, widget);
		size = QSize(size.width() + fw*2 + bm, size.height() + fw*2 + bm);
		if (toolbutton->features & QStyleOptionToolButton::MenuButtonPopup)
			size.rwidth() += fw*2 + bm + COMBO_MIN_ARROW_SIZE;
		
		break;
	}

	// MENU ITEMS
	// -------------------------------------------------------------------
	case CT_MenuItem:
	case CT_MenuBarItem: {
		const QStyleOptionMenuItem *menuitem = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
		if (!menuitem)
			break;

		// Set separator dimensions
		if (menuitem->menuItemType == QStyleOptionMenuItem::Separator) {
			size = QSize(10, 4*MENU_YTHICKNESS);
			break;
		}

		// Set menuitem height
		const int iconExtent = proxy()->pixelMetric(PM_SmallIconSize, menuitem, widget);
		const QFontMetricsF fm(menuitem->font);
		const int h = qMax( // follow pango's logic for the text height
			qCeil(fm.ascent()) + qCeil(fm.descent()) + 2*MENU_YTHICKNESS,
			menuitem->icon.actualSize(QSize(iconExtent, iconExtent)).height());
							
		// Set menuitem width
		int w = 2*MENU_XTHICKNESS;
		if (contents == CT_MenuItem) {
			const int toggleSize = qMax(menuitem->maxIconWidth - 4, RADIO_SIZE) + MENU_TOGGLE_SPACING;
			w += size.width() + 2*MENU_HPADDING;
			if (menuitem->menuItemType == QStyleOptionMenuItem::SubMenu)
				w += MENU_ARROW_WIDTH;
			w += 2*toggleSize;
			if (menuitem->text.contains(u'\t'))
				w += MENU_ACCEL_PADDING;
		} else {
			// menubar items
			static const QRegularExpression re(QStringLiteral("&(.)"));
			QString text = menuitem->text;
			const int contentWidth = (menuitem->icon.isNull() && !text.isEmpty()) ?
				qRound(fm.horizontalAdvance(text.replace(re, QStringLiteral("\\1")))) :
				size.width();			
			w += contentWidth + 2*MENUBAR_HPADDING;
		}
		
		size = QSize(w,h);	
		break;
	}
		
	// CHECK/RADIO
	// -------------------------------------------------------------------
	case CT_CheckBox:
	case CT_RadioButton: {
		size = QCommonStyle::sizeFromContents(contents, opt, contentsSize, widget);
		constexpr int minExtent = RADIO_SIZE + 2 * (INDICATOR_SPACING + FOCUS_LINE_WIDTH + FOCUS_PADDING);
		size = size.expandedTo(QSize(minExtent, minExtent));
		break;
	}

	// COMBO BOX
	// -------------------------------------------------------------------
	case CT_ComboBox: {
		const QStyleOptionComboBox *combobox = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
		if (!combobox)
			break;

		const int fw = combobox->frame ? proxy()->pixelMetric(PM_ComboBoxFrameWidth, combobox, widget) : 0;
		const int arrowSize = qMax(COMBO_MIN_ARROW_SIZE, combobox->fontMetrics.height());
		const int textMargins = 2 * (proxy()->pixelMetric(PM_FocusFrameHMargin, combobox, widget) + 1);

		int w = size.width() + textMargins;
		int h = size.height();

		if (combobox->editable) {
			const int bm = proxy()->pixelMetric(PM_ButtonMargin, combobox, widget);
			const int bfw = proxy()->pixelMetric(PM_DefaultFrameWidth, combobox, widget);
			const int arrowExtent = arrowSize + 2 * bfw + bm;

			w += arrowExtent + 2 * fw;
			h = qMax(h + 2 * (fw + ENTRY_INNER_BORDER), arrowExtent);
		} else {
			constexpr int padding = FOCUS_LINE_WIDTH + FOCUS_PADDING;
			const int sepWidth = fw;
			const int arrowWidth = arrowSize + padding;

			w += arrowWidth + sepWidth + 2 * (fw + padding);
			h = qMax(h, arrowSize) + 2 * (fw + padding);
		}

		size = QSize(w, h);
		break;
	}

	// LINE EDIT
	// -------------------------------------------------------------------
	case CT_LineEdit: {
		if (const auto *frameOpt = qstyleoption_cast<const QStyleOptionFrame *>(opt))
			size += QSize(2 * frameOpt->lineWidth,
						  2 * (frameOpt->lineWidth + ENTRY_INNER_BORDER - 1));
		break;
	}
		
	// SPIN BOX
	// -------------------------------------------------------------------
	case CT_SpinBox: {
		const QStyleOptionSpinBox *spinbox = qstyleoption_cast<const QStyleOptionSpinBox *>(opt);
		if (!spinbox)
			break;

		const int fw = spinbox->frame ? proxy()->pixelMetric(PM_SpinBoxFrameWidth, spinbox, widget) : 0;
		size += QSize(2 * (fw + ENTRY_INNER_BORDER), 2 * (fw + ENTRY_INNER_BORDER - 1));

		if (spinbox->buttonSymbols != QAbstractSpinBox::NoButtons) {
			const QFont font = widget ? widget->font() : QFont();
			const int arrowSize = qMax((font.pixelSize() > 0) ? font.pixelSize() : qRound(font.pointSizeF()), 6) & ~1;
			const int btnWidth = arrowSize + 2 * proxy()->pixelMetric(PM_DefaultFrameWidth, spinbox, widget);
			size.rwidth() += btnWidth - fw; // buttons overlap the right frame
		}
		break;
	}

	// RESIZE GRIP
	// -------------------------------------------------------------------
	case CT_SizeGrip: {
		const int extent = proxy()->pixelMetric(PM_SizeGripSize, opt, widget);
		size = size.expandedTo(QSize(extent, extent));
		break;
	}

	// SLIDER
	// -------------------------------------------------------------------
	case CT_Slider: {
		const QStyleOptionSlider *slider = qstyleoption_cast<const QStyleOptionSlider *>(opt);
		if (!slider)
			break;

		const int thickness = proxy()->pixelMetric(PM_SliderThickness, slider, widget);
		const bool horizontal = (slider->orientation == Qt::Horizontal);
		size = QCommonStyle::sizeFromContents( contents, slider, contentsSize, widget ).expandedTo(
			QSize(horizontal ? 0 : thickness, horizontal ? thickness : 0));
		break;
	}

	// PROGRESS BAR
	// -------------------------------------------------------------------
	case CT_ProgressBar: {
		const QStyleOptionProgressBar *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(opt);
		if (!bar)
			break;
		
		const bool horizontal = bar->state & State_Horizontal;
		size = size.expandedTo(QSize(horizontal ? 0 : 22, horizontal ? 20 : 0)); // Expand to minimum sizes per GTK.
		if (bar->textVisible) {
			// If the bar has a visible text label, we need to ensure there's enough space
			const int padding = 2*(proxy()->pixelMetric(PM_DefaultFrameWidth, bar, widget) + 1); // padding surrounding text
			const QFontMetrics fm(bar->fontMetrics);
			const QString text(bar->text);
			size = size.expandedTo(QSize(fm.horizontalAdvance(text) + padding, fm.height() + padding));
		}
		break;
	}
		
	default: {
		size = QCommonStyle::sizeFromContents(contents, opt, contentsSize, widget);
		break;
	}
	}

	return size;
}

int
BluecurveStyle::styleHint(StyleHint sh, const QStyleOption *opt,
						  const QWidget *widget,
						  QStyleHintReturn *hret) const
{
	int ret;

	switch (sh) {
	case SH_EtchDisabledText:
	case SH_ScrollBar_MiddleClickAbsolutePosition:
	case SH_ScrollView_FrameOnlyAroundContents:
	case SH_Slider_SnapToValue:
	case SH_PrintDialog_RightAlignButtons:
	case SH_FontDialog_SelectAssociatedText:
	case SH_Menu_SpaceActivatesItem:
	case SH_MenuBar_AltKeyNavigation:
	case SH_Menu_MouseTracking:
	case SH_MenuBar_MouseTracking:
#if QT_VERSION >= QT_VERSION_CHECK(6, 11, 0)
	case SH_ComboBox_ListMouseTracking_Current:
#else
	case SH_ComboBox_ListMouseTracking:
#endif
	case SH_ComboBox_Popup:
	case SH_UnderlineShortcut:
	case SH_DialogButtonBox_ButtonsHaveIcons:
	case SH_ItemView_ShowDecorationSelected: {
		ret = true;
		break;
	}
		
	case SH_Menu_SubMenuPopupDelay: { // default value used in GTK 2
		ret = 225;
		break;
	}

	case SH_DialogButtonLayout: {
		ret = QDialogButtonBox::GnomeLayout;
		break;
	}
	
	default: {
		ret = QCommonStyle::styleHint(sh, opt, widget, hret);
		break;
	}
	}
	
	return ret;
}

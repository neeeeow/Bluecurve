/*
  Bluecurve Qt5/6 style.

  Copyright (c) 2025-2026 neeeeow
  Author: neeeeow (https://github.com/neeeeow/Bluecurve-Qt)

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
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/  

#include "bluecurvestyle.h"
#include "bits.h"

#include <QStyleOption>
#include <QDialogButtonBox>

// Sizes of check/radio buttons
#define RADIO_SIZE 13
#define CHECK_SIZE 13

// Width of the menu button in toolbutton
#define MENU_BUTTON_WIDTH 25

// const used in gdk_pixbuf_saturate_and_pixelate
#define DARK_FACTOR 0.7

// GTK 2 focus padding consts (used by most widgets)
#define FOCUS_LINE_WIDTH 1
#define FOCUS_PADDING 1

// GTK 2 menu consts
#define MENU_XTHICKNESS 4
#define MENU_YTHICKNESS 5
#define MENU_HMARGIN 4
#define MENU_ARROW_WIDTH 8
#define MENU_ARROW_HEIGHT 9

#define CLAMP(x, low, high)  (((x) > (high)) ? (high) : (((x) < (low)) ? (low) : (x)))
#define CLAMP_UCHAR(v) ((unsigned char) (CLAMP (((int)v), (int)0, (int)255)))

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
	// if the device has rotate, shear, or projection transformations, then we don't do anything.
	// of course, if it is an identity matrix we also skip, because then there's nothing to
	// invert.
	if (dt.type() > QTransform::TxScale || dt.isIdentity())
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
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	float h, s, l;
#else
	qreal h, s, l;
#endif	
	ca.getHslF(&h, &s, &l);

	s *= k;
	l *= k;

	QColor cb;
	cb.setHslF(h, qBound(0.0,s,1.0), qBound(0.0,l,1.0));
	return cb;
}

/* We assume this seldom collides, since we can only cache one at a time */
static long
hashColorGroup (const QPalette &palette)
{
	return palette.button().color().rgb() << 8 ^ palette.highlight().color().rgb();
}


static QImage
generate_bit (unsigned char alpha[], const QColor &color, double mult)
{
	 unsigned int r, g, b;
	 QRgb *pixels;
	 int w, h;
	 int x, y;
  
	 r = (int) (color.red() * mult);
	 r = std::min<int>(r, 255);
	 g = (int) (color.green() * mult);
	 g = std::min<int>(g, 255);
	 b = (int) (color.blue() * mult);
	 b = std::min<int>(b, 255);
  
	 QImage image (RADIO_SIZE, RADIO_SIZE, QImage::Format_ARGB32);

	 w = image.width();
	 h = image.height();

	 for (y=0; y < h; y++)
	 {
		  pixels = (QRgb *)image.scanLine(y);
		  for (x=0; x < w; x++)
			   pixels[x] = qRgba (r, g, b, alpha?alpha[y*w+x]:255);
	 }

	 return image;
}

static QImage
colorize_bit (unsigned char *bit,
              unsigned char *alpha,
              const QColor  &new_color)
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

			   dest[x] = qRgba (CLAMP_UCHAR (dr), CLAMP_UCHAR (dg), CLAMP_UCHAR (db), asrc[x]);
		  }
	 }

	 return image;
}

static void
composeImage (QImage &destImg, QImage &srcImg)
{
	int w, h, x, y;
	QRgb *src, *dest;
	unsigned int a;
	QRgb s, d;

	w = destImg.width();
	h = destImg.height();

	for (y = 0; y < h; y++)
	{
		src = (QRgb *)srcImg.scanLine(y);
		dest = (QRgb *)destImg.scanLine(y);

		for (x = 0; x < w; x++)
		{
			s = src[x];
			d = dest[x];
          
			a = qAlpha(s);

			dest[x] = qRgba ((qRed(s) * a + (255-a)*qRed(d)) / 255,
							 (qGreen(s) * a + (255-a)*qGreen(d)) / 255,
							 (qBlue(s) * a + (255-a)*qBlue(d)) / 255,
							 a + ((255-a)*qAlpha(d)) / 255);
		}
	}
}


static QPixmap
pixmap_saturate_and_pixelate(const QPixmap &src,
							 qreal saturation,
							 bool pixelate)
{
	/* Reimp of gdk_pixbuf_saturate_and_pixelate */
	if (saturation == 1.0 && !pixelate)
		return src;

	// Convert pixmaps to images
	QImage src_img(src.toImage());
	QImage dest_img(src_img);

	// Convert to Format_ARGB32, to make manipulation easier
	src_img.convertTo(QImage::Format_ARGB32);
	dest_img.convertTo(QImage::Format_ARGB32);

	const int width = src_img.width();
	const int height = src_img.height();
	
	for (int i = 0; i < height; i++) {
		// best practice to cast to QRgb, per Qt documentation
	    const QRgb *src_line = reinterpret_cast<const QRgb *>(src_img.constScanLine(i));
	    QRgb *dest_line = reinterpret_cast<QRgb *>(dest_img.scanLine(i));

		for (int j = 0; j < width; j++) {
			QRgb src_pixel = src_line[j];
			int dest_r, dest_g, dest_b, dest_a; // dest QRgb values
			
			const int intensity = (int)(qRed(src_pixel) * 0.3 + qGreen(src_pixel) * 0.59 + qBlue(src_pixel) * 0.11);
			auto saturate = [saturation, intensity](int v) {
				return (1.0 - saturation) * intensity + saturation * v;
			};

			if (pixelate && (i + j) % 2 == 0) {
				dest_r = intensity / 2 + 127;
				dest_g = intensity / 2 + 127;
				dest_b = intensity / 2 + 127;
			} else if (pixelate) {
				dest_r = qBound(0, (int)(saturate(qRed(src_pixel)) * DARK_FACTOR), 255);
				dest_g = qBound(0, (int)(saturate(qGreen(src_pixel)) * DARK_FACTOR), 255);
				dest_b = qBound(0, (int)(saturate(qBlue(src_pixel)) * DARK_FACTOR), 255);
			} else {
				dest_r = qBound(0, (int)saturate(qRed(src_pixel)), 255);
				dest_g = qBound(0, (int)saturate(qGreen(src_pixel)), 255);
				dest_b = qBound(0, (int)saturate(qBlue(src_pixel)), 255);
			}

			dest_a = qAlpha(src_pixel);
			dest_line[j] = qRgba(dest_r, dest_g, dest_b, dest_a);
		}
	}
	
	return QPixmap::fromImage(dest_img);
}

/* Arrow drawing logic taken from Bluecurve GTK+ 2.0 engine
   Copyright: Garrett LeSage, Alexander Larsson */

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
		p->drawPoint(x, y1+2);
		p->drawPoint(x, y2-2);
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
			arrow_draw_vline (p, y + j, y + height - j - 1,  x + i, i == 0);
		break;
	}
			
	default: {
		break;
	}
	}
}

void
BluecurveStyle::polish(QWidget *widget)
{
	if (widget->inherits("QAbstractButton") ||
		widget->inherits("QComboBox") ||
		widget->inherits("QSplitterHandle") ||
		widget->inherits("QSpinBox") ||
		widget->inherits("QDateTimeEdit"))
		widget->setAttribute(Qt::WA_Hover, true);

	if (widget->inherits("QScrollBar") ||
		widget->inherits("QAbstractSlider")) {
		widget->setMouseTracking(true);
		widget->setAttribute(Qt::WA_Hover, true);
	}
	
	QCommonStyle::polish(widget);
}

BluecurveStyle::BluecurveColorData *
BluecurveStyle::realizeData (const QPalette &palette) const
{
	BluecurveColorData *cdata;
	int i, j;

	cdata = new BluecurveColorData;
	cdata->buttonColor = palette.button().color().rgb();
	cdata->spotColor = palette.highlight().color().rgb();

	for (i = 0; i < 8; i++) { // precompute the shade colors
		cdata->btnShades[i] = shade(palette.button().color(), shadeFactors[i]);
		cdata->bgShades[i] = shade(palette.window().color(), shadeFactors[i]);
	}

	cdata->spots[0] = shade(palette.highlight().color(), 1.62);
	cdata->spots[1] = shade(palette.highlight().color(), 1.05);
	cdata->spots[2] = shade(palette.highlight().color(), 0.72);

	QImage dot, inconsistent, outline, circle, check, base;

	dot = colorize_bit (dot_intensity, dot_alpha, palette.highlight().color());
	outline = generate_bit (outline_alpha, cdata->btnShades[6], 1.0);

	QImage composite (RADIO_SIZE, RADIO_SIZE, QImage::Format_ARGB32);

	for (i = 0; i < 2; i++) {
		for (j = 0; j < 2; j++) {
			if (i == 0) {
				composite.fill (palette.button().color().rgb());
			} else {
				composite.fill (palette.midlight().color().rgb());
			}
			composeImage (composite, outline);

			if (j == 0) {
				circle = generate_bit (circle_alpha, QColor(Qt::white), 1.0);
			} else {
				circle = generate_bit (circle_alpha, cdata->btnShades[1], 1.0);
			}

			composeImage (composite, circle);

			cdata->radioPix[i*4+j*2+0] = QPixmap (QPixmap::fromImage(composite));

			composeImage (composite, dot);
			cdata->radioPix[i*4+j*2+1] = QPixmap (QPixmap::fromImage(composite));
		}
	}

	QImage mask = outline.createAlphaMask();
	cdata->radioMask = QBitmap (QBitmap::fromImage(mask));

	check = generate_bit (check_alpha, palette.highlight().color(), 1.0);
	inconsistent = generate_bit (check_inconsistent_alpha, palette.highlight().color(), 1.0);

	for (i = 0; i < 2; i++) {
		if (i == 0) {
			base = generate_bit (check_base_alpha, QColor(Qt::white), 1.0);
		} else {
			base = generate_bit (check_base_alpha, cdata->btnShades[1], 1.0);
		}

		composite.fill (cdata->btnShades[6].rgb());
		composeImage (composite, base);
		cdata->checkPix[i*3+0] = QPixmap (QPixmap::fromImage(composite));

		composeImage (composite, check);
		cdata->checkPix[i*3+1] = QPixmap (QPixmap::fromImage(composite));

		composite.fill (cdata->btnShades[6].rgb());
		composeImage (composite, base);
		composeImage (composite, inconsistent);
		cdata->checkPix[i*3+2] = QPixmap (QPixmap::fromImage(composite));
	}	

    // GTK check marks - 0 is highlighted, 1 is normal 
	check = generate_bit (checkmark, palette.highlightedText().color(), 1.0);
	cdata->checkMark[0] = QPixmap (QPixmap::fromImage(check));
	check = generate_bit (checkmark, palette.buttonText().color(), 1.0);
	cdata->checkMark[1] = QPixmap (QPixmap::fromImage(check));
	
	return cdata;
}

const BluecurveStyle::BluecurveColorData *
BluecurveStyle::lookupData (const QPalette &palette) const
{

	BluecurveColorData *cdata;
	long h;
	QCache<long, BluecurveColorData> *cache;

	h = hashColorGroup(palette);

	// Doing this cast seems very wrong but the original theme does it this way,
	// and it doesn't affect compilation... so who cares, right?
	cache = (QCache<long, BluecurveColorData> *)&m_dataCache;

	cdata = cache->object(h);

	if (cdata == 0 || !cdata->isGroup(palette)) {
		if (cdata != 0) {
			cache->remove (h);
		}

		cdata = realizeData (palette);
		cache->insert (h, cdata);
	}

	return cdata;	
	
}

QPixmap
BluecurveStyle::iconPixmap(const QIcon &icon, const QSize &size,
						   QIcon::State state, const QStyleOption *opt,
						   const QPainter *p, const QWidget *widget) const
{	
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	Q_UNUSED(widget);
	QPixmap pm = icon.pixmap(size, getDpr(p), QIcon::Normal, state);
#else
	Q_UNUSED(p);
	QPixmap pm = icon.pixmap(widget ? widget->window()->windowHandle() : nullptr,
							 size, QIcon::Normal, state);
#endif
	
	return proxy()->generatedIconPixmap((opt && !(opt->state & State_Enabled)) ? QIcon::Disabled : QIcon::Normal, pm, opt);
}

QPixmap
BluecurveStyle::generatedIconPixmap(QIcon::Mode iconMode, const QPixmap &pixmap,
									const QStyleOption *opt) const
{
	Q_UNUSED(opt);
	if (iconMode == QIcon::Disabled)
		return pixmap_saturate_and_pixelate(pixmap, 0.8, true);
	else
		return pixmap;
}

void
BluecurveStyle::drawLightBevel(QPainter *p, const QRect &rect, const QPalette &palette,
							   bool sunken, int lineWidth, const QBrush *fill,
							   bool btnPal, bool dark) const
{
	if (rect.isEmpty() || lineWidth < 0)
		return;
	
	// Set up QPainter and drawing rectangle for HiDPI scaling if necessary
	p->save();
	const QRect r = scalePainter(p, rect);

	// Color data for shades
	const BluecurveColorData *cdata = lookupData(palette);

	// Set outer border color
	if (btnPal)
		p->setPen(dark ? cdata->btnShades[6] : cdata->btnShades[5]);
	else
		p->setPen(dark ? cdata->bgShades[6] : cdata->bgShades[5]);

	if (lineWidth == 1) {
		// special case for lineWidth == 1		
		const int x1 = r.x(); const int y1 = r.y();
		const int x2 = r.x() + r.width() - 1; const int y2 = r.y() + r.height() - 1;
		if (sunken) {
			p->drawLine(x1,y1,x1,y2); // left
			p->drawLine(x1,y1,x2,y1); // top
			p->setPen(Qt::white);
			p->drawLine(x1,y2,x2,y2); // bottom
			p->drawLine(x2,y1,x2,y2); // right
		} else {
			p->drawLine(x1,y2,x2,y2); // bottom
			p->drawLine(x2,y1,x2,y2); // right
			p->setPen(Qt::white);
			p->drawLine(x1,y1,x1,y2); // left
			p->drawLine(x1,y1,x2,y1); // top
		}
	} else if (lineWidth >= 2) {
		// Outside border
		p->drawRect(r.adjusted(0, 0, -1, -1));

		const QColor shadow = btnPal ? cdata->btnShades[2] : cdata->bgShades[2];

		// Draw the bevel (NB: the white line always overlaps the grey)
		for (int i = 1; i < lineWidth; i++) {
			const int x1 = r.x()+i; const int y1 = r.y()+i;
			const int x2 = r.x() + r.width() - 1 - i; const int y2 = r.y() + r.height() - 1 - i;
			if (x1 > x2 || y1 > y2)
				break;
			if (sunken) {
				p->setPen(shadow);
				p->drawLine(x1,y1,x1,y2); // left
				p->drawLine(x1,y1,x2,y1); // top
				p->setPen(Qt::white);
				p->drawLine(x1,y2,x2,y2); // bottom
				p->drawLine(x2,y1,x2,y2); // right
			} else {
				p->setPen(shadow);
				p->drawLine(x1,y2,x2,y2); // bottom
				p->drawLine(x2,y1,x2,y2); // right
				p->setPen(Qt::white);
				p->drawLine(x1,y1,x1,y2); // left
				p->drawLine(x1,y1,x2,y1); // top
			}
		}
	}   
	
	// Fill
	if (fill)	
		p->fillRect(r.adjusted(lineWidth, lineWidth, -lineWidth, -lineWidth), *fill);
		
	p->restore();
}

void
BluecurveStyle::drawGradientBox(QPainter *p, const QStyleOption *opt,
								const BluecurveColorData *cdata,
								qreal shade1, qreal shade2) const
{
	p->save();
	const QRect r = scalePainter(p, opt->rect);

	// Gradient...
	const bool horiz = !(opt->state & State_Horizontal); // If the widget is vertical, use a horizontal gradient
	const QRect gradRect(r.left()+2, r.top()+2, r.width()-2, r.height()-2);
	QLinearGradient gradient(0, 0, horiz ? 1 : 0, horiz ? 0 : 1);
	gradient.setCoordinateMode(QGradient::ObjectBoundingMode);
	gradient.setColorAt(0, shade(opt->palette.highlight().color(), shade1));
	gradient.setColorAt(1, shade(opt->palette.highlight().color(), shade2));
	p->fillRect(gradRect, gradient);

	// 3d border effect...
	p->setPen(cdata->spots[2]);
	p->setBrush(Qt::NoBrush);
	p->drawRect(r.adjusted(0,0,-1,-1));

	//	We draw the bottom and right lines first ...
	p->setPen(cdata->spots[1]);
	p->drawLine(r.left()+1, r.bottom()-1, r.right()-1, r.bottom()-1);
	p->drawLine(r.right()-1, r.top()+1, r.right()-1, r.bottom()-1);

	//	Because the lighter lines should overlap them on the corner pixels
	p->setPen(cdata->spots[0]);
	p->drawLine(r.left()+1, r.top()+1, r.right()-1, r.top()+1);
	p->drawLine(r.left()+1, r.top()+1, r.left()+1, r.bottom()-1);

	p->restore();
}

void
BluecurveStyle::drawItemText(QPainter *painter, const QRect &rect, int alignment, const QPalette &pal,
							 bool enabled, const QString& text, QPalette::ColorRole textRole) const
{
	if (text.isEmpty())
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
			return;
		} else if (proxy()->styleHint(SH_EtchDisabledText)) {
			QPen pen = painter->pen();
			painter->setPen(Qt::white); // Compared to QStyle's default implementation, Bluecurve *always* uses white etching
			painter->drawText(rect.adjusted(1, 1, 1, 1), alignment, text);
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
	const BluecurveColorData *cdata = lookupData(opt->palette);
	if (!cdata)
		return;
	
	switch (pe) {
	// BUTTONS
	// -------------------------------------------------------------------
	case PE_PanelButtonCommand:
	case PE_PanelButtonBevel:
	case PE_PanelButtonTool:
	case PE_IndicatorButtonDropDown: {
		const QStyleOptionButton *button = qstyleoption_cast<const QStyleOptionButton *>(opt);
		const bool enabled = opt->state & State_Enabled;
		
		const QBrush *fill = &opt->palette.button(); // default to the standard button fill

		if (enabled && (opt->state & State_Sunken))
			fill = &opt->palette.mid();
		else if (enabled && (opt->state & State_MouseOver))
			fill = &opt->palette.midlight();
		else if (enabled && (opt->state & State_On))
			fill = &opt->palette.mid();
		else if (button && (button->features & QStyleOptionButton::Flat))
			// flat buttons should never be filled in
			fill = nullptr;

		if (fill) // buttons with no fill should have no border
			drawLightBevel(p, opt->rect, opt->palette, opt->state & (State_On | State_Sunken),
						   proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget), fill, true, true);

		if (button && (button->features & QStyleOptionButton::DefaultButton)) {
			// For default buttons, we draw a black border instead of the standard light bevel border
			p->save();
		    const QRect r = scalePainter(p, opt->rect);
			p->setPen(Qt::black);
			p->setBrush(Qt::NoBrush);
			p->drawRect(r.adjusted(0,0,-1,-1));
			p->restore();
		}

		break;
	}
		
	case PE_FrameButtonBevel:
	case PE_FrameButtonTool: {
		drawLightBevel(p, opt->rect, opt->palette, opt->state & (State_On | State_Sunken),
					   proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget), nullptr, true, true);
		break;
	}
		
	case PE_FrameDefaultButton: {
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

		// Draw the button
		proxy()->drawPrimitive(PE_PanelButtonTool, &button, p, widget);

		// Draw icon
		const int iconExtent(proxy()->pixelMetric(QStyle::PM_SmallIconSize, opt, widget));
		const QIcon icon = QIcon::fromTheme(QStringLiteral("tab-close"));
		const QIcon::State state = (opt->state & State_On) ? QIcon::On : QIcon::Off;
		const QPixmap pixmap = iconPixmap(icon, QSize(iconExtent, iconExtent),
										  state, opt, p, widget);
	    proxy()->drawItemPixmap(p, button.rect, Qt::AlignCenter, pixmap);
		
		break;
	}
		
	// CHECK/RADIO INDICATORS
	// -------------------------------------------------------------------
	case PE_IndicatorMenuCheckMark: {
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		const QPoint qp = QPoint(r.center().x() - RADIO_SIZE/4, 
								 r.center().y() - RADIO_SIZE/2);
		if (opt->state & State_Selected)
			p->drawPixmap(qp, cdata->checkMark[0]);
		else
			p->drawPixmap(qp, cdata->checkMark[1]);

		p->restore();
		break;		
	}

	case PE_IndicatorCheckBox: {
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
		const int offset = r.width()/2 - checkPix.width()/2;

		p->drawPixmap(r.x() + offset, r.y() + offset, checkPix);
		p->restore();
		break;
	}

	case PE_IndicatorRadioButton: {
		p->save();
		const QRect r = scalePainter(p, opt->rect);
		
		QPixmap radio(13,13); // Pixmap for drawing the radio button
		QPainter radioPainter(&radio);

		int pix = 0;
		if (opt->state & State_MouseOver) {
			pix += 4;
			radio.fill(opt->palette.brush(QPalette::Midlight).color());
		} else {
			radio.fill(opt->palette.brush(QPalette::Window).color());
		}

		if (opt->state & State_Sunken)
			pix += 2;
		if (opt->state & State_On)
			pix += 1;
		
		radioPainter.drawPixmap(0,0, cdata->radioPix[pix]);
		radioPainter.end();
		radio.setMask(cdata->radioMask);	   

		const int offset = r.width() / 2 - radio.width() / 2;
		
		p->drawPixmap(r.x() + offset, r.y() + offset, radio);
		p->restore();
		break;			
	}

	// SEPARATORS AND HANDLES
	// -------------------------------------------------------------------
	case PE_IndicatorToolBarHandle: {
		// Background fill
		p->fillRect(opt->rect, opt->palette.window());		
		p->save();
	    const QRect r = scalePainter(p, opt->rect);
		const QStyle::State state = opt->state | State_Raised;

		if (state & State_Horizontal) {
			int xx = r.left() + (r.width() - 4) / 2;
			int yy = r.top() + 3;
			const int nLines = (r.height() - 6) / 5;

			for (int i = 0; i < nLines; yy += 5, i++) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(xx, yy + 3, xx + 3, yy);
				p->setPen(Qt::white);
				p->drawLine(xx, yy + 4, xx + 3, yy + 1);
			}			
		} else {
			int xx = r.left() + 3;
			int yy = r.top() + (r.height() - 4) / 2;
			const int nLines = (r.width() - 6) / 4;

			for (int i = 0; i < nLines; xx += 5, i++) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(xx + 3, yy,
							xx, yy + 3);
				p->setPen(Qt::white);
				p->drawLine(xx + 3, yy + 1,
							xx + 1, yy + 4);
			}
		}

		p->restore();
		break;
	}

	case PE_IndicatorToolBarSeparator: {
		if (opt->rect.width() > 20 || opt->rect.height() > 20) {
			p->save();
		    const QRect r = scalePainter(p, opt->rect);
			if (opt->state & State_Horizontal) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(r.left() + 1, r.top() + 6, r.left() + 1, r.bottom() - 6);
				p->setPen(cdata->bgShades[3]);
				p->drawLine(r.left() + 2, r.top() + 6, r.left() + 2, r.bottom() - 6);
			} else {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(r.left() + 6, r.top() + 1, r.right() - 6, r.top() + 1);
				p->setPen(cdata->bgShades[3]);
				p->drawLine(r.left() + 6, r.top() + 2, r.right() - 6, r.top() + 2);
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
	case PE_Frame:
	case PE_FrameMenu:
	case PE_FrameWindow:
	case PE_FrameDockWidget: {
		const QStyleOptionFrame *frame = qstyleoption_cast<const QStyleOptionFrame *>(opt);
		const int lw = (frame && frame->lineWidth > 0) ? frame->lineWidth : // we always want >0 line width
			proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget);
		drawLightBevel(p, opt->rect, opt->palette, opt->state & State_Sunken, lw);
		break;
	}
		
	case PE_FrameTabWidget: {
		// For the tab frame, always use a line width of 2, to keep consistency with the tabs
		// themselves
		drawLightBevel(p, opt->rect, opt->palette, false, 2,
					   nullptr, false, true);
		break;
	}

	case PE_FrameTabBarBase: {
		const QStyleOptionTabBarBase *tbb = qstyleoption_cast<const QStyleOptionTabBarBase *>(opt);
		if (!tbb)
			break;

		p->save();
	    const QRect r = scalePainter(p, opt->rect);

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
		default:
			break;
		}

		p->restore();
		break;
	}

	case PE_FrameGroupBox: {
		const QStyleOptionFrame *frame = qstyleoption_cast<const QStyleOptionFrame *>(opt);
		if (!frame)
			break;

		p->save();
	    const QRect r = scalePainter(p, opt->rect);

		if (frame->features & QStyleOptionFrame::Flat) {
			// If the frame is flat, draw only the top part
			p->setPen(cdata->bgShades[3]);
			p->drawLine(r.left(), r.y(), r.right(), r.y());
			p->setPen(cdata->bgShades[0]);
			p->drawLine(r.left(), r.y() + 1, r.right(), r.y() + 1);			
		} else {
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
		p->save();
	    const QRect r = scalePainter(p, opt->rect);
		
		p->setPen(Qt::black);
		int rw = r.width(), rh = r.height(), rx = r.x(), ry = r.y();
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

	// PANELS
	// -------------------------------------------------------------------
	case PE_PanelLineEdit: {
		const QStyleOptionFrame *lineedit = qstyleoption_cast<const QStyleOptionFrame *>(opt);
		if (!lineedit)
			break;

		// background
		p->fillRect(opt->rect, opt->palette.base());

		// line edit bevel
		if (lineedit->lineWidth > 0){
			p->save();
			const QRect r = scalePainter(p, opt->rect);	

			// Outline
			p->setPen(cdata->btnShades[5]);
			p->drawRect(r.adjusted(0,0,-1,-1));

			// button bevel
			p->setPen(opt->palette.light().color());
			p->drawLine(r.x() + r.width() - 2, r.y() + 2,
						r.x() + r.width() - 2, r.y() + r.height() - 3); // right
			p->drawLine(r.x() + 2, r.y() + r.height() - 2,
						r.x() + r.width() - 2, r.y() + r.height() - 2); // bottom

			p->setPen(cdata->btnShades[1]);
			p->drawLine(r.x() + 1, r.y() + 2,
						r.x() + 1, r.y() + r.height() - 2); // left
			p->drawLine(r.x() + 1, r.y() + 1,
						r.x() + r.width() - 2, r.y() + 1); // top
	
			p->restore();
		}
		break;
	}

	case PE_PanelMenu: {
		// Do *only* the fill here, the menu frame is handled by
		// PE_FrameMenu
		p->fillRect(opt->rect, opt->palette.window());
		break;
	}
	
	case PE_PanelMenuBar: {
		p->fillRect(opt->rect, opt->palette.button());
		p->save();
	    const QRect r = scalePainter(p, opt->rect);
		
		p->setPen(cdata->btnShades[3]);
		p->drawLine(r.left(), r.bottom(), r.right(), r.bottom());

		p->restore();		
		break;
	}

	case PE_PanelStatusBar: {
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

		calculate_arrow_geometry(pe, x, y, width, height);

		if ( opt->state & State_Enabled )
			p->setPen( opt->state & State_Selected ? opt->palette.highlightedText().color() : cdata->btnShades[7]);
		else {
			p->setPen(Qt::white);
			drawArrow(p, pe, x+1, y+1, width, height);
			p->setPen(opt->palette.buttonText().color());
		}

		drawArrow(p, pe, x, y, width, height);

		p->restore();		
		break;
	}
	case PE_IndicatorHeaderArrow: {
		QStyleOption arrow(*opt);
		arrow.state |= State_Enabled;
		proxy()->drawPrimitive((arrow.state & State_UpArrow) ? PE_IndicatorArrowUp : PE_IndicatorArrowDown, &arrow, p, widget);
		break;
	}
	case PE_IndicatorSpinUp:
	case PE_IndicatorSpinDown: {
		QStyleOption arrow(*opt);
	    arrow.rect.adjust(1,3,-3,-1);
		
		if (pe==PE_IndicatorSpinUp)
			proxy()->drawPrimitive(PE_IndicatorArrowUp, &arrow, p, widget);
		else
			proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrow, p, widget);
		
		break;
	}

	// PROGRESS CHUNK
	// -------------------------------------------------------------------
	case PE_IndicatorProgressChunk: {
		drawGradientBox(p, opt, cdata, 0.92, 1.66);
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
	const BluecurveColorData *cdata = lookupData(opt->palette);
	
	switch (control) {
	// CHECK/RADIO
	// -------------------------------------------------------------------
	case CE_CheckBox:
	case CE_RadioButton: {
		if (opt->state & State_MouseOver)
			// draw the highlight if hovered, and then pass on to QCommonStyle
			p->fillRect(opt->rect, opt->palette.midlight());
		QCommonStyle::drawControl(control, opt, p, widget);
		break;
	}

		// HEADER SECTION
		// -------------------------------------------------------------------		
	case CE_HeaderSection: {
		drawLightBevel(p, opt->rect, opt->palette, opt->state & State_Sunken,
					   proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget),
					   &opt->palette.button(), true);
		break;
	}

	// TOOLBAR
    // -------------------------------------------------------------------	
	case CE_ToolBar: {		
		p->fillRect(opt->rect, opt->palette.window());

		p->save();
	    const QRect r = scalePainter(p, opt->rect);
		
		p->setPen(cdata->bgShades[0]);
		p->drawLine(r.left(), r.top(), r.right(), r.top());
		p->setPen(cdata->bgShades[3]);
		p->drawLine(r.left(), r.bottom(), r.right(), r.bottom());

		p->restore();		
		break;
	}

	// SPLITTER
	// -------------------------------------------------------------------
	case CE_Splitter: {
		if (opt->state & State_MouseOver)
			p->fillRect(opt->rect, opt->palette.midlight());

		p->save();
	    const QRect r = scalePainter(p, opt->rect);

		if (opt->state & State_Horizontal) {
			int xx = r.left() + (r.width() - 4) / 2;
			int yy = r.top() + (r.height() - 24) / 2;

			for (int i = 0; i < 5; yy += 5, i++) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(xx, yy + 3, xx + 3, yy);
				p->setPen(Qt::white);
				p->drawLine(xx, yy + 4, xx + 3, yy + 1);
			}			
		} else {
		    int xx = r.left() + (r.width() - 24) / 2;
			int yy = r.top() + (r.height() - 4) / 2;

			for (int i = 0; i < 5; xx += 5, i++) {
				p->setPen(cdata->bgShades[5]);
				p->drawLine(xx + 3, yy,
							xx, yy + 3);
				p->setPen(Qt::white);
				p->drawLine(xx + 3, yy + 1,
							xx + 1, yy + 4);
			}
		}

		p->restore();
		break;
	}

	// RUBBER BAND
	// -------------------------------------------------------------------
	case CE_RubberBand: {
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
			return;

		// Compute state for the button (if the scrollbar is at the edge, it *must* be disabled
		const bool isMin = (scrollbar->sliderValue <= scrollbar->minimum); // first check if the scrollbar is at min or max value
        const bool isMax = (scrollbar->sliderValue >= scrollbar->maximum);
		const bool isStart = scrollbar->upsideDown ? isMax : isMin;
        const bool isEnd   = scrollbar->upsideDown ? isMin : isMax;
		const bool disabled = ((control == CE_ScrollBarSubLine) && isStart) || ((control == CE_ScrollBarAddLine) && isEnd);

		// Palette used for scrollbar
		QPalette pal = scrollbar->palette;
		if (disabled)
			pal.setCurrentColorGroup(QPalette::Disabled);

		// state flags
		QStyle::State state = scrollbar->state;
		if (disabled && (scrollbar->state & State_Enabled)) {
			state &= ~State_Enabled;
			state &= ~State_Sunken;
			state &= ~State_MouseOver;
			state |= State_Raised;
		} else if (!(state & State_Sunken))
			state |= State_Raised;
		
		// Draw button background
		QStyleOptionButton btn;
		btn.rect = scrollbar->rect;
		btn.palette = pal;
		btn.state = state;
	    proxy()->drawPrimitive(PE_PanelButtonBevel, &btn, p, widget);

		PrimitiveElement pe;
		if ((control == CE_ScrollBarAddLine) && (opt->state & State_Horizontal))
			pe = PE_IndicatorArrowRight;
		else if (control == CE_ScrollBarAddLine)
			pe = PE_IndicatorArrowDown;
		else if (opt->state & State_Horizontal)
			pe = PE_IndicatorArrowLeft;
		else
			pe = PE_IndicatorArrowUp;

		// Draw arrow
		QStyleOption arrow;
		arrow.palette = pal;
		arrow.rect = scrollbar->rect.adjusted(3,3,-3,-3);
		arrow.state = state;
	    proxy()->drawPrimitive(pe, &arrow, p, widget);
	  
		break;
	}

	case CE_ScrollBarSubPage:
	case CE_ScrollBarAddPage: {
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
					   (opt->state & State_MouseOver) ? &opt->palette.midlight() : &opt->palette.button(), true, true);

		if (opt->state & State_Horizontal && opt->rect.width() < 31)
			break;
		if (!(opt->state & State_Horizontal) && opt->rect.height() < 31)
			break;

		p->save();
	    const QRect r = scalePainter(p, opt->rect);
		int x1, y1;

		// Scrollbar diagonal handle
		p->setPen(cdata->btnShades[5]);
		if (opt->state & State_Horizontal) {
			x1 = (r.left() + r.right()) / 2 - 8;
			y1 = ((r.top() + r.bottom()) - 6) / 2;
			p->drawLine(x1 + 5, y1, x1, y1 + 5);
			p->drawLine(x1 + 5 + 5, y1,	x1 + 5, y1 + 5);
			p->drawLine(x1 + 5 + 5*2, y1, x1 + 5*2, y1 + 5);
		} else {
			x1 = ((r.left() + r.right()) - 6) / 2;
			y1 = (r.top() + r.bottom()) / 2 - 8;
			p->drawLine(x1 + 5, y1,	x1, y1 + 5);
			p->drawLine(x1 + 5, y1 + 5,	x1, y1 + 5 + 5);
			p->drawLine(x1 + 5, y1 + 5*2, x1, y1 + 5 + 5*2);
		}

		p->setPen(Qt::white);
		if (opt->state & State_Horizontal) {
			x1 = (r.left() + r.right()) / 2 - 8;
			y1 = ((r.top() + r.bottom()) - 6) / 2;
			p->drawLine(x1 + 5, y1+1, x1 + 1, y1 + 5);
			p->drawLine(x1 + 5 + 5, y1 + 1,	x1 + 1 + 5, y1 + 5);
			p->drawLine(x1 + 5 + 5*2, y1 + 1, x1 + 1 + 5*2, y1 + 5);
		} else {
			x1 = ((r.left() + r.right()) - 6) / 2;
			y1 = (r.top() + r.bottom()) / 2 - 8;
			p->drawLine(x1 + 5, y1 + 1,	x1 + 1, y1 + 5);
			p->drawLine(x1 + 5, y1 + 1 + 5,	x1 + 1, y1 + 5 + 5);
			p->drawLine(x1 + 5, y1 + 1 + 5*2, x1 + 1, y1 + 5 + 5*2);
		}

		p->restore();		
		break;
	}
		
	// BUTTON LABELS (adopted from QCommonStyle)
	// -------------------------------------------------------------------
	case CE_PushButtonLabel: {
		const QStyleOptionButton *button = qstyleoption_cast<const QStyleOptionButton *>(opt);
		if (!button)
			break;
		
		QRect textRect = button->rect;
		int tf = Qt::AlignVCenter | Qt::TextShowMnemonic;
		if (!proxy()->styleHint(SH_UnderlineShortcut, button, widget))
			tf |= Qt::TextHideMnemonic;

		if (button->features & QStyleOptionButton::HasMenu) {
			const int indicatorSize = proxy()->pixelMetric(PM_MenuButtonIndicator, button, widget);
			if (button->direction == Qt::LeftToRight)
				textRect.adjust(0, 0, -indicatorSize, 0);
			else
				textRect.adjust(indicatorSize, 0, 0, 0);
		}

		if (!button->icon.isNull()) {
			const QIcon::State state = (button->state & State_On) ? QIcon::On : QIcon::Off;
			const QPixmap pixmap = iconPixmap(button->icon, button->iconSize,
											  state, opt, p, widget);
			
			const int pixmapWidth = pixmap.width() / pixmap.devicePixelRatio();
			const int pixmapHeight = pixmap.height() / pixmap.devicePixelRatio();
			const int iconSpacing = 4;//### 4 is currently hardcoded in QPushButton::sizeHint()
			
			int labelWidth = pixmapWidth;
			const int labelHeight = pixmapHeight;			
			if (!button->text.isEmpty()) {
				const int textWidth = button->fontMetrics.boundingRect(opt->rect, tf, button->text).width();
				labelWidth += (textWidth + iconSpacing);
			}

			QRect iconRect = QRect(textRect.x() + (textRect.width() - labelWidth) / 2,
								   textRect.y() + (textRect.height() - labelHeight) / 2,
								   pixmapWidth, pixmapHeight);

			iconRect = visualRect(button->direction, textRect, iconRect);

			if (button->direction == Qt::RightToLeft)
				textRect.setRight(iconRect.left() - iconSpacing / 2);
			else
				textRect.setLeft(iconRect.left() + iconRect.width() + iconSpacing / 2);

			// qt_format_text reverses again when  painter->layoutDirection is also RightToLeft
			if (p->layoutDirection() == button->direction)
				tf |= Qt::AlignLeft;
			else
				tf |= Qt::AlignRight;

			if (button->state & (State_On | State_Sunken))
				iconRect.translate(proxy()->pixelMetric(PM_ButtonShiftHorizontal, opt, widget),
								   proxy()->pixelMetric(PM_ButtonShiftVertical, opt, widget));

			proxy()->drawItemPixmap(p, iconRect, Qt::AlignCenter, pixmap);			
		} else {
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
		int shiftX = 0;
		int shiftY = 0;
		if (toolbutton->state & (State_Sunken | State_On)) {
			shiftX = proxy()->pixelMetric(PM_ButtonShiftHorizontal, toolbutton, widget);
			shiftY = proxy()->pixelMetric(PM_ButtonShiftVertical, toolbutton, widget);
		}

		const bool hasArrow = toolbutton->features & QStyleOptionToolButton::Arrow;
		if (((!hasArrow && toolbutton->icon.isNull()) && !toolbutton->text.isEmpty())
			|| toolbutton->toolButtonStyle == Qt::ToolButtonTextOnly) {
			int alignment = Qt::AlignCenter | Qt::TextShowMnemonic;
			if (!proxy()->styleHint(SH_UnderlineShortcut, opt, widget))
				alignment |= Qt::TextHideMnemonic;
			p->setFont(toolbutton->font);
			rect.translate(shiftX, shiftY);
			proxy()->drawItemText(p, rect, alignment, toolbutton->palette,
								  opt->state & State_Enabled, toolbutton->text,
								  QPalette::ButtonText);
		} else {
			auto drawToolArrow = [this, toolbutton, p, widget](const QRect &rect) {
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
				arrowOpt.rect = rect;
				proxy()->drawPrimitive(pe, &arrowOpt, p, widget);				
			};
			
			QPixmap pm;
			QSize pmSize = toolbutton->iconSize;
			if (!toolbutton->icon.isNull()) {
				QIcon::State state = toolbutton->state & State_On ? QIcon::On : QIcon::Off;

				pm = iconPixmap(toolbutton->icon, toolbutton->rect.size().boundedTo(toolbutton->iconSize),
								state, opt, p, widget);
				pmSize = pm.size() / pm.devicePixelRatio();
			}

			if (toolbutton->toolButtonStyle != Qt::ToolButtonIconOnly) {
				p->setFont(toolbutton->font);
				QRect pr = rect,
                    tr = rect;
				int alignment = Qt::TextShowMnemonic;
				if (!proxy()->styleHint(SH_UnderlineShortcut, opt, widget))
					alignment |= Qt::TextHideMnemonic;

				if (toolbutton->toolButtonStyle == Qt::ToolButtonTextUnderIcon) {
					pr.setHeight(pmSize.height() + 4); //### 4 is currently hardcoded in QToolButton::sizeHint()
					tr.adjust(0, pr.height() - 1, 0, -1);
					pr.translate(shiftX, shiftY);
					if (!hasArrow) {
					    proxy()->drawItemPixmap(p, pr, Qt::AlignCenter, pm);
					} else {
						drawToolArrow(pr);
					}
					alignment |= Qt::AlignCenter;					
				} else {
					pr.setWidth(pmSize.width() + 4); //### 4 is currently hardcoded in QToolButton::sizeHint()
					tr.adjust(pr.width(), 0, 0, 0);
					pr.translate(shiftX, shiftY);
					if (!hasArrow) {
						proxy()->drawItemPixmap(p, QStyle::visualRect(opt->direction, rect, pr), Qt::AlignCenter, pm);
					} else {
						drawToolArrow(pr);
					}
					alignment |= Qt::AlignLeft | Qt::AlignVCenter;
				}
				tr.translate(shiftX, shiftY);
				proxy()->drawItemText(p, QStyle::visualRect(opt->direction, rect, tr), alignment, toolbutton->palette,
									  toolbutton->state & State_Enabled, toolbutton->text,
									  QPalette::ButtonText);
			} else {
				rect.translate(shiftX, shiftY);
				if (hasArrow) {
					drawToolArrow(rect);
				} else {
				    proxy()->drawItemPixmap(p, rect, Qt::AlignCenter, pm);
				}
			}
		}
		
		break;
	}

	// TABBAR TABS
	// -------------------------------------------------------------------
	case CE_TabBarTabShape: {
		const QStyleOptionTab *tb = qstyleoption_cast<const QStyleOptionTab *>(opt);
		if (!tb)
			break;
		const QTabBar::Shape tbs = tb->shape;
		const bool selected = tb->state & State_Selected;
		const bool first = tb->position == QStyleOptionTab::Beginning || tb->position == QStyleOptionTab::OnlyOneTab;
		const bool last = tb->position == QStyleOptionTab::End || tb->position == QStyleOptionTab::OnlyOneTab;
		const int baseOverlap = proxy()->pixelMetric(PM_TabBarBaseOverlap);
		QRect tr, fr;	

		p->save();
		
		switch (tbs) {
		case QTabBar::RoundedNorth:
		case QTabBar::TriangularNorth: {
			// Rect calculations
			tr = scalePainter(p, tb->rect.adjusted( (selected && !first) ? -1 : 0, !selected ? 1 : 0, !last ? 1 : 0, 0));
			
			// Tab border
			p->setPen(cdata->bgShades[6]);
			p->drawLine(tr.left(), tr.top(), tr.right(), tr.top()); // top
			p->drawLine(tr.left(), tr.top(), tr.left(), tr.bottom() - baseOverlap); // left
			p->drawLine(tr.right(), tr.top(), tr.right(), tr.bottom() - baseOverlap); // right

			// Inner shading
			p->setPen(Qt::white);
			p->drawLine(tr.left() + 1, tr.top() + 1, tr.right() - 1, tr.top() + 1); // top
			if (selected || first)
				p->drawLine(tr.left() + 1, tr.top() + 1, tr.left() + 1, tr.bottom() - (selected ? 0 : baseOverlap)); // left
			p->setPen(cdata->bgShades[2]);
			p->drawLine(tr.right() - 1, tr.top() + 1, tr.right() -1, tr.bottom() - (selected ? 0 : baseOverlap)); // right

			// Fill rectangle
			fr = tr.adjusted((selected || first) ? 2 : 1, 2, -2, selected ? 0 : -2);
			
			break;
		}

		case QTabBar::RoundedSouth:
		case QTabBar::TriangularSouth: {
			// Rect calculations
			tr = scalePainter(p, tb->rect.adjusted( (selected && !first) ? -1 : 0, 0, !last ? 1 : 0, !selected ? -1 : 0));
			
			// Tab border
			p->setPen(cdata->bgShades[6]);
		    p->drawLine(tr.left(), tr.bottom(), tr.right(), tr.bottom()); // bottom
			p->drawLine(tr.left(), tr.top() + baseOverlap, tr.left(), tr.bottom()); // left
			p->drawLine(tr.right(), tr.top() + baseOverlap, tr.right(), tr.bottom()); // right

			// Inner shading
			p->setPen(cdata->bgShades[2]);
			p->drawLine(tr.left() + 1, tr.bottom() - 1, tr.right() - 1, tr.bottom() - 1); // bottom
			p->drawLine(tr.right() - 1, tr.top() + (selected ? 0 : baseOverlap), tr.right() - 1, tr.bottom() - 1); // right
			if (selected || first) {
				p->setPen(Qt::white);
				p->drawLine(tr.left() + 1, tr.top() + (selected ? 0 : baseOverlap), tr.left() + 1, tr.bottom() - 1); // left
			}

			// Fill rectangle
			fr = tr.adjusted((selected || first) ? 2 : 1, selected ? 0 : 2, -2, -2);
			
			break;
		}

		case QTabBar::RoundedWest:
		case QTabBar::TriangularWest: {
			// Rect calculations
			tr = scalePainter(p, tb->rect.adjusted(!selected ? 1 : 0, (selected && !first) ? -1 : 0, 0, !last ? 1 : 0));
			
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
			fr = tr.adjusted(2, (selected || first) ? 2 : 1, selected ? 0 : -2, -2);
			
			break;
		}

		case QTabBar::RoundedEast:
		case QTabBar::TriangularEast: {
			// Rect calculations
			tr = scalePainter(p, tb->rect.adjusted(0, (selected && !first) ? -1 : 0, !selected ? -1 : 0, !last ? 1 : 0));
			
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
			fr = tr.adjusted(selected ? 0 : 2, (selected || first) ? 2 : 1, -2, -2);
			
			break;
		}			
		}

		// Apply the fill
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
		if (!proxy()->styleHint(SH_UnderlineShortcut, opt, widget))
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
		tabLayout(tab, widget, &tr, &iconRect);
		tr = proxy()->subElementRect(SE_TabBarTabText, opt, widget); //we compute tr twice because the style may override subElementRect

		if (!tab->icon.isNull()) {
			const QIcon::State state = (tab->state & State_Selected) ? QIcon::On : QIcon::Off;
			const QPixmap pixmap = iconPixmap(tab->icon, tab->iconSize,
											  state, opt, p, widget);
			proxy()->drawItemPixmap(p, iconRect, Qt::AlignCenter, pixmap);
		}

		proxy()->drawItemText(p, tr, alignment, tab->palette, tab->state & State_Enabled, tab->text,
							  widget ? widget->foregroundRole() : QPalette::ButtonText);
		if (verticalTabs)
			p->restore();

		if (tab->state & State_HasFocus) {
			const int OFFSET = 1 + pixelMetric(PM_DefaultFrameWidth);

			int x1, x2;
			x1 = tab->rect.left();
			x2 = tab->rect.right() - 1;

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
		QRect fr = r.adjusted(2, 2, -2, 0);
		p->fillRect(fr, selected ? opt->palette.window() : opt->palette.mid());
		p->restore();
		
		break;
	}

	case CE_ToolBoxTabLabel: {
		const QStyleOptionToolBox *tb = qstyleoption_cast<const QStyleOptionToolBox *>(opt);
		if (!tb)
			break;

		const int iconExtent = proxy()->pixelMetric(QStyle::PM_SmallIconSize, tb, widget);
		const QPixmap pm = iconPixmap(tb->icon, QSize(iconExtent, iconExtent),
									  QIcon::Off, opt, p, widget);

		const QRect cr = proxy()->subElementRect(QStyle::SE_ToolBoxTabContents, tb, widget);
		QRect tr, ir;
		int ih = 0;
		if (pm.isNull()) {
			tr = cr;
			tr.adjust(4, 0, -8, 0);
		} else {
			int iw = pm.width() / pm.devicePixelRatio() + 4;
			ih = pm.height()/ pm.devicePixelRatio();
			ir = QRect(cr.left() + 4, cr.top(), iw + 2, ih);
			tr = QRect(ir.right(), cr.top(), cr.width() - ir.right() - 4, cr.height());
		}

		const QString txt = tb->fontMetrics.elidedText(tb->text, Qt::ElideRight, tr.width());
		
		if (ih)
			p->drawPixmap(ir.left(), (tb->rect.height() - ih) / 2, pm);

		int alignment = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic;
		if (!proxy()->styleHint(QStyle::SH_UnderlineShortcut, tb, widget))
			alignment |= Qt::TextHideMnemonic;
		proxy()->drawItemText(p, tr, alignment, tb->palette, tb->state & State_Enabled, txt, QPalette::ButtonText);

		if (!txt.isEmpty() && opt->state & State_HasFocus) {
			QStyleOptionFocusRect opt;
			opt.rect = tr;
			opt.palette = tb->palette;
			opt.state = QStyle::State_None;
			proxy()->drawPrimitive(QStyle::PE_FrameFocusRect, &opt, p, widget);
		}
		break;		
	}

	// MENU/MENUBAR ITEMS
	// -------------------------------------------------------------------
	case CE_MenuItem: {
		const QStyleOptionMenuItem *menuitem = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
		if (!menuitem)
			break;

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
		const int tab = menuitem->reservedShortcutWidth;
#else
		const int tab = menuitem->tabWidth;
#endif
		const int checkcol = qMax<int>(menuitem->maxIconWidth, 22);
		const int iconExtent = proxy()->pixelMetric(PM_SmallIconSize, opt, widget);
		
		const bool enabled = menuitem->state & State_Enabled;
		const bool checked = menuitem->checkType != QStyleOptionMenuItem::NotCheckable
			? menuitem->checked : false;
		const bool active = menuitem->state & State_Selected;
	    const bool reverse = menuitem->direction == Qt::RightToLeft;

		// Separator
		if ( menuitem->menuItemType == QStyleOptionMenuItem::Separator ) {
			p->fillRect(menuitem->rect, menuitem->palette.window());

			p->save();
		    const QRect r = scalePainter(p, opt->rect);
			
			p->setPen(cdata->bgShades[2]);
			p->drawLine(r.left() + 6, r.top() + 4, r.right() - 6, r.top() + 4);
			p->setPen(Qt::white);
			p->drawLine(r.left() + 6,  r.top() + 5, r.right() - 6, r.top() + 5);

			p->restore();
			break;
		}

		// Menu background
		if (enabled && active) {
			QStyleOption gradient(*menuitem);
			gradient.state |= State_Horizontal;
			drawGradientBox(p, &gradient, cdata, 0.9, 1.2);
		} else 
			p->fillRect(opt->rect, opt->palette.button());

		// compute rects
		int x,y,w,h;
		menuitem->rect.getRect(&x,&y,&w,&h);
		// NB: the space for the check mark and arrow indicator are *always* reserved
	    const int crPadding = qBound(0, menuitem->rect.height() / 2, 2); // Vertical padding for check mark
		QRect cr(x + MENU_XTHICKNESS, y+crPadding, checkcol, h - crPadding*2); // Check mark rect
		QRect sr(x + w - MENU_XTHICKNESS - MENU_ARROW_WIDTH, y + (h - MENU_ARROW_HEIGHT)/2, MENU_ARROW_WIDTH, MENU_ARROW_HEIGHT); // arrow indicator rect		
		QRect tr(sr.left() - MENU_HMARGIN - tab, y, tab, h); // tab/accelerator rect
		QRect ir(cr.right() + MENU_HMARGIN, y, tr.left() - cr.right() - 2*MENU_HMARGIN, h); // main text rect
		if ( reverse ) {
			cr = visualRect( menuitem->direction, menuitem->rect, cr );
			sr = visualRect( menuitem->direction, menuitem->rect, sr );
			tr = visualRect( menuitem->direction, menuitem->rect, tr );
			ir = visualRect( menuitem->direction, menuitem->rect, tr );
		}
		
		// If the menu item has an icon and is checkable, draw a sunken shaded rect around the icon if checked
		// If the menu item does not have an icon and is checkable, draw a standard checkmark
		if (!menuitem->icon.isNull()) {
			if (checked) { // Draw the sunken background
				drawLightBevel(p, cr, menuitem->palette, true,
							   proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget),
							   active ? &menuitem->palette.midlight() : &menuitem->palette.mid(),
							   true, true);
			}

			const QIcon::State state = checked ? QIcon::On : QIcon::Off;
			const QPixmap pixmap = iconPixmap(menuitem->icon, QSize(iconExtent, iconExtent),
											  state, opt, p, widget);
			proxy()->drawItemPixmap(p, cr, Qt::AlignCenter, pixmap);
		} else if (checked) {
			QStyleOption check(*menuitem);
			check.rect = cr;
			proxy()->drawPrimitive(PE_IndicatorMenuCheckMark, &check, p, widget);
		}

		// Draw the text
		QStringView s(menuitem->text);
		if (!s.isEmpty()) {
			// Set up text
			qsizetype t = s.indexOf(u'\t');
			int tf = Qt::AlignVCenter | Qt::TextShowMnemonic | Qt::TextDontClip | Qt::TextSingleLine;
			if (!proxy()->styleHint(SH_UnderlineShortcut, menuitem, widget))
				tf |= Qt::TextHideMnemonic;
			QPalette::ColorRole textRole = active ? QPalette::HighlightedText : QPalette::ButtonText;

			// draw accelerator/tab-text
			if (t >= 0) {
				const QString textToDraw = s.mid(t + 1).toString();
				const int alignFlag = tf | ( reverse ? Qt::AlignLeft : Qt::AlignRight );
				proxy()->drawItemText(p, tr, alignFlag, menuitem->palette, enabled,
									  textToDraw, textRole);
			}

			// Draw main item text
			const QString textToDraw = s.left(t).toString();
			const int alignFlag = tf | ( reverse ? Qt::AlignRight : Qt::AlignLeft );
			proxy()->drawItemText(p, ir, alignFlag, menuitem->palette, enabled,
								  textToDraw, textRole);
		}

		if (menuitem->menuItemType == QStyleOptionMenuItem::SubMenu) {
			QStyleOption arrow(*menuitem);
			arrow.rect = sr;
			proxy()->drawPrimitive((reverse ? PE_IndicatorArrowLeft : PE_IndicatorArrowRight), &arrow, p, widget);
		}

		break;
	}

	case CE_MenuBarEmptyArea: {
		p->fillRect(opt->rect, opt->palette.button());
		break;
	}

	case CE_MenuBarItem: {
		const QStyleOptionMenuItem *menuitem = qstyleoption_cast<const QStyleOptionMenuItem *>(opt);
		if (!menuitem)
			break;

		// Menu item background
		if ((opt->state & State_Enabled) && (opt->state & State_Sunken)) {
			QStyleOption gradient(*menuitem);
			gradient.state |= State_Horizontal;
			drawGradientBox(p, &gradient, cdata, 0.9, 1.2);
		} else
			p->fillRect(menuitem->rect, menuitem->palette.button());

		// Draw the text
		int tf = Qt::AlignCenter | Qt::TextShowMnemonic | Qt::TextDontClip | Qt::TextSingleLine;
		if (!proxy()->styleHint(SH_UnderlineShortcut, menuitem, widget))
			tf |= Qt::TextHideMnemonic;
		
		proxy()->drawItemText(p, menuitem->rect, tf, menuitem->palette, menuitem->state & State_Enabled,
							  menuitem->text, (menuitem->state & State_Sunken) ? QPalette::HighlightedText : QPalette::ButtonText);
		
		break;
	}

	// PROGRESS BAR
	// -------------------------------------------------------------------
	case CE_ProgressBarGroove: {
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
		if (!bar)
			break;		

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
			int start, length, remains;
			length = qBound(1, (horizontal ? w : h) / 2, 25);
			remains = qMax((horizontal ? w : h) - length, 1);
			start = bar->progress % (remains * 2);
			if (start > remains)
				start = 2 * remains - start;

			if (horizontal)
				progressBar = visualRect( bar->direction, bar->rect,
										  QRect(x + start, y, length, h) );
			else
				progressBar.setRect(x, y + start, w, length);
				
		} else {
			const int progress = qMax(bar->progress, bar->minimum);
			const int totalSteps = qMax(Q_INT64_C(1), qint64(bar->maximum) - bar->minimum);
            const int progressSteps = qint64(progress) - bar->minimum;
            const int length = progressSteps * (horizontal ? w : h) / totalSteps;

			if (horizontal)
				progressBar = visualRect( bar->direction, bar->rect,
										  QRect(x, y, length, h) );
			else
				progressBar.setRect(x,y,w,length);
			
		}

		// Invert the progress bar if needed
		if (inverted) {
			if (horizontal)
				progressBar.moveLeft(x + (w - (progressBar.x() - x) - progressBar.width()));
			else
				progressBar.moveTop(y + (h - (progressBar.y() - y) - progressBar.height()));
		}

		// Draw the progress bar
		QStyleOption gradient(*bar);
		gradient.rect = progressBar;
		drawGradientBox(p, &gradient, cdata, 0.92, 1.66);
		
		break;
	}

	case CE_ProgressBarLabel: {
		const QStyleOptionProgressBar *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(opt);
		if (!bar)
			break;

		const QRect &rect = bar->rect;
		QRect leftRect = rect;
		QRect rightRect = rect;
		const QColor textColor = bar->palette.text().color();
		const QColor highlightedTextColor = bar->palette.highlightedText().color();

		const bool vertical = !(bar->state & QStyle::State_Horizontal);
		const bool inverted = bar->invertedAppearance;
		const bool reverse = (bar->direction == Qt::RightToLeft) ^ inverted;
		const int totalSteps = qMax(Q_INT64_C(1), qint64(bar->maximum) - bar->minimum);
		const int progressSteps = qint64(bar->progress) - bar->minimum;
		const int progressIndicatorPos = progressSteps * (vertical ? rect.height() : rect.width()) / totalSteps;

		if (vertical) {
			if (progressIndicatorPos >= 0 && progressIndicatorPos <= rect.height()) {
				if (inverted) {
					leftRect.setHeight(progressIndicatorPos);
					rightRect.setY(progressIndicatorPos);
				} else {
					leftRect.setHeight(rect.height() - progressIndicatorPos);
					rightRect.setY(rect.height() - progressIndicatorPos);
				}
			}
		} else {
			if (progressIndicatorPos >= 0 && progressIndicatorPos <= rect.width()) {
				if (reverse) {
					leftRect.setWidth(rect.width() - progressIndicatorPos);
					rightRect.setX(rect.width() - progressIndicatorPos);
				} else {
					leftRect.setWidth(progressIndicatorPos);
					rightRect.setX(progressIndicatorPos);
				}
			}
		}

		const auto firstIsHighlightedColor = (vertical && !inverted) || (!vertical && reverse);
		p->setClipRect(rightRect);
		p->setPen(firstIsHighlightedColor ? highlightedTextColor : textColor);
		p->drawText(rect, bar->text, QTextOption(Qt::AlignAbsolute | Qt::AlignHCenter | Qt::AlignVCenter));
		p->setPen(firstIsHighlightedColor ? textColor : highlightedTextColor);
		p->setClipRect(leftRect);
		p->drawText(rect, bar->text, QTextOption(Qt::AlignAbsolute | Qt::AlignHCenter | Qt::AlignVCenter));

		break;
	}

	// RESIZE GRIP (adopted from Bluecurve GTK+2.0 theme engine)
	// -------------------------------------------------------------------	
	case CE_SizeGrip: {
		const QStyleOptionSizeGrip *grip = qstyleoption_cast<const QStyleOptionSizeGrip *>(opt);
		if (!grip)
			break;

		p->save();
	    const QRect r = scalePainter(p, opt->rect);

		int x = r.x();
		int y = r.y();
		int width = r.width();
		int height = r.height();

		switch (grip->corner) {
		case Qt::TopLeftCorner: {
			x += 2;
			y += 2;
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
			y += 2;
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
			x += 2;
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
			
		default: { // should never reach this point...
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

	switch (element) {
	case SE_CheckBoxIndicator:
	case SE_RadioButtonIndicator: {
		r.translate(2,0);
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
	const BluecurveColorData *cdata = lookupData(opt->palette);
	
	switch (control) {
	// COMBOBOX
	// -------------------------------------------------------------------
	case CC_ComboBox: {
		const QStyleOptionComboBox *combobox = qstyleoption_cast<const QStyleOptionComboBox *>(opt);
		if (!combobox)
			break;

		QRect frame, arrow;
		frame = proxy()->subControlRect(CC_ComboBox, opt, SC_ComboBoxFrame, widget);
		arrow = proxy()->subControlRect(CC_ComboBox, opt, SC_ComboBoxArrow, widget);

		// We make two entirely separate branches for editable/non-editable comboboxes.
		// This is because the drawing behaviour is entirely different!
		if (combobox->editable) {
			// Text entry frame
			if (combobox->subControls & SC_ComboBoxFrame) {
				QStyleOptionFrame lineedit;
				lineedit.QStyleOption::operator=(*combobox);
				lineedit.rect = frame;
				lineedit.lineWidth = combobox->frame ? proxy()->pixelMetric(PM_DefaultFrameWidth, combobox, widget) : 0;
				proxy()->drawPrimitive(PE_PanelLineEdit, &lineedit, p, widget);
			}

			// Arrow
			if (combobox->subControls & SC_ComboBoxArrow) {
				// First we draw a button for the arrow!
				QStyleOptionButton button;
				button.QStyleOption::operator=(*combobox);
				button.rect = arrow;
				if (!(combobox->activeSubControls & SC_ComboBoxArrow))
					button.state &= ~(State_Sunken | State_On | State_MouseOver);
				proxy()->drawPrimitive(PE_PanelButtonBevel, &button, p, widget);

				// Now draw the indicator arrow itself!
				QStyleOption arrowOpt(button);
				arrowOpt.state &= ~State_Selected;
				arrowOpt.rect = arrow.adjusted(6,6,-6,-6);
				proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrowOpt, p);
			}

		} else {
			// Combobox frame (same as standard button)
			if (combobox->frame && (combobox->subControls & SC_ComboBoxFrame)) {
				QStyleOptionButton button;
				button.QStyleOption::operator=(*combobox);
				button.rect = frame;
				proxy()->drawPrimitive(PE_PanelButtonBevel, &button, p, widget);
			}

			// Combobox arrow
			if (combobox->subControls & SC_ComboBoxArrow) {
				// Indicator arrow
				QStyleOption arrowOpt(*combobox);
				arrowOpt.state &= ~State_Selected;
				arrowOpt.rect = QRect(0,0,9,8);
				arrowOpt.rect.moveCenter(arrow.center());
				arrowOpt.rect.translate(0,-2);
				proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrowOpt, p);

				// Shadow underneath the arrow
				p->fillRect(arrowOpt.rect.x() + 2,
							arrowOpt.rect.bottom() + 1,
							5, 2, cdata->btnShades[3]);
			}

			// Separator
			if (combobox->frame &&
				(combobox->subControls & SC_ComboBoxEditField) &&
				(combobox->subControls & SC_ComboBoxArrow)) {
				const bool reverse = (combobox->direction == Qt::RightToLeft);
				const bool sunken = (combobox->state & (State_On | State_Sunken));

				p->save();
				const QRect r = scalePainter(p, QRect(arrow.left(), combobox->rect.top(),
													  arrow.width(), combobox->rect.height()));

				if (reverse) {
					p->setPen(sunken ? Qt::white : cdata->btnShades[2]);
					p->drawLine(r.right() + 1, r.top() + 1 + (sunken ? 0 : 1), r.right() + 1, r.bottom() - 1);
					p->setPen(cdata->btnShades[3]);
					p->drawLine(r.right() + 2, r.top() + 1, r.right() + 2, r.bottom() - 1);
				} else {
					p->setPen(sunken ? cdata->btnShades[2] : Qt::white);
					p->drawLine(r.left() - 1, r.top() + 1, r.left() - 1, r.bottom() - 1 - (sunken ? 1 : 0));
					p->setPen(cdata->btnShades[3]);
					p->drawLine(r.left() - 2, r.top() + 1, r.left() - 2, r.bottom() - 1);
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
			lineedit.lineWidth = spinbox->frame ? fw : 0;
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
			spinBtn.rect.adjust(1, 1, -1, -1);
			PrimitiveElement pe = (spinbox->buttonSymbols == QAbstractSpinBox::PlusMinus ? (sc == SC_SpinBoxUp ? PE_IndicatorSpinPlus : PE_IndicatorSpinMinus)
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

		// Groove
		if (slider->subControls & SC_SliderGroove) {
			p->save();
			const QRect groove =
			    scalePainter(p, proxy()->subControlRect(CC_Slider, slider, SC_SliderGroove, widget));

			p->setPen(cdata->bgShades[5]);
			p->setBrush(cdata->bgShades[3]);
			p->drawRect(groove.adjusted(0,0,-1,-1));				
			p->setPen(cdata->bgShades[4]);
			p->drawLine(groove.left()+1, groove.top()+1,
						groove.left()+1, groove.bottom()-1);
			p->drawLine(groove.left()+1, groove.top()+1,
						groove.right()-1, groove.top()+1);
			
			p->restore();
		}

		// Handle
		if (slider->subControls & SC_SliderHandle) {
			p->save();
			const QRect handle = scalePainter(p, proxy()->subControlRect(CC_Slider, slider, SC_SliderHandle, widget));
			const bool enabled = slider->state & State_Enabled;
			const bool hovered = enabled && (slider->activeSubControls & SC_SliderHandle);

			// Background area (draw it underneath the white bevel border to ensure no gaps appear in QtQuick
			p->fillRect(handle.adjusted(1,1,-1,-1),
						opt->palette.brush(hovered ? QPalette::Midlight : QPalette::Button));

			// Handle border
			p->setPen(cdata->btnShades[6]);
			p->drawLine(handle.x() + 2, handle.y(),
						handle.right() - 2, handle.y());
			p->drawLine(handle.x(), handle.y() + 2,
						handle.x(), handle.bottom() - 2);
			p->drawLine(handle.right(), handle.y() + 2,
						handle.right(), handle.bottom() - 2);
			p->drawLine(handle.x() + 2, handle.bottom(),
						handle.right() - 2, handle.bottom());
			p->drawPoint(handle.x() + 1, handle.y() + 1);
			p->drawPoint(handle.right() - 1, handle.y() + 1);
			p->drawPoint(handle.right() - 1, handle.bottom() - 1);
			p->drawPoint (handle.x() + 1, handle.bottom() - 1);
			  
			// Handle bevel
			p->setPen(cdata->btnShades[2]);
			p->drawLine(handle.x() + 2, handle.bottom() - 1,
						handle.right() - 2, handle.bottom() - 1);
			p->drawLine(handle.right() - 1, handle.top() + 2,
						handle.right() - 1, handle.bottom() - 2);
			p->drawPoint (handle.x() + 1, handle.y());
			p->drawPoint (handle.right() - 1, handle.y());
			p->drawPoint (handle.x(), handle.y() + 1);
			p->drawPoint (handle.right(), handle.y() + 1);
			p->drawPoint (handle.x(), handle.bottom() - 1);
			p->drawPoint (handle.right(), handle.bottom() - 1);
			p->drawPoint (handle.x() + 1, handle.bottom() );
			p->drawPoint (handle.right() - 1, handle.bottom());			  
			p->setPen(Qt::white);
			p->drawLine (handle.x() + 2, handle.y() + 1,
						 handle.right() - 2, handle.y() + 1);
			p->drawLine (handle.x() + 1, handle.y() + 2,
						 handle.x() + 1, handle.bottom() - 2);

			// Stipple
			if (slider->orientation == Qt::Horizontal) {
				const int x1 = handle.x() + handle.width() / 2 - 5;
				const int y1 = handle.y() + (handle.height() - 7) / 2;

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
			} else {
				const int x1 = handle.x() + (handle.width() - 7) / 2;
				const int y1 = handle.y() + handle.height() / 2 - 5;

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
		if (opt->subControls & SC_SliderTickmarks) {
			QStyleOptionSlider copy(*slider);
			copy.subControls = SC_SliderTickmarks;
			QCommonStyle::drawComplexControl(CC_Slider, &copy, p, widget);
		}

		// Focus rect
		if (opt->state & State_HasFocus) {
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

		const int fw = proxy()->pixelMetric(PM_DefaultFrameWidth, opt, widget);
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


		// Main toolbutton
		if (toolbutton->subControls & SC_ToolButton) {
		    QStyleOptionButton button;
			button.QStyleOption::operator=(*toolbutton);
			button.rect = proxy()->subControlRect(CC_ToolButton, toolbutton, SC_ToolButton, widget);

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
				proxy()->drawPrimitive(PE_IndicatorArrowDown, &arrow, p, widget);
			}
		}

		// Menu button
		if (hasMenuButton) {
		    QStyleOptionButton button;
			button.QStyleOption::operator=(*toolbutton);
			button.rect = proxy()->subControlRect(CC_ToolButton, toolbutton, SC_ToolButtonMenu, widget);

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
			const int margin = (bm/2) + fw + 2;
			QStyleOption arrow = button;
			arrow.rect.adjust(margin, margin, -margin, -margin);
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
	
	switch (control) {
	// TOOLBUTTON
	// -------------------------------------------------------------------
	case CC_ToolButton: {
		const QStyleOptionToolButton *toolbutton = qstyleoption_cast<const QStyleOptionToolButton *>(opt);
		if (!toolbutton)
			break;

		ret = toolbutton->rect;
		const bool hasMenuButton = toolbutton->features & QStyleOptionToolButton::MenuButtonPopup;
		const int menuButtonWidth = qMin(MENU_BUTTON_WIDTH, ret.width());
		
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
			break;
		}
		ret = visualRect(toolbutton->direction, toolbutton->rect, ret);
		break;
	}
		
	// SCROLLBAR
	// -------------------------------------------------------------------
	case CC_ScrollBar: {
		/* taken from qcommonstyle.cpp */
		if (const QStyleOptionSlider *scrollbar = qstyleoption_cast<const QStyleOptionSlider *>(opt)) {
            const QRect scrollBarRect = scrollbar->rect;
            int sbextent = proxy()->pixelMetric(PM_ScrollBarExtent, scrollbar, widget);
            int maxlen = ((scrollbar->orientation == Qt::Horizontal) ?
                          scrollBarRect.width() : scrollBarRect.height()) - (sbextent * 2) + 2;
            int sliderlen;

            // calculate slider length
            if (scrollbar->maximum != scrollbar->minimum) {
                uint range = scrollbar->maximum - scrollbar->minimum;
                sliderlen = (qint64(scrollbar->pageStep) * maxlen) / (range + scrollbar->pageStep);

                int slidermin = proxy()->pixelMetric(PM_ScrollBarSliderMin, scrollbar, widget);
                if (sliderlen < slidermin || range > INT_MAX / 2)
                    sliderlen = slidermin;
                if (sliderlen > maxlen)
                    sliderlen = maxlen;
            } else {
                sliderlen = maxlen;
            }

            int sliderstart = sbextent - 1 + sliderPositionFromValue(scrollbar->minimum,
                                                                 scrollbar->maximum,
                                                                 scrollbar->sliderPosition,
                                                                 maxlen - sliderlen,
                                                                 scrollbar->upsideDown);

            switch (sc) {
            case SC_ScrollBarSubLine:            // top/left button
                if (scrollbar->orientation == Qt::Horizontal) {
                    int buttonWidth = qMin(scrollBarRect.width() / 2, sbextent);
                    ret.setRect(0, 0, buttonWidth, scrollBarRect.height());
                } else {
                    int buttonHeight = qMin(scrollBarRect.height() / 2, sbextent);
                    ret.setRect(0, 0, scrollBarRect.width(), buttonHeight);
                }
                break;
            case SC_ScrollBarAddLine:            // bottom/right button
                if (scrollbar->orientation == Qt::Horizontal) {
                    int buttonWidth = qMin(scrollBarRect.width()/2, sbextent);
                    ret.setRect(scrollBarRect.width() - buttonWidth, 0, buttonWidth, scrollBarRect.height());
                } else {
                    int buttonHeight = qMin(scrollBarRect.height()/2, sbextent);
                    ret.setRect(0, scrollBarRect.height() - buttonHeight, scrollBarRect.width(), buttonHeight);
                }
                break;
            case SC_ScrollBarSubPage:            // between top/left button and slider
                if (scrollbar->orientation == Qt::Horizontal)
                    ret.setRect(sbextent, 0, sliderstart - sbextent, scrollBarRect.height());
                else
                    ret.setRect(0, sbextent, scrollBarRect.width(), sliderstart - sbextent);
                break;
            case SC_ScrollBarAddPage:            // between bottom/right button and slider
                if (scrollbar->orientation == Qt::Horizontal)
                    ret.setRect(sliderstart + sliderlen, 0,
                                maxlen - sliderstart - sliderlen + sbextent - 2, scrollBarRect.height());
                else
                    ret.setRect(0, sliderstart + sliderlen, scrollBarRect.width(),
                                maxlen - sliderstart - sliderlen + sbextent - 2);
                break;
            case SC_ScrollBarGroove:
                if (scrollbar->orientation == Qt::Horizontal)
                    ret.setRect(sbextent, 0, scrollBarRect.width() - sbextent * 2,
                                scrollBarRect.height());
                else
                    ret.setRect(0, sbextent, scrollBarRect.width(),
                                scrollBarRect.height() - sbextent * 2);
                break;
            case SC_ScrollBarSlider:
                if (scrollbar->orientation == Qt::Horizontal)
                    ret.setRect(sliderstart, 0, sliderlen, scrollBarRect.height());
                else
                    ret.setRect(0, sliderstart, scrollBarRect.width(), sliderlen);
                break;
            default:
                break;
            }
            ret = visualRect(scrollbar->direction, scrollBarRect, ret);
        }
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
		const int arrowSize = qMax(15, combobox->fontMetrics.ascent() + combobox->fontMetrics.descent());
		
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
		if (!spinbox)
			break;

		// Button size
		QSize bs;
		bs.setHeight(spinbox->rect.height()/2 + 1); // We add 1 to account for the overlap
		bs.setWidth( bs.height() + 1);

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
			ret.setRect(x, y + bs.height() - 1, bs.width(), bs.height());
			break;
		}
		case SC_SpinBoxEditField: {
			const int fw = spinbox->frame ? proxy()->pixelMetric(PM_DefaultFrameWidth, spinbox, widget) : 0;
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

		QStyleOptionSlider copy(*slider);
		copy.rect.adjust(2,2,-2,-2); // Apply 2px of padding to the entire region to account for the focus rect
		ret = QCommonStyle::subControlRect(CC_Slider, &copy, sc, widget); // Query the SC rect with modified opt

		// Force the groove to 5px width
		if (sc == SC_SliderGroove) {
			QPoint center = ret.center();
			if (slider->orientation == Qt::Horizontal)
				ret.setHeight(5);
			else
				ret.setWidth(5);
			ret.moveCenter(center);
		}
		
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
		ret = opt ? std::max(12, (opt->rect.height() - 4) / 3) : 12;
		break;

	case PM_ButtonShiftHorizontal:
	case PM_ButtonShiftVertical:
		ret = 0;
		break;

	case PM_ButtonIconSize:
		ret = 20;
		break;

	// CHECKBOXES / RADIO BUTTONS
	// -------------------------------------------------------------------
	case PM_IndicatorWidth:
	case PM_IndicatorHeight:
	case PM_ExclusiveIndicatorWidth:
	case PM_ExclusiveIndicatorHeight:
		ret = 13;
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

	case PM_MenuPanelWidth:
		ret = 2;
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

	// SCROLLBAR
	// ------------------------------------------------------------------------
	case PM_ScrollBarExtent:
		ret = 15;
		break;
		
	case PM_ScrollBarSliderMin:
		ret = 31;
		break;

	// SLIDER
	// ------------------------------------------------------------------------
	case PM_SliderControlThickness: {
	    const QStyleOptionSlider *sl = qstyleoption_cast<const QStyleOptionSlider *>(opt);
		if (!sl)
			break;
		
	    int space = (sl->orientation == Qt::Horizontal) ? sl->rect.height() : sl->rect.width();
	    int ticks = sl->tickPosition;
	    int n = 0;
	    if ( ticks & QSlider::TicksAbove ) n++;
	    if ( ticks & QSlider::TicksBelow ) n++;
	    if ( !n ) {
			ret = space;
			break;
	    }

		int thick = 6;        // Magic constant to get 5 + 16 + 5
		if (ticks != QSlider::TicksBothSides && ticks != QSlider::NoTicks)
			thick += proxy()->pixelMetric(PM_SliderLength, sl, widget) / 4;

		space -= thick;
		if (space > 0)
			thick += (space * 2) / (n + 2);
		ret = thick;
		break;
	}
		
	case PM_SliderLength: {
		ret=31;
		const QStyleOptionSlider *slider = qstyleoption_cast<const QStyleOptionSlider *>(opt);
		if (!slider)
			break;
		
		if (slider->orientation == Qt::Horizontal) {
			if (slider->rect.width()<ret)
				ret = slider->rect.width();
		} else {
			if (slider->rect.height()<ret)
				ret = slider->rect.height();
		}
		break;
	}

	case PM_SliderThickness:
		ret = 19;
		break;

	// GENERAL
	// ------------------------------------------------------------------------
		
	case PM_MaximumDragDistance:
		ret = -1;
		break;

	case PM_ToolBarItemSpacing:
		ret = 0;
		break;

	case PM_ProgressBarChunkWidth:
		ret = 2;
		break;
		
	case PM_HeaderMarkSize:
		ret = 32;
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

	switch (contents) {
	// BUTTONS
	// -------------------------------------------------------------------
	case CT_PushButton: {
		const QStyleOptionButton *button = qstyleoption_cast<const QStyleOptionButton *>(opt);
		if (!button)
			break;

		size = QCommonStyle::sizeFromContents( contents, button, contentsSize, widget );
		if (!button->text.isEmpty()) // We only expand buttons with text, leave icon only buttons as they are
			size = size.expandedTo(QSize(85, 27)); // Minimum button size in GTK+2.0
		
		break;
	}

	case CT_ToolButton: {
		const QStyleOptionToolButton *toolbutton = qstyleoption_cast<const QStyleOptionToolButton *>(opt);
		if (!toolbutton)
			break;

		const int fw = proxy()->pixelMetric(PM_DefaultFrameWidth, toolbutton, widget);
		const int buttonMargin = proxy()->pixelMetric(PM_ButtonMargin, toolbutton, widget);
	   
		if (toolbutton->features & QStyleOptionToolButton::MenuButtonPopup)
		    size.rwidth() -= proxy()->pixelMetric(PM_MenuButtonIndicator, toolbutton, widget);			
		size = QSize(size.width() + fw*2 + buttonMargin, size.height() + fw*2 + buttonMargin).expandedTo(QSize(32, 32));
		if (toolbutton->features & QStyleOptionToolButton::MenuButtonPopup)
			size.rwidth() += MENU_BUTTON_WIDTH; // Fixed width for menu button
		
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
			size = QSize(10, 12);
			break;
		}

		// Set menuitem height
		const int iconExtent = proxy()->pixelMetric(PM_SmallIconSize, menuitem, widget);
		int h = std::max(menuitem->fontMetrics.height() + 2*MENU_YTHICKNESS,
						 menuitem->icon.actualSize(QSize(iconExtent, iconExtent)).height());
							
		// Set menuitem width
		int w = size.width() + 2*MENU_XTHICKNESS + 8;
		if (contents == CT_MenuItem) {
			const int maxpmw = menuitem->maxIconWidth;
			w += MENU_ARROW_WIDTH + MENU_HMARGIN; // Add space reserved for submenu arrow
			w += qMax(maxpmw,22) + MENU_HMARGIN; // Area reserved for icon/checkmark
			if (menuitem->text.contains(u'\t'))
				w += MENU_HMARGIN; // Area to separate tab/accelerator text
		}
		
		size = QSize(w,h);	
		break;
	}

	case CT_CheckBox:
	case CT_RadioButton: {
		size = QCommonStyle::sizeFromContents( contents, opt, contentsSize, widget ) + QSize(4,0);
		break;
	}

	// COMBO BOX
	// -------------------------------------------------------------------
	case CT_ComboBox: {
		size = QCommonStyle::sizeFromContents( contents, opt, contentsSize, widget ).expandedTo(QSize(0,27));
		break;
	}

	// SPIN BOX
	// -------------------------------------------------------------------
	case CT_SpinBox: {
		size = QCommonStyle::sizeFromContents( contents, opt, contentsSize, widget ).expandedTo(QSize(0,25));
		break;
	}

	// RESIZE GRIP
	// -------------------------------------------------------------------
	case CT_SizeGrip: {
		size = size.expandedTo(QSize(18,18)); // SizeGrip has no QCommonStyle implementation
		break;
	}

	// SLIDER
	// -------------------------------------------------------------------
	case CT_Slider: {
		const QStyleOptionSlider *slider = qstyleoption_cast<const QStyleOptionSlider *>(opt);
		if (!slider)
			break;

		bool horizontal = (slider->orientation == Qt::Horizontal);		
		size = QCommonStyle::sizeFromContents( contents, opt, contentsSize, widget ).expandedTo(QSize(horizontal ? 0 : 17, horizontal ? 17 : 0));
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
	case SH_Slider_SnapToValue:
	case SH_PrintDialog_RightAlignButtons:
	case SH_FontDialog_SelectAssociatedText:
	case SH_Menu_SpaceActivatesItem:
	case SH_MenuBar_AltKeyNavigation:
	case SH_Menu_MouseTracking:
	case SH_MenuBar_MouseTracking:
	case SH_ComboBox_ListMouseTracking:
	case SH_ComboBox_Popup:
	case SH_UnderlineShortcut:
	case SH_DialogButtonBox_ButtonsHaveIcons: {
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

void
BluecurveStyle::tabLayout(const QStyleOptionTab *opt, const QWidget *widget,
						  QRect *textRect, QRect *iconRect) const
{
	Q_ASSERT(textRect);
	Q_ASSERT(iconRect);
	QRect tr = opt->rect;
	bool verticalTabs = opt->shape == QTabBar::RoundedEast
		|| opt->shape == QTabBar::RoundedWest
		|| opt->shape == QTabBar::TriangularEast
		|| opt->shape == QTabBar::TriangularWest;
	if (verticalTabs)
		tr.setRect(0, 0, tr.height(), tr.width()); // 0, 0 as we will have a translate transform

	int verticalShift = pixelMetric(QStyle::PM_TabBarTabShiftVertical, opt, widget);
	int horizontalShift = pixelMetric(QStyle::PM_TabBarTabShiftHorizontal, opt, widget);
	int hpadding = pixelMetric(QStyle::PM_TabBarTabHSpace, opt, widget) / 2;
	int vpadding = pixelMetric(QStyle::PM_TabBarTabVSpace, opt, widget) / 2;
	if (opt->shape == QTabBar::RoundedSouth || opt->shape == QTabBar::TriangularSouth)
		verticalShift = -verticalShift;
	tr.adjust(hpadding, verticalShift + vpadding, horizontalShift - hpadding, -vpadding);
	bool selected = opt->state & QStyle::State_Selected;
	if (selected) {
		tr.setTop(tr.top() - verticalShift);
		tr.setRight(tr.right() - horizontalShift);
	}

    // left widget
	if (!opt->leftButtonSize.isEmpty()) {
		tr.setLeft(tr.left() + 4 +
				   (verticalTabs ? opt->leftButtonSize.height() : opt->leftButtonSize.width()));
	}
    // right widget
	if (!opt->rightButtonSize.isEmpty()) {
		tr.setRight(tr.right() - 4 -
					(verticalTabs ? opt->rightButtonSize.height() : opt->rightButtonSize.width()));
	}

    // icon
	if (!opt->icon.isNull()) {
		QSize iconSize = opt->iconSize;
		if (!iconSize.isValid()) {
			int iconExtent = pixelMetric(QStyle::PM_SmallIconSize, opt, widget);
			iconSize = QSize(iconExtent, iconExtent);
        }
		QSize tabIconSize = opt->icon.actualSize(iconSize,
												 QIcon::Normal, // We always use QIcon::Normal always here for our style
												 (opt->state & QStyle::State_Selected) ? QIcon::On : QIcon::Off);
        // High-dpi icons do not need adjustment; make sure tabIconSize is not larger than iconSize
		tabIconSize = QSize(qMin(tabIconSize.width(), iconSize.width()), qMin(tabIconSize.height(), iconSize.height()));

		const int offsetX = (iconSize.width() - tabIconSize.width()) / 2;
		*iconRect = QRect(tr.left() + offsetX, tr.center().y() - tabIconSize.height() / 2,
						  tabIconSize.width(), tabIconSize.height());
		if (!verticalTabs)
			*iconRect = QStyle::visualRect(opt->direction, opt->rect, *iconRect);
		tr.setLeft(tr.left() + tabIconSize.width() + 4);
	}

	if (!verticalTabs)
		tr = QStyle::visualRect(opt->direction, opt->rect, tr);

	*textRect = tr;
}

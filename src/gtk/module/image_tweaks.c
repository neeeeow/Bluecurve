/*
  Bluecurve GTK 3 module
  GtkImage tweaks
  Copyright (C) 2027 neeeeow (https://github.com/neeeeow/Bluecurve)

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

#include <gtk/gtk.h>
#include "image_tweaks.h"

static void (*orig_image_realize)(GtkWidget *widget);
static void image_realize(GtkWidget *widget);

static gboolean (*orig_image_draw)(GtkWidget *widget, cairo_t *cr);
static gboolean image_draw(GtkWidget *widget, cairo_t *cr);

static gboolean has_css_background(GtkWidget *widget, const GtkStateFlags state);

static GtkIconSize button_icon_size = GTK_ICON_SIZE_INVALID;

void
override_image_class(void)
{
	// Register a 20x20 icon size for GTK_ICON_SIZE_BUTTON overrides
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	button_icon_size = gtk_icon_size_register("bluecurve-button", 20, 20);
	G_GNUC_END_IGNORE_DEPRECATIONS

	// Override the GtkImage class
	GtkWidgetClass *image_class = GTK_WIDGET_CLASS(g_type_class_ref(GTK_TYPE_IMAGE));

	// Override realize, to force 20px button icon size
	orig_image_realize = image_class->realize;
	image_class->realize = image_realize;

	// Override draw, to apply GTK 2 style icon effects
	orig_image_draw = image_class->draw;
	image_class->draw = image_draw;
	
	g_type_class_unref(image_class);
}

static void
image_realize(GtkWidget *widget)
{
	gtk_style_context_add_class(gtk_widget_get_style_context(widget), "gtk2image");

	if (!has_css_background(widget, gtk_widget_get_state_flags(widget))) {
		// We must not override the icon size if a custom CSS background is set
		GtkImage *image = GTK_IMAGE(widget);
		gint icon_size = GTK_ICON_SIZE_INVALID;
		gint pixel_size = -1;

		g_object_get(image, "icon-size", &icon_size, "pixel-size", &pixel_size, NULL);
		if (icon_size == GTK_ICON_SIZE_BUTTON && pixel_size == -1)
			// We should only override the icon size if no explicit pixel size has been set
			g_object_set(image, "icon-size", button_icon_size, NULL);
	}
	
	orig_image_realize(widget);
}

static gboolean
image_draw(GtkWidget *widget, cairo_t *cr)
{
	// We only want to apply our effects to either prelight or insensitive
	// images. If neither state flag is set, bail out
	const GtkStateFlags state = gtk_widget_get_state_flags(widget);
	const gboolean insensitive = (state & GTK_STATE_FLAG_INSENSITIVE) != 0;
	const gboolean prelight	   = (state & GTK_STATE_FLAG_PRELIGHT) != 0;
	if (!insensitive && !prelight)
		return orig_image_draw(widget, cr);

	// Does the image have a custom CSS background...? if yes... bail!
	if (has_css_background(widget, state))
		return orig_image_draw(widget, cr);

	// Fetch the image's dimensions
	const gint scale = gtk_widget_get_scale_factor(widget);
	const gint w = gtk_widget_get_allocated_width(widget) * scale;
	const gint h = gtk_widget_get_allocated_height(widget) * scale;
	if (w <= 0 || h <= 0)
		return orig_image_draw(widget, cr);

	// Create a temporary image surface to draw the image on
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_surface_set_device_scale(surface, scale, scale);
	cairo_t *off_cr = cairo_create(surface);
	const gboolean ret = orig_image_draw(widget, off_cr);
	cairo_destroy(off_cr);

	// Convert the surface in to a regular pixbuf
	cairo_surface_set_device_scale(surface, 1.0, 1.0);
	GdkPixbuf *pixbuf = gdk_pixbuf_get_from_surface(surface, 0, 0, w, h);
	cairo_surface_destroy(surface);

	if (pixbuf) {
		// Apply GTK 2 style saturate/pixelate effects
		gdk_pixbuf_saturate_and_pixelate(pixbuf, pixbuf, insensitive ? 0.8f : 1.2f, insensitive);
		cairo_save(cr);
		cairo_scale(cr, 1.0 / scale, 1.0 / scale);
		gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
		cairo_paint(cr);
		cairo_restore(cr);
		g_object_unref(pixbuf);
	}

	return ret;
}

static gboolean
has_css_background(GtkWidget *widget, const GtkStateFlags state)
{
	cairo_pattern_t *bg = NULL;
	gtk_style_context_get(gtk_widget_get_style_context(widget), state, "background-image", &bg, NULL);
	if (bg) {
		cairo_pattern_destroy(bg);
		return TRUE;
	}
	return FALSE;
}

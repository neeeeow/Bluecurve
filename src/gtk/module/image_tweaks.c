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
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

#include <gtk/gtk.h>
#include "module.h"

static void (*orig_image_realize)(GtkWidget *widget);
static void image_realize(GtkWidget *widget);

static gboolean (*orig_image_draw)(GtkWidget *widget, cairo_t *cr);
static gboolean image_draw(GtkWidget *widget, cairo_t *cr);

static gboolean has_css_background(GtkWidget *widget);
static gboolean is_icon_image(GtkImage *image);
static void update_button_icon_size(GtkWidget *widget);
static void on_image_icon_size_change(GObject *object, GParamSpec *pspec, gpointer user_data);

static GtkIconSize button_icon_size = GTK_ICON_SIZE_INVALID;

void
override_image_class(void)
{
	// Register a 20x20 icon size for GTK_ICON_SIZE_BUTTON overrides
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	button_icon_size = gtk_icon_size_from_name("bluecurve-button");
	if (button_icon_size == GTK_ICON_SIZE_INVALID)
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

static gboolean
is_icon_image(GtkImage *image)
{
	const GtkImageType storage_type = gtk_image_get_storage_type(image);
	G_GNUC_BEGIN_IGNORE_DEPRECATIONS
	const gboolean is_icon = (storage_type == GTK_IMAGE_ICON_NAME ||
	                          storage_type == GTK_IMAGE_GICON ||
	                          storage_type == GTK_IMAGE_STOCK ||
	                          storage_type == GTK_IMAGE_ICON_SET);
	G_GNUC_END_IGNORE_DEPRECATIONS
	return is_icon;
}

static void
update_button_icon_size(GtkWidget *widget)
{
	if (button_icon_size == GTK_ICON_SIZE_INVALID || has_css_background(widget))
		return;

	GtkImage *image = GTK_IMAGE(widget);
	if (!is_icon_image(image))
		return;

	gint icon_size = GTK_ICON_SIZE_INVALID;
	gint pixel_size = -1;
	g_object_get(image, "icon-size", &icon_size, "pixel-size", &pixel_size, NULL);
	if (icon_size == GTK_ICON_SIZE_BUTTON && pixel_size == -1)
		// We should only override the icon size if no explicit pixel size has been set
		g_object_set(image, "icon-size", button_icon_size, NULL);
}

static void
on_image_icon_size_change(GObject *object, GParamSpec *pspec, gpointer user_data)
{
	(void)pspec;
	(void)user_data;
	update_button_icon_size(GTK_WIDGET(object));
}

static void
image_realize(GtkWidget *widget)
{
	gtk_style_context_add_class(gtk_widget_get_style_context(widget), "gtk2image");

	update_button_icon_size(widget);
	if (!g_signal_handler_find(widget, G_SIGNAL_MATCH_FUNC, 0, 0, NULL,
	                           G_CALLBACK(on_image_icon_size_change), NULL))
		g_signal_connect(widget, "notify::icon-size", G_CALLBACK(on_image_icon_size_change), NULL);

	orig_image_realize(widget);
}

static gboolean
image_draw(GtkWidget *widget, cairo_t *cr)
{
	// We only want to apply our effects to either prelight or insensitive
	// images. If neither state flag is set, bail out
	const GtkStateFlags state = gtk_widget_get_state_flags(widget);
	const gboolean insensitive = (state & GTK_STATE_FLAG_INSENSITIVE) != 0;
	const gboolean prelight = (state & GTK_STATE_FLAG_PRELIGHT) != 0;
	if (!insensitive && !prelight)
		return orig_image_draw(widget, cr);

	// Only apply icon effects to actual icon storage types (not photos/animations/surfaces)
	if (!is_icon_image(GTK_IMAGE(widget)) || has_css_background(widget))
		return orig_image_draw(widget, cr);

	// Fetch the image's dimensions
	const gint scale = gtk_widget_get_scale_factor(widget);
	const gint w = gtk_widget_get_allocated_width(widget) * scale;
	const gint h = gtk_widget_get_allocated_height(widget) * scale;
	if (w <= 0 || h <= 0)
		return orig_image_draw(widget, cr);

	// Create a temporary image surface to draw the image on
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
		cairo_surface_destroy(surface);
		return orig_image_draw(widget, cr);
	}
	cairo_surface_set_device_scale(surface, scale, scale);
	cairo_t *off_cr = cairo_create(surface);
	const gboolean ret = orig_image_draw(widget, off_cr);
	cairo_destroy(off_cr);

	// Convert the surface in to a regular pixbuf
	cairo_surface_set_device_scale(surface, 1.0, 1.0);
	GdkPixbuf *pixbuf = gdk_pixbuf_get_from_surface(surface, 0, 0, w, h);
	cairo_surface_destroy(surface);

	if (!pixbuf)
		return orig_image_draw(widget, cr);

	// Apply GTK 2 style saturate/pixelate effects
	gdk_pixbuf_saturate_and_pixelate(pixbuf, pixbuf, insensitive ? 0.8f : 1.2f, insensitive);
	cairo_save(cr);
	cairo_scale(cr, 1.0 / scale, 1.0 / scale);
	gdk_cairo_set_source_pixbuf(cr, pixbuf, 0, 0);
	cairo_paint(cr);
	cairo_restore(cr);
	g_object_unref(pixbuf);

	return ret;
}

static gboolean
has_css_background(GtkWidget *widget)
{
	GtkStyleContext *context = gtk_widget_get_style_context(widget);
	cairo_pattern_t *bg = NULL;
	gtk_style_context_get(context, gtk_style_context_get_state(context), "background-image", &bg, NULL);
	if (bg) {
		cairo_pattern_destroy(bg);
		return TRUE;
	}
	return FALSE;
}

/*
  Bluecurve GTK 3 module
  GtkScrolledWindow tweaks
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
#include "scrolled_window_tweaks.h"

static void (*orig_scrolled_window_constructed)(GObject *obj);
static void scrolled_window_constructed(GObject *obj);

static void (*orig_scrolled_window_get_preferred_width)(GtkWidget *widget, gint *minimum_width, gint *natural_width);
static void scrolled_window_get_preferred_width(GtkWidget *widget, gint *minimum_width, gint *natural_width);

static void (*orig_scrolled_window_get_preferred_height)(GtkWidget *widget, gint *minimum_height, gint *natural_height);
static void scrolled_window_get_preferred_height(GtkWidget *widget, gint *minimum_height, gint *natural_height);

static void (*orig_scrolled_window_get_preferred_width_for_height)(GtkWidget *widget, gint height, gint *minimum_width, gint *natural_width);
static void scrolled_window_get_preferred_width_for_height(GtkWidget *widget, gint height, gint *minimum_width, gint *natural_width);

static void (*orig_scrolled_window_get_preferred_height_for_width)(GtkWidget *widget, gint width, gint *minimum_height, gint *natural_height);
static void scrolled_window_get_preferred_height_for_width(GtkWidget *widget, gint width, gint *minimum_height, gint *natural_height);

static void (*orig_scrolled_window_size_allocate)(GtkWidget *widget, GtkAllocation *allocation);
static void scrolled_window_size_allocate(GtkWidget *widget, GtkAllocation *allocation);

static gboolean (*orig_scrolled_window_draw)(GtkWidget *widget, cairo_t *cr);
static gboolean scrolled_window_draw(GtkWidget *widget, cairo_t *cr);

static void push_content_frame_context(GtkStyleContext *context);
static gboolean get_content_border(GtkWidget *widget, GtkBorder *border);
static void add_preferred_size(gint *minimum, gint *natural, const gint delta);

void
override_scrolled_window_class(void)
{
	// Retrieve the necessary classes
	GObjectClass *scrolled_window_class = g_type_class_ref(GTK_TYPE_SCROLLED_WINDOW);
	GtkWidgetClass *scrolled_window_widget_class = GTK_WIDGET_CLASS(scrolled_window_class);

	// Override constructed to disable overlay scrolling
	orig_scrolled_window_constructed = scrolled_window_class->constructed;
	scrolled_window_class->constructed = scrolled_window_constructed;

	// Override sizing and allocation to reserve space for the content border
	orig_scrolled_window_get_preferred_width = scrolled_window_widget_class->get_preferred_width;
	scrolled_window_widget_class->get_preferred_width = scrolled_window_get_preferred_width;

	orig_scrolled_window_get_preferred_height = scrolled_window_widget_class->get_preferred_height;
	scrolled_window_widget_class->get_preferred_height = scrolled_window_get_preferred_height;

	orig_scrolled_window_get_preferred_width_for_height = scrolled_window_widget_class->get_preferred_width_for_height;
	scrolled_window_widget_class->get_preferred_width_for_height = scrolled_window_get_preferred_width_for_height;

	orig_scrolled_window_get_preferred_height_for_width = scrolled_window_widget_class->get_preferred_height_for_width;
	scrolled_window_widget_class->get_preferred_height_for_width = scrolled_window_get_preferred_height_for_width;

	orig_scrolled_window_size_allocate = scrolled_window_widget_class->size_allocate;
	scrolled_window_widget_class->size_allocate = scrolled_window_size_allocate;

	// Override draw to render the CSS content-frame border around the child
	orig_scrolled_window_draw = scrolled_window_widget_class->draw;
	scrolled_window_widget_class->draw = scrolled_window_draw;

	g_type_class_unref(scrolled_window_class);
}

static void
push_content_frame_context(GtkStyleContext *context)
{
	gtk_style_context_save(context);
	gtk_style_context_remove_class(context, "standard-view"); // stop Thunar overriding our behaviour
	gtk_style_context_remove_class(context, "preview-pane");
	gtk_style_context_add_class(context, "content-frame"); // set border width via .content-frame CSS class
}

static gboolean
get_content_border(GtkWidget *widget, GtkBorder *border)
{
	// Fetch the border width of the scrolled window contents according to CSS
	*border = (GtkBorder){ 0, 0, 0, 0 };

	GtkWidget *child = gtk_bin_get_child(GTK_BIN(widget));
	if (!child || !gtk_widget_get_visible(child))
		return FALSE;

	GtkStyleContext *context = gtk_widget_get_style_context(widget);
	push_content_frame_context(context);
	gtk_style_context_get_border(context, gtk_style_context_get_state(context), border);
	gtk_style_context_restore(context);

	return border->left > 0 || border->right > 0 || border->top > 0 || border->bottom > 0;
}

static void
scrolled_window_constructed(GObject *obj)
{
	orig_scrolled_window_constructed(obj);
	gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(obj), FALSE);
	gtk_style_context_add_class(gtk_widget_get_style_context(GTK_WIDGET(obj)), "external-scrollbars"); // class to identify our custom scrolledwindow
}

static void
add_preferred_size(gint *minimum, gint *natural, const gint delta)
{
	if (minimum)
		*minimum += delta;
	if (natural)
		*natural += delta;
}

static void
scrolled_window_get_preferred_width(GtkWidget *widget, gint *minimum_width, gint *natural_width)
{
	orig_scrolled_window_get_preferred_width(widget, minimum_width, natural_width);

	GtkBorder border;
	if (get_content_border(widget, &border))
		add_preferred_size(minimum_width, natural_width, border.left + border.right);
}

static void
scrolled_window_get_preferred_height(GtkWidget *widget, gint *minimum_height, gint *natural_height)
{
	orig_scrolled_window_get_preferred_height(widget, minimum_height, natural_height);

	GtkBorder border;
	if (get_content_border(widget, &border))
		add_preferred_size(minimum_height, natural_height, border.top + border.bottom);
}

static void
scrolled_window_get_preferred_width_for_height(GtkWidget *widget, gint height, gint *minimum_width, gint *natural_width)
{
	GtkBorder border;
	const gboolean has_border = get_content_border(widget, &border);
	const gint inner_height = (has_border && height >= 0) ? MAX(0, height - border.top - border.bottom) : height;

	orig_scrolled_window_get_preferred_width_for_height(widget, inner_height, minimum_width, natural_width);

	if (has_border)
		add_preferred_size(minimum_width, natural_width, border.left + border.right);
}

static void
scrolled_window_get_preferred_height_for_width(GtkWidget *widget, gint width, gint *minimum_height, gint *natural_height)
{
	GtkBorder border;
	const gboolean has_border = get_content_border(widget, &border);
	const gint inner_width = (has_border && width >= 0) ? MAX(0, width - border.left - border.right) : width;

	orig_scrolled_window_get_preferred_height_for_width(widget, inner_width, minimum_height, natural_height);

	if (has_border)
		add_preferred_size(minimum_height, natural_height, border.top + border.bottom);
}

static void
scrolled_window_size_allocate(GtkWidget *widget, GtkAllocation *allocation)
{
	GtkScrolledWindow *sw = GTK_SCROLLED_WINDOW(widget);
	GtkAdjustment *hadj = gtk_scrolled_window_get_hadjustment(sw);
	GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(sw);
	const gdouble hval = hadj ? gtk_adjustment_get_value(hadj) : 0.0;
	const gdouble vval = vadj ? gtk_adjustment_get_value(vadj) : 0.0;

	orig_scrolled_window_size_allocate(widget, allocation);

	GtkBorder border;
	if (!get_content_border(widget, &border))
		return;

	GtkWidget *child = gtk_bin_get_child(GTK_BIN(widget));
	GtkAllocation child_alloc;
	gtk_widget_get_allocation(child, &child_alloc);

	const gint border_w = border.left + border.right;
	const gint border_h = border.top + border.bottom;
	if (child_alloc.width <= border_w || child_alloc.height <= border_h)
		return;

	// Restore child's widget margins before re-allocating so gtk_widget_size_allocate()
	// does not subtract them a second time
	const gboolean rtl = (gtk_widget_get_direction(child) == GTK_TEXT_DIR_RTL);
	const gint margin_left = rtl ? gtk_widget_get_margin_end(child) : gtk_widget_get_margin_start(child);
	const gint margin_right = rtl ? gtk_widget_get_margin_start(child) : gtk_widget_get_margin_end(child);
	const gint margin_top = gtk_widget_get_margin_top(child);
	const gint margin_bottom = gtk_widget_get_margin_bottom(child);

	child_alloc.x += border.left - margin_left;
	child_alloc.y += border.top - margin_top;
	child_alloc.width += margin_left + margin_right - border_w;
	child_alloc.height += margin_top + margin_bottom - border_h;
	gtk_widget_size_allocate(child, &child_alloc);

	// Re-fetch adjustments in case a size-allocate handler replaced them,
	// then restore values if orig_scrolled_window_size_allocate clamped them
	GtkAdjustment *cur_hadj = gtk_scrolled_window_get_hadjustment(sw);
	GtkAdjustment *cur_vadj = gtk_scrolled_window_get_vadjustment(sw);
	if (cur_hadj && cur_hadj == hadj && gtk_adjustment_get_value(cur_hadj) < hval)
		gtk_adjustment_set_value(cur_hadj, hval);
	if (cur_vadj && cur_vadj == vadj && gtk_adjustment_get_value(cur_vadj) < vval)
		gtk_adjustment_set_value(cur_vadj, vval);
}

static gboolean
scrolled_window_draw(GtkWidget *widget, cairo_t *cr)
{
	// first draw the original scrolledwindow
	const gboolean ret = orig_scrolled_window_draw(widget, cr);

	// If the scrolledwindow has visible content, draw the border around it
	GtkWidget *child = gtk_bin_get_child(GTK_BIN(widget));
	if (!child || !gtk_widget_get_visible(child))
		return ret;

	gint x = 0, y = 0;
	if (!gtk_widget_translate_coordinates(child, widget, 0, 0, &x, &y))
		return ret;

	GtkAllocation child_alloc;
	gtk_widget_get_allocation(child, &child_alloc);

	GtkStyleContext *context = gtk_widget_get_style_context(widget);
	GtkBorder border;

	push_content_frame_context(context);
	gtk_style_context_get_border(context, gtk_style_context_get_state(context), &border);

	if (x >= border.left && y >= border.top && child_alloc.width > 0 && child_alloc.height > 0) {
		gtk_render_frame(
			context,
			cr,
			x - border.left,
			y - border.top,
			child_alloc.width + border.left + border.right,
			child_alloc.height + border.top + border.bottom
		);
	}

	gtk_style_context_restore(context);

	return ret;
}
